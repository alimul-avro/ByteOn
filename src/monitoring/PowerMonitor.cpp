#include "PowerMonitor.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <vector>

namespace byteon {

namespace {
std::wstring ToLowerW(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}
} // namespace

struct PowerMonitor::Impl {
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER cEnergyPower = nullptr;
    PDH_HCOUNTER cPowerMeter = nullptr;
    bool pdhReady = false;
    bool hasEnergy = false;
    bool hasMeter = false;
    std::vector<wchar_t> buf;

    int64_t lastQpc = 0;
    int64_t qpcFreq = 1;
    double sessionWh = 0.0;

    void InitPdh() {
        ClosePdh();
        if (PdhOpenQueryW(nullptr, 0, &query) == ERROR_SUCCESS) {
            hasEnergy = (PdhAddEnglishCounterW(query, L"\\Energy Meter(*)\\Power", 0, &cEnergyPower) == ERROR_SUCCESS);
            hasMeter = (PdhAddEnglishCounterW(query, L"\\Power Meter(*)\\Power", 0, &cPowerMeter) == ERROR_SUCCESS);
            if (hasEnergy || hasMeter) {
                PdhCollectQueryData(query);
                pdhReady = true;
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
        cEnergyPower = nullptr;
        cPowerMeter = nullptr;
        pdhReady = false;
        hasEnergy = false;
        hasMeter = false;
    }

    ~Impl() { ClosePdh(); }
};

PowerMonitor::PowerMonitor() : impl_(std::make_unique<Impl>()) {
    LARGE_INTEGER fq{};
    QueryPerformanceFrequency(&fq);
    impl_->qpcFreq = fq.QuadPart > 0 ? fq.QuadPart : 1;
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    impl_->lastQpc = now.QuadPart;
    impl_->InitPdh();
}

PowerMonitor::~PowerMonitor() = default;

void PowerMonitor::Reinit() {
    impl_->InitPdh();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    impl_->lastQpc = now.QuadPart;
}

void PowerMonitor::ComputeTotalSystemPower(PowerSnapshot& snap) {
    snap.totalSystemWatts.reset();
    snap.totalSourceLabel.clear();

    if (snap.batteryDischargeWatts && *snap.batteryDischargeWatts > 0.1) {
        snap.totalSystemWatts = *snap.batteryDischargeWatts;
        snap.totalSourceLabel = L"Battery Discharge (Full System)";
        return;
    }

    if (snap.acpiPlatformWatts && *snap.acpiPlatformWatts > 0.1) {
        snap.totalSystemWatts = *snap.acpiPlatformWatts;
        snap.totalSourceLabel = L"Windows ACPI Power Meter";
        return;
    }

    double sum = 0.0;
    bool hasAny = false;
    std::wstring parts;
    if (snap.cpuPackageWatts) {
        sum += *snap.cpuPackageWatts;
        hasAny = true;
        parts += L"CPU Pkg";
    }
    if (snap.dramWatts && *snap.dramWatts > 0.01) {
        sum += *snap.dramWatts;
        if (!parts.empty()) parts += L" + ";
        parts += L"DRAM";
    }
    if (snap.gpuWatts && !snap.gpuPowerIsIgpuRapl) {
        sum += *snap.gpuWatts;
        hasAny = true;
        if (!parts.empty()) parts += L" + ";
        parts += L"GPU";
    }

    if (hasAny) {
        snap.totalSystemWatts = sum;
        if (snap.gpuWatts && !snap.gpuPowerIsIgpuRapl) {
            snap.totalSourceLabel = L"Measured (" + parts + L")";
        } else if (snap.gpuPowerIsIgpuRapl) {
            snap.totalSourceLabel = L"Measured (" + parts + L" incl. iGPU)";
        } else {
            snap.totalSourceLabel = L"Measured (" + parts + L"; GPU sensor N/A)";
        }
    } else {
        snap.totalSourceLabel = L"No hardware power meter exposed";
    }
}

void PowerMonitor::Sample(
    PowerSnapshot& out,
    const GpuSnapshot& gpuSnap,
    const BatterySnapshot& batSnap) {
    out = PowerSnapshot{};

    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    double dtSec = static_cast<double>(now.QuadPart - impl_->lastQpc) / static_cast<double>(impl_->qpcFreq);
    impl_->lastQpc = now.QuadPart;
    if (dtSec < 0.0 || dtSec > 30.0) dtSec = 1.0;

    // 1. Windows Energy Meter (RAPL EMI, milliwatts) & Power Meter (milliwatts)
    if (impl_->pdhReady && impl_->query && PdhCollectQueryData(impl_->query) == ERROR_SUCCESS) {
        if (impl_->hasEnergy && impl_->cEnergyPower) {
            DWORD bufSize = 0, itemCount = 0;
            if (PdhGetFormattedCounterArrayW(impl_->cEnergyPower, PDH_FMT_DOUBLE, &bufSize, &itemCount, nullptr) == PDH_MORE_DATA && bufSize > 0) {
                impl_->buf.resize((bufSize / sizeof(wchar_t)) + 2);
                auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(impl_->buf.data());
                if (PdhGetFormattedCounterArrayW(impl_->cEnergyPower, PDH_FMT_DOUBLE, &bufSize, &itemCount, items) == ERROR_SUCCESS) {
                    for (DWORD i = 0; i < itemCount; ++i) {
                        if (items[i].FmtValue.CStatus != ERROR_SUCCESS || !items[i].szName) continue;
                        const double watts = std::max(0.0, items[i].FmtValue.doubleValue / 1000.0);
                        std::wstring name = items[i].szName;
                        std::wstring low = ToLowerW(name);
                        if (low == L"_total" || low.find(L"total") != std::wstring::npos) continue;

                        if (low.find(L"_pkg") != std::wstring::npos) {
                            out.cpuPackageWatts = out.cpuPackageWatts.value_or(0.0) + watts;
                            out.rails.push_back({L"CPU Package (" + name + L")", watts, L"Windows Energy Meter (RAPL)"});
                        } else if (low.find(L"_pp0") != std::wstring::npos) {
                            out.cpuCoresWatts = out.cpuCoresWatts.value_or(0.0) + watts;
                            out.rails.push_back({L"CPU Cores IA (" + name + L")", watts, L"Windows Energy Meter (RAPL)"});
                        } else if (low.find(L"_pp1") != std::wstring::npos) {
                            if (watts > 0.001) out.igpuWatts = out.igpuWatts.value_or(0.0) + watts;
                            out.rails.push_back({L"CPU Uncore / iGPU (" + name + L")", watts, L"Windows Energy Meter (RAPL)"});
                        } else if (low.find(L"_dram") != std::wstring::npos) {
                            if (watts > 0.001) out.dramWatts = out.dramWatts.value_or(0.0) + watts;
                            out.rails.push_back({L"Memory / DRAM (" + name + L")", watts, L"Windows Energy Meter (RAPL)"});
                        } else {
                            out.rails.push_back({name, watts, L"Windows Energy Meter"});
                        }
                    }
                }
            }
        }

        if (impl_->hasMeter && impl_->cPowerMeter) {
            DWORD bufSize = 0, itemCount = 0;
            if (PdhGetFormattedCounterArrayW(impl_->cPowerMeter, PDH_FMT_DOUBLE, &bufSize, &itemCount, nullptr) == PDH_MORE_DATA && bufSize > 0) {
                impl_->buf.resize((bufSize / sizeof(wchar_t)) + 2);
                auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(impl_->buf.data());
                if (PdhGetFormattedCounterArrayW(impl_->cPowerMeter, PDH_FMT_DOUBLE, &bufSize, &itemCount, items) == ERROR_SUCCESS) {
                    for (DWORD i = 0; i < itemCount; ++i) {
                        if (items[i].FmtValue.CStatus != ERROR_SUCCESS || !items[i].szName) continue;
                        const double watts = std::max(0.0, items[i].FmtValue.doubleValue / 1000.0);
                        if (watts > 0.05) {
                            out.acpiPlatformWatts = out.acpiPlatformWatts.value_or(0.0) + watts;
                            out.rails.push_back({std::wstring(items[i].szName), watts, L"Windows ACPI Power Meter"});
                        }
                    }
                }
            }
        }
    }

    // 2. GPU Power (NVML / NVAPI when exposed by hardware, or Intel iGPU RAPL PP1 fallback)
    for (const auto& gpu : gpuSnap.adapters) {
        if (gpu.powerWatts) {
            out.gpuWatts = out.gpuWatts.value_or(0.0) + *gpu.powerWatts;
            std::wstring src = gpu.powerSource.empty() ? L"NVIDIA NVML" : gpu.powerSource;
            if (out.gpuPowerSource.empty()) out.gpuPowerSource = src;
            out.rails.push_back({L"GPU: " + gpu.name, *gpu.powerWatts, src});
        } else if (out.gpuPowerSource.empty() && !gpu.powerSource.empty()) {
            out.gpuPowerSource = gpu.powerSource;
        }
        if (gpu.powerLimitWatts && (!out.gpuPowerLimitWatts || *gpu.powerLimitWatts > *out.gpuPowerLimitWatts)) {
            out.gpuPowerLimitWatts = *gpu.powerLimitWatts;
        }
    }

    if (!out.gpuWatts && out.igpuWatts && *out.igpuWatts > 0.001) {
        const auto* priGpu = gpuSnap.Primary();
        bool primaryIsIntegrated = false;
        if (priGpu) {
            std::wstring gLow = ToLowerW(priGpu->name);
            primaryIsIntegrated = (gLow.find(L"intel") != std::wstring::npos || priGpu->dedicatedTotalBytes <= 512ULL * 1024 * 1024);
        }
        if (primaryIsIntegrated) {
            out.gpuWatts = *out.igpuWatts;
            out.gpuPowerIsIgpuRapl = true;
            out.gpuPowerSource = L"Windows Energy Meter (iGPU RAPL)";
        }
    }

    // 3. Battery Discharge Rate (full system power when running on battery)
    if (batSnap.present && !batSnap.acOnline && batSnap.rateMw && *batSnap.rateMw != 0) {
        double w = static_cast<double>(std::abs(*batSnap.rateMw)) / 1000.0;
        if (w > 0.1) {
            out.batteryDischargeWatts = w;
            out.rails.push_back({L"System Battery Discharge", w, L"IOCTL_BATTERY_QUERY_STATUS"});
        }
    }

    ComputeTotalSystemPower(out);

    if (out.totalSystemWatts) {
        impl_->sessionWh += (*out.totalSystemWatts) * (dtSec / 3600.0);
    }
    out.sessionEnergyWh = impl_->sessionWh;
}

} // namespace byteon
