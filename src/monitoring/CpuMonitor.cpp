#include "CpuMonitor.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <powerbase.h>
#include <winternl.h>
#include <wbemidl.h>
#include <comdef.h>
#include <wrl/client.h>

#include <algorithm>
#include <numeric>

namespace byteon {

namespace {
struct PROCESSOR_POWER_INFORMATION_LOCAL {
    ULONG Number;
    ULONG MaxMhz;
    ULONG CurrentMhz;
    ULONG MhzLimit;
    ULONG MaxIdleState;
    ULONG CurrentIdleState;
};

struct SYSTEM_PROCESSOR_PERF_INFO_LOCAL {
    LARGE_INTEGER IdleTime;
    LARGE_INTEGER KernelTime;
    LARGE_INTEGER UserTime;
    LARGE_INTEGER DpcTime;
    LARGE_INTEGER InterruptTime;
    ULONG InterruptCount;
};

constexpr SYSTEM_INFORMATION_CLASS kSysProcPerfInfo = static_cast<SYSTEM_INFORMATION_CLASS>(8);

uint64_t FtToU64(const FILETIME& ft) {
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}
} // namespace

struct CpuMonitor::WmiState {
    bool attempted = false;
    bool available = false;
    bool comOwned = false;
    Microsoft::WRL::ComPtr<IWbemServices> svc;
    PDH_HQUERY thermalQuery = nullptr;
    PDH_HCOUNTER thermalCounter = nullptr;
    bool thermalInit = false;
};

CpuMonitor::CpuMonitor() : wmi_(new WmiState()) {
    LoadStaticCpuInfo();
}

CpuMonitor::~CpuMonitor() {
    ShutdownWmi();
    delete wmi_;
    wmi_ = nullptr;
}

void CpuMonitor::ShutdownWmi() {
    if (!wmi_) return;
    if (wmi_->thermalQuery) {
        PdhCloseQuery(wmi_->thermalQuery);
        wmi_->thermalQuery = nullptr;
    }
    wmi_->thermalCounter = nullptr;
    wmi_->thermalInit = false;
    wmi_->svc.Reset();
    if (wmi_->comOwned) {
        CoUninitialize();
        wmi_->comOwned = false;
    }
    wmi_->attempted = false;
    wmi_->available = false;
}

void CpuMonitor::Reinit() {
    hasPrevTimes_ = false;
    prevPerCore_.clear();
    tempPollCooldown_ = 0;
}

void CpuMonitor::LoadStaticCpuInfo() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        wchar_t buf[256]{};
        DWORD sz = sizeof(buf);
        DWORD type = 0;
        if (RegQueryValueExW(hKey, L"ProcessorNameString", nullptr, &type, reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS &&
            (type == REG_SZ || type == REG_EXPAND_SZ)) {
            std::wstring s(buf);
            // Trim leading/trailing spaces
            size_t first = s.find_first_not_of(L" \t");
            size_t last = s.find_last_not_of(L" \t");
            if (first != std::wstring::npos && last != std::wstring::npos) {
                modelName_ = s.substr(first, last - first + 1);
            }
        }
        RegCloseKey(hKey);
    }

    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    logicalCores_ = si.dwNumberOfProcessors;

    DWORD len = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &len);
    if (len > 0) {
        std::vector<uint8_t> buf(len);
        if (GetLogicalProcessorInformationEx(
                RelationProcessorCore,
                reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()),
                &len)) {
            uint32_t phys = 0;
            DWORD off = 0;
            while (off < len) {
                auto* info = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data() + off);
                if (info->Relationship == RelationProcessorCore) ++phys;
                if (info->Size == 0) break;
                off += info->Size;
            }
            physicalCores_ = phys;
        }
    }
    if (physicalCores_ == 0) physicalCores_ = logicalCores_;
}

