#include "StorageMonitor.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <pdh.h>
#include <winioctl.h>

#include <algorithm>
#include <vector>

namespace byteon {

struct StorageMonitor::Impl {
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER cActive = nullptr;
    PDH_HCOUNTER cRead = nullptr;
    PDH_HCOUNTER cWrite = nullptr;
    bool pdhReady = false;
    bool primed = false;
    int tempCooldown = 0;
    std::optional<double> cachedTempC;

    void InitPdh() {
        ClosePdh();
        if (PdhOpenQueryW(nullptr, 0, &query) == ERROR_SUCCESS) {
            bool ok = true;
            ok &= (PdhAddEnglishCounterW(query, L"\\PhysicalDisk(_Total)\\% Disk Time", 0, &cActive) == ERROR_SUCCESS);
            ok &= (PdhAddEnglishCounterW(query, L"\\PhysicalDisk(_Total)\\Disk Read Bytes/sec", 0, &cRead) == ERROR_SUCCESS);
            ok &= (PdhAddEnglishCounterW(query, L"\\PhysicalDisk(_Total)\\Disk Write Bytes/sec", 0, &cWrite) == ERROR_SUCCESS);
            if (ok) {
                PdhCollectQueryData(query);
                pdhReady = true;
                primed = false;
            } else {
                ClosePdh();
            }
        }
    }

    void ClosePdh() {
        if (query) {
            PdhCloseQuery(query);
            query = nullptr;
        }
        cActive = cRead = cWrite = nullptr;
        pdhReady = false;
        primed = false;
    }

    std::optional<double> QueryPrimaryDriveTemp() {
        HANDLE h = CreateFileW(
            L"\\\\.\\PhysicalDrive0",
            0, // metadata-only query without requiring write access
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr);
        if (h == INVALID_HANDLE_VALUE) return std::nullopt;

        STORAGE_PROPERTY_QUERY q{};
        q.PropertyId = StorageDeviceTemperatureProperty;
        q.QueryType = PropertyStandardQuery;
        STORAGE_TEMPERATURE_DATA_DESCRIPTOR desc{};
        DWORD bytesRet = 0;
        std::optional<double> result;
        if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY,
                &q, sizeof(q), &desc, sizeof(desc), &bytesRet, nullptr) &&
            desc.InfoCount > 0) {
            SHORT temp = desc.TemperatureInfo[0].Temperature;
            if (temp > 0 && temp < 120) {
                result = static_cast<double>(temp);
            }
        }
        CloseHandle(h);
        return result;
    }

    ~Impl() { ClosePdh(); }
};

StorageMonitor::StorageMonitor() : impl_(std::make_unique<Impl>()) {
    impl_->InitPdh();
}

StorageMonitor::~StorageMonitor() = default;

void StorageMonitor::Reinit() {
    impl_->InitPdh();
    impl_->tempCooldown = 0;
}

void StorageMonitor::Sample(StorageSnapshot& out) {
    out.volumes.clear();
    out.totalCapacityBytes = 0;
    out.totalFreeBytes = 0;

    // 1. Logical drive capacities
    wchar_t driveBuf[512]{};
    DWORD len = GetLogicalDriveStringsW(static_cast<DWORD>(std::size(driveBuf) - 1), driveBuf);
    for (const wchar_t* p = driveBuf; len > 0 && *p; p += wcslen(p) + 1) {
        if (GetDriveTypeW(p) != DRIVE_FIXED) continue;
        ULARGE_INTEGER freeAvail{}, total{}, totalFree{};
        if (GetDiskFreeSpaceExW(p, &freeAvail, &total, &totalFree) && total.QuadPart > 0) {
            StorageVolumeInfo vol;
            vol.rootPath = p;
            wchar_t label[MAX_PATH]{};
            wchar_t fs[64]{};
            if (GetVolumeInformationW(p, label, MAX_PATH, nullptr, nullptr, nullptr, fs, 64)) {
                vol.label = label;
                vol.fileSystem = fs;
            }
            vol.totalBytes = total.QuadPart;
            vol.freeBytes = totalFree.QuadPart;
            vol.usedBytes = (total.QuadPart >= totalFree.QuadPart) ? (total.QuadPart - totalFree.QuadPart) : 0;
            vol.usedPct = std::clamp(
                (static_cast<double>(vol.usedBytes) / static_cast<double>(vol.totalBytes)) * 100.0,
                0.0, 100.0);
            out.totalCapacityBytes += vol.totalBytes;
            out.totalFreeBytes += vol.freeBytes;
            out.volumes.push_back(std::move(vol));
        }
    }

    // 2. PDH PhysicalDisk throughput & active time
    if (impl_->pdhReady && impl_->query && PdhCollectQueryData(impl_->query) == ERROR_SUCCESS) {
        if (!impl_->primed) {
            impl_->primed = true;
        } else {
            PDH_FMT_COUNTERVALUE val{};
            if (PdhGetFormattedCounterValue(impl_->cActive, PDH_FMT_DOUBLE, nullptr, &val) == ERROR_SUCCESS) {
                out.activeTimePct = std::clamp(val.doubleValue, 0.0, 100.0);
            }
            if (PdhGetFormattedCounterValue(impl_->cRead, PDH_FMT_DOUBLE, nullptr, &val) == ERROR_SUCCESS) {
                out.readBytesPerSec = std::max(0.0, val.doubleValue);
            }
            if (PdhGetFormattedCounterValue(impl_->cWrite, PDH_FMT_DOUBLE, nullptr, &val) == ERROR_SUCCESS) {
                out.writeBytesPerSec = std::max(0.0, val.doubleValue);
            }
        }
    }

    // 3. Optional drive temperature (never fabricated)
    if (impl_->tempCooldown <= 0) {
        impl_->cachedTempC = impl_->QueryPrimaryDriveTemp();
        impl_->tempCooldown = 10;
    } else {
        --impl_->tempCooldown;
    }
    out.primaryTempC = impl_->cachedTempC;
}

} // namespace byteon