std::optional<double> CpuMonitor::QueryAcpiTemperatureC() {
    if (!wmi_) return std::nullopt;
    if (!wmi_->attempted) {
        wmi_->attempted = true;
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (hr == S_OK || hr == S_FALSE) {
            wmi_->comOwned = true;
        }
        CoInitializeSecurity(nullptr, -1, nullptr, nullptr,
            RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE, nullptr);

        Microsoft::WRL::ComPtr<IWbemLocator> loc;
        if (SUCCEEDED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&loc))) && loc) {
            if (SUCCEEDED(loc->ConnectServer(_bstr_t(L"ROOT\\WMI"), nullptr, nullptr, nullptr, 0, nullptr, nullptr, &wmi_->svc)) && wmi_->svc) {
                CoSetProxyBlanket(wmi_->svc.Get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                    RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
                wmi_->available = true;
            }
        }
    }
    if (!wmi_->available || !wmi_->svc) return std::nullopt;

    Microsoft::WRL::ComPtr<IEnumWbemClassObject> enumerator;
    HRESULT hr = wmi_->svc->ExecQuery(
        _bstr_t(L"WQL"),
        _bstr_t(L"SELECT CurrentTemperature FROM MSAcpi_ThermalZoneTemperature"),
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
        nullptr,
        &enumerator);
    if (FAILED(hr) || !enumerator) {
        wmi_->available = false;
        return std::nullopt;
    }

    double bestCelsius = -1000.0;
    bool found = false;
    while (true) {
        Microsoft::WRL::ComPtr<IWbemClassObject> obj;
        ULONG ret = 0;
        hr = enumerator->Next(250, 1, &obj, &ret);
        if (hr != S_OK || ret == 0 || !obj) break;
        VARIANT vt{};
        VariantInit(&vt);
        if (SUCCEEDED(obj->Get(L"CurrentTemperature", 0, &vt, nullptr, nullptr)) &&
            (vt.vt == VT_I4 || vt.vt == VT_UI4 || vt.vt == VT_I2 || vt.vt == VT_UI2)) {
            double deciK = (vt.vt == VT_UI4) ? static_cast<double>(vt.ulVal) : static_cast<double>(vt.lVal);
            double c = (deciK / 10.0) - 273.15;
            if (c > 0.0 && c < 130.0) {
                bestCelsius = std::max(bestCelsius, c);
                found = true;
            }
        }
        VariantClear(&vt);
    }
    if (!found) {
        // Don't retry expensive WMI if OEM ACPI exposes nothing
        wmi_->available = false;
        return std::nullopt;
    }
    return bestCelsius;
}

std::optional<double> CpuMonitor::QueryPdhThermalZoneC() {
    if (!wmi_) return std::nullopt;
    if (!wmi_->thermalInit) {
        wmi_->thermalInit = true;
        if (PdhOpenQueryW(nullptr, 0, &wmi_->thermalQuery) == ERROR_SUCCESS) {
            if (PdhAddEnglishCounterW(wmi_->thermalQuery, L"\\Thermal Zone Information(*)\\Temperature", 0, &wmi_->thermalCounter) != ERROR_SUCCESS) {
                PdhCloseQuery(wmi_->thermalQuery);
                wmi_->thermalQuery = nullptr;
                wmi_->thermalCounter = nullptr;
            }
        }
    }
    if (!wmi_->thermalQuery || !wmi_->thermalCounter) return std::nullopt;
    if (PdhCollectQueryData(wmi_->thermalQuery) != ERROR_SUCCESS) return std::nullopt;

    DWORD bufSize = 0, itemCount = 0;
    if (PdhGetFormattedCounterArrayW(wmi_->thermalCounter, PDH_FMT_DOUBLE, &bufSize, &itemCount, nullptr) != PDH_MORE_DATA || bufSize == 0) {
        return std::nullopt;
    }
    std::vector<wchar_t> buf((bufSize / sizeof(wchar_t)) + 2);
    auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
    if (PdhGetFormattedCounterArrayW(wmi_->thermalCounter, PDH_FMT_DOUBLE, &bufSize, &itemCount, items) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    double bestC = -1000.0;
    bool found = false;
    for (DWORD i = 0; i < itemCount; ++i) {
        if (items[i].FmtValue.CStatus != ERROR_SUCCESS) continue;
        // PDH Thermal Zone Information Temperature is in Kelvin
        double c = items[i].FmtValue.doubleValue - 273.15;
        if (c > 0.0 && c < 130.0) {
            bestC = std::max(bestC, c);
            found = true;
        }
    }
    return found ? std::optional<double>(bestC) : std::nullopt;
}

void CpuMonitor::Sample(CpuSnapshot& out) {
    out.modelName = modelName_;
    out.physicalCores = physicalCores_;
    out.logicalCores = logicalCores_;

    // 1. Total CPU% via GetSystemTimes
    FILETIME ftIdle{}, ftKernel{}, ftUser{};
    if (GetSystemTimes(&ftIdle, &ftKernel, &ftUser)) {
        uint64_t idle = FtToU64(ftIdle);
        uint64_t kernel = FtToU64(ftKernel);
        uint64_t user = FtToU64(ftUser);
        if (hasPrevTimes_) {
            uint64_t dIdle = idle - prevIdle_;
            uint64_t dTotal = (kernel - prevKernel_) + (user - prevUser_);
            if (dTotal > 0) {
                double busy = static_cast<double>(dTotal - std::min(dIdle, dTotal));
                out.utilizationPct = std::clamp((busy / static_cast<double>(dTotal)) * 100.0, 0.0, 100.0);
            }
        }
        prevIdle_ = idle;
        prevKernel_ = kernel;
        prevUser_ = user;
        hasPrevTimes_ = true;
    }

    // 2. Per-core utilization via NtQuerySystemInformation
    if (logicalCores_ > 0) {
        using NtQuerySysInfoFn = NTSTATUS(NTAPI*)(SYSTEM_INFORMATION_CLASS, PVOID, ULONG, PULONG);
        static auto ntQuery = reinterpret_cast<NtQuerySysInfoFn>(
            GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation"));
        if (ntQuery) {
            std::vector<SYSTEM_PROCESSOR_PERF_INFO_LOCAL> info(logicalCores_);
            ULONG retLen = 0;
            NTSTATUS st = ntQuery(
                kSysProcPerfInfo,
                info.data(),
                static_cast<ULONG>(info.size() * sizeof(SYSTEM_PROCESSOR_PERF_INFO_LOCAL)),
                &retLen);
            if (st >= 0) {
                const size_t n = std::min<size_t>(logicalCores_, retLen / sizeof(SYSTEM_PROCESSOR_PERF_INFO_LOCAL));
                out.perCorePct.resize(n, 0.0);
                if (prevPerCore_.size() != n) {
                    prevPerCore_.resize(n);
                    for (size_t i = 0; i < n; ++i) {
                        prevPerCore_[i] = {info[i].IdleTime.QuadPart, info[i].KernelTime.QuadPart, info[i].UserTime.QuadPart};
                    }
                } else {
                    for (size_t i = 0; i < n; ++i) {
                        int64_t dIdle = info[i].IdleTime.QuadPart - prevPerCore_[i].idle;
                        int64_t dTotal = (info[i].KernelTime.QuadPart - prevPerCore_[i].kernel) +
                                         (info[i].UserTime.QuadPart - prevPerCore_[i].user);
                        if (dTotal > 0) {
                            double busy = static_cast<double>(dTotal - std::min(dIdle, dTotal));
                            out.perCorePct[i] = std::clamp((busy / static_cast<double>(dTotal)) * 100.0, 0.0, 100.0);
                        }
                        prevPerCore_[i] = {info[i].IdleTime.QuadPart, info[i].KernelTime.QuadPart, info[i].UserTime.QuadPart};
                    }
                }
            }
        }
    }

    // 3. Real-time CPU frequency via CallNtPowerInformation
    if (logicalCores_ > 0) {
        std::vector<PROCESSOR_POWER_INFORMATION_LOCAL> ppi(logicalCores_);
        if (CallNtPowerInformation(ProcessorInformation, nullptr, 0,
                ppi.data(), static_cast<ULONG>(ppi.size() * sizeof(PROCESSOR_POWER_INFORMATION_LOCAL))) == 0) {
            double sumCur = 0.0;
            double maxBase = 0.0;
            out.perCoreMhz.resize(ppi.size());
            for (size_t i = 0; i < ppi.size(); ++i) {
                out.perCoreMhz[i] = static_cast<double>(ppi[i].CurrentMhz);
                sumCur += out.perCoreMhz[i];
                maxBase = std::max(maxBase, static_cast<double>(ppi[i].MaxMhz));
            }
            out.frequencyMhz = sumCur / static_cast<double>(ppi.size());
            out.baseFrequencyMhz = maxBase;
        }
    }

    // 4. Optional WMI / PDH Thermal Zone Temperature (throttled to every ~2 ticks, never fabricated)
    if (tempPollCooldown_ <= 0) {
        cachedTempC_ = QueryAcpiTemperatureC();
        if (!cachedTempC_) {
            cachedTempC_ = QueryPdhThermalZoneC();
        }
        tempPollCooldown_ = 2;
    } else {
        --tempPollCooldown_;
    }
    out.temperatureC = cachedTempC_;
}

} // namespace byteon
