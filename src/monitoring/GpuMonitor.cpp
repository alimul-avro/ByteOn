#include "GpuMonitor.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_4.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <wrl/client.h>

#include <algorithm>
#include <cwchar>
#include <map>
#include <string>
#include <vector>

namespace byteon {

namespace {
// Minimal NVML ABI declarations for optional dynamic load (never bundled).
struct nvmlDevice_st;
typedef nvmlDevice_st* nvmlDevice_t;
typedef int nvmlReturn_t;
struct nvmlUtilization_t { unsigned int gpu; unsigned int memory; };
struct nvmlMemory_t { unsigned long long total; unsigned long long free; unsigned long long used; };

using nvmlInitFn = nvmlReturn_t(*)();
using nvmlShutdownFn = nvmlReturn_t(*)();
using nvmlDeviceGetCountFn = nvmlReturn_t(*)(unsigned int*);
using nvmlDeviceGetHandleByIndexFn = nvmlReturn_t(*)(unsigned int, nvmlDevice_t*);
using nvmlDeviceGetNameFn = nvmlReturn_t(*)(nvmlDevice_t, char*, unsigned int);
using nvmlDeviceGetTemperatureFn = nvmlReturn_t(*)(nvmlDevice_t, int, unsigned int*);
using nvmlDeviceGetClockInfoFn = nvmlReturn_t(*)(nvmlDevice_t, int, unsigned int*);
using nvmlDeviceGetUtilizationRatesFn = nvmlReturn_t(*)(nvmlDevice_t, nvmlUtilization_t*);
using nvmlDeviceGetMemoryInfoFn = nvmlReturn_t(*)(nvmlDevice_t, nvmlMemory_t*);
using nvmlDeviceGetPowerUsageFn = nvmlReturn_t(*)(nvmlDevice_t, unsigned int*);
using nvmlDeviceGetPowerLimitFn = nvmlReturn_t(*)(nvmlDevice_t, unsigned int*);

std::wstring ToLowerW(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}
} // namespace

struct GpuMonitor::Impl {
    PDH_HQUERY pdhQuery = nullptr;
    PDH_HCOUNTER pdhGpuCounter = nullptr;
    bool pdhReady = false;
    bool pdhPrimed = false;
    std::vector<wchar_t> pdhBuf;

    HMODULE nvmlDll = nullptr;
    bool nvmlAttempted = false;
    bool nvmlReady = false;
    nvmlShutdownFn pShutdown = nullptr;
    nvmlDeviceGetCountFn pGetCount = nullptr;
    nvmlDeviceGetHandleByIndexFn pGetHandle = nullptr;
    nvmlDeviceGetNameFn pGetName = nullptr;
    nvmlDeviceGetTemperatureFn pGetTemp = nullptr;
    nvmlDeviceGetClockInfoFn pGetClock = nullptr;
    nvmlDeviceGetUtilizationRatesFn pGetUtil = nullptr;
    nvmlDeviceGetMemoryInfoFn pGetMem = nullptr;
    nvmlDeviceGetPowerUsageFn pGetPower = nullptr;
    nvmlDeviceGetPowerLimitFn pGetPowerLimit = nullptr;

    void InitPdh() {
        ClosePdh();
        if (PdhOpenQueryW(nullptr, 0, &pdhQuery) == ERROR_SUCCESS) {
            if (PdhAddEnglishCounterW(pdhQuery, L"\\GPU Engine(*)\\Utilization Percentage", 0, &pdhGpuCounter) == ERROR_SUCCESS) {
                PdhCollectQueryData(pdhQuery);
                pdhReady = true;
                pdhPrimed = false;
            } else {
                ClosePdh();
            }
        }
    }

    void ClosePdh() {
        if (pdhQuery) {
            PdhCloseQuery(pdhQuery);
            pdhQuery = nullptr;
        }
        pdhGpuCounter = nullptr;
        pdhReady = false;
        pdhPrimed = false;
    }

    void InitNvml() {
        if (nvmlAttempted) return;
        nvmlAttempted = true;
        nvmlDll = LoadLibraryW(L"nvml.dll");
        if (!nvmlDll) {
            // Standard NVIDIA driver installation path fallback
            wchar_t sysDir[MAX_PATH]{};
            if (GetSystemDirectoryW(sysDir, MAX_PATH)) {
                std::wstring p = std::wstring(sysDir) + L"\\nvml.dll";
                nvmlDll = LoadLibraryW(p.c_str());
            }
        }
        if (!nvmlDll) return;

        auto pInit = reinterpret_cast<nvmlInitFn>(GetProcAddress(nvmlDll, "nvmlInit_v2"));
        if (!pInit) pInit = reinterpret_cast<nvmlInitFn>(GetProcAddress(nvmlDll, "nvmlInit"));
        pShutdown = reinterpret_cast<nvmlShutdownFn>(GetProcAddress(nvmlDll, "nvmlShutdown"));
        pGetCount = reinterpret_cast<nvmlDeviceGetCountFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetCount_v2"));
        if (!pGetCount) pGetCount = reinterpret_cast<nvmlDeviceGetCountFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetCount"));
        pGetHandle = reinterpret_cast<nvmlDeviceGetHandleByIndexFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetHandleByIndex_v2"));
        if (!pGetHandle) pGetHandle = reinterpret_cast<nvmlDeviceGetHandleByIndexFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetHandleByIndex"));
        pGetName = reinterpret_cast<nvmlDeviceGetNameFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetName"));
        pGetTemp = reinterpret_cast<nvmlDeviceGetTemperatureFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetTemperature"));
        pGetClock = reinterpret_cast<nvmlDeviceGetClockInfoFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetClockInfo"));
        pGetUtil = reinterpret_cast<nvmlDeviceGetUtilizationRatesFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetUtilizationRates"));
        pGetMem = reinterpret_cast<nvmlDeviceGetMemoryInfoFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetMemoryInfo"));
        pGetPower = reinterpret_cast<nvmlDeviceGetPowerUsageFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetPowerUsage"));
        pGetPowerLimit = reinterpret_cast<nvmlDeviceGetPowerLimitFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetEnforcedPowerLimit"));
        if (!pGetPowerLimit) pGetPowerLimit = reinterpret_cast<nvmlDeviceGetPowerLimitFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetPowerManagementLimit"));

        if (pInit && pGetCount && pGetHandle && pInit() == 0) {
            nvmlReady = true;
        }
    }

    ~Impl() {
        ClosePdh();
        if (nvmlReady && pShutdown) {
            pShutdown();
        }
        if (nvmlDll) {
            FreeLibrary(nvmlDll);
            nvmlDll = nullptr;
        }
    }
};

GpuMonitor::GpuMonitor() : impl_(std::make_unique<Impl>()) {
    impl_->InitPdh();
    impl_->InitNvml();
}

GpuMonitor::~GpuMonitor() = default;

void GpuMonitor::Reinit() {
    impl_->InitPdh();
}

void GpuMonitor::Sample(GpuSnapshot& out) {
    out.adapters.clear();

    // 1. Enumerate DXGI adapters + live VRAM info
    Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) && factory) {
        for (UINT i = 0;; ++i) {
            Microsoft::WRL::ComPtr<IDXGIAdapter1> ad1;
            if (factory->EnumAdapters1(i, &ad1) == DXGI_ERROR_NOT_FOUND) break;
            DXGI_ADAPTER_DESC1 desc{};
            if (FAILED(ad1->GetDesc1(&desc))) continue;
            if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;

            GpuDeviceSnapshot dev;
            dev.name = desc.Description;
            dev.luidLow = desc.AdapterLuid.LowPart;
            dev.luidHigh = desc.AdapterLuid.HighPart;
            dev.dedicatedTotalBytes = desc.DedicatedVideoMemory;

            Microsoft::WRL::ComPtr<IDXGIAdapter3> ad3;
            if (SUCCEEDED(ad1.As(&ad3)) && ad3) {
                DXGI_QUERY_VIDEO_MEMORY_INFO localMem{};
                if (SUCCEEDED(ad3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &localMem))) {
                    dev.dedicatedUsedBytes = localMem.CurrentUsage;
                }
                DXGI_QUERY_VIDEO_MEMORY_INFO nonLocalMem{};
                if (SUCCEEDED(ad3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &nonLocalMem))) {
                    dev.sharedUsedBytes = nonLocalMem.CurrentUsage;
                }
            }
            if (dev.dedicatedTotalBytes > 0) {
                dev.memoryUtilizationPct = std::clamp(
                    (static_cast<double>(dev.dedicatedUsedBytes) / static_cast<double>(dev.dedicatedTotalBytes)) * 100.0,
                    0.0, 100.0);
            }
            out.adapters.push_back(std::move(dev));
        }
    }

    // 2. Collect per-LUID engine utilization via PDH
    if (impl_->pdhReady && impl_->pdhQuery && impl_->pdhGpuCounter) {
        if (PdhCollectQueryData(impl_->pdhQuery) == ERROR_SUCCESS) {
            if (!impl_->pdhPrimed) {
                impl_->pdhPrimed = true;
            } else {
                DWORD bufSize = 0;
                DWORD itemCount = 0;
                PDH_STATUS st = PdhGetFormattedCounterArrayW(
                    impl_->pdhGpuCounter, PDH_FMT_DOUBLE, &bufSize, &itemCount, nullptr);
                if (st == PDH_MORE_DATA && bufSize > 0) {
                    impl_->pdhBuf.resize((bufSize / sizeof(wchar_t)) + 2);
                    auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(impl_->pdhBuf.data());
                    if (PdhGetFormattedCounterArrayW(
                            impl_->pdhGpuCounter, PDH_FMT_DOUBLE, &bufSize, &itemCount, items) == ERROR_SUCCESS) {
                        // Map (luidKey -> engtype -> sum)
                        std::map<std::wstring, std::map<std::wstring, double>> perAdapterEngine;
                        for (DWORD idx = 0; idx < itemCount; ++idx) {
                            if (items[idx].FmtValue.CStatus != ERROR_SUCCESS || !items[idx].szName) continue;
                            std::wstring inst = ToLowerW(items[idx].szName);
                            // Format: pid_1234_luid_0x00000000_0x00012345_phys_0_eng_0_engtype_3D
                            size_t lpos = inst.find(L"luid_");
                            if (lpos == std::wstring::npos) continue;
                            size_t epos = inst.find(L"engtype_");
                            std::wstring engType = (epos != std::wstring::npos) ? inst.substr(epos + 8) : L"3d";
                            // Extract luid_0xXXXXXXXX_0xYYYYYYYY
                            size_t p1 = inst.find(L'_', lpos + 5);
                            if (p1 == std::wstring::npos) continue;
                            size_t p2 = inst.find(L'_', p1 + 1);
                            std::wstring luidKey = inst.substr(lpos + 5, (p2 == std::wstring::npos ? inst.size() : p2) - (lpos + 5));
                            perAdapterEngine[luidKey][engType] += items[idx].FmtValue.doubleValue;
                        }

                        for (auto& dev : out.adapters) {
                            wchar_t luidStr[64];
                            std::swprintf(luidStr, std::size(luidStr), L"0x%08x_0x%08x",
                                static_cast<unsigned int>(dev.luidHigh),
                                static_cast<unsigned int>(dev.luidLow));
                            auto it = perAdapterEngine.find(ToLowerW(luidStr));
                            if (it != perAdapterEngine.end()) {
                                double best = 0.0;
                                for (const auto& [eng, val] : it->second) {
                                    best = std::max(best, val);
                                }
                                dev.utilizationPct = std::clamp(best, 0.0, 100.0);
                            }
                        }
                    }
                }
            }
        }
    }

    // 3. Optional NVML enrichment for NVIDIA GPUs (temperature, clocks, utilization)
    if (impl_->nvmlReady && impl_->pGetCount && impl_->pGetHandle) {
        unsigned int nvCount = 0;
        if (impl_->pGetCount(&nvCount) == 0) {
            for (unsigned int i = 0; i < nvCount; ++i) {
                nvmlDevice_t nvDev = nullptr;
                if (impl_->pGetHandle(i, &nvDev) != 0 || !nvDev) continue;
                char nameBuf[128]{};
                std::wstring nvName;
                if (impl_->pGetName && impl_->pGetName(nvDev, nameBuf, sizeof(nameBuf)) == 0) {
                    int n = MultiByteToWideChar(CP_UTF8, 0, nameBuf, -1, nullptr, 0);
                    if (n > 1) {
                        nvName.resize(static_cast<size_t>(n - 1));
                        MultiByteToWideChar(CP_UTF8, 0, nameBuf, -1, nvName.data(), n);
                    }
                }
                std::wstring nvLower = ToLowerW(nvName);

                for (auto& dev : out.adapters) {
                    std::wstring devLower = ToLowerW(dev.name);
                    if ((!nvLower.empty() && (devLower.find(nvLower) != std::wstring::npos || nvLower.find(devLower) != std::wstring::npos)) ||
                        (devLower.find(L"nvidia") != std::wstring::npos && nvCount == 1)) {
                        unsigned int tempC = 0;
                        if (impl_->pGetTemp && impl_->pGetTemp(nvDev, 0 /*NVML_TEMPERATURE_GPU*/, &tempC) == 0) {
                            dev.temperatureC = static_cast<double>(tempC);
                        }
                        unsigned int gfxClk = 0, memClk = 0;
                        if (impl_->pGetClock && impl_->pGetClock(nvDev, 0 /*NVML_CLOCK_GRAPHICS*/, &gfxClk) == 0) {
                            dev.coreClockMhz = static_cast<double>(gfxClk);
                        }
                        if (impl_->pGetClock && impl_->pGetClock(nvDev, 2 /*NVML_CLOCK_MEM*/, &memClk) == 0) {
                            dev.memoryClockMhz = static_cast<double>(memClk);
                        }
                        nvmlUtilization_t util{};
                        if (impl_->pGetUtil && impl_->pGetUtil(nvDev, &util) == 0) {
                            if (dev.utilizationPct <= 0.1 && util.gpu > 0) {
                                dev.utilizationPct = std::clamp(static_cast<double>(util.gpu), 0.0, 100.0);
                            }
                        }
                        nvmlMemory_t mem{};
                        if (impl_->pGetMem && impl_->pGetMem(nvDev, &mem) == 0 && mem.total > 0) {
                            dev.dedicatedTotalBytes = mem.total;
                            if (dev.dedicatedUsedBytes == 0) {
                                dev.dedicatedUsedBytes = mem.used;
                                dev.memoryUtilizationPct = std::clamp(
                                    (static_cast<double>(mem.used) / static_cast<double>(mem.total)) * 100.0,
                                    0.0, 100.0);
                            }
                        }
                        unsigned int powerMw = 0;
                        if (impl_->pGetPower && impl_->pGetPower(nvDev, &powerMw) == 0 && powerMw > 0) {
                            dev.powerWatts = static_cast<double>(powerMw) / 1000.0;
                        }
                        unsigned int limitMw = 0;
                        if (impl_->pGetPowerLimit && impl_->pGetPowerLimit(nvDev, &limitMw) == 0 && limitMw > 0) {
                            dev.powerLimitWatts = static_cast<double>(limitMw) / 1000.0;
                        }
                    }
                }
            }
        }
    }

    // Prefer discrete GPU as primary when multiple adapters exist (largest dedicated VRAM)
    if (!out.adapters.empty()) {
        size_t bestIdx = 0;
        uint64_t bestVram = out.adapters[0].dedicatedTotalBytes;
        for (size_t i = 1; i < out.adapters.size(); ++i) {
            if (out.adapters[i].dedicatedTotalBytes > bestVram) {
                bestVram = out.adapters[i].dedicatedTotalBytes;
                bestIdx = i;
            }
        }
        out.primaryIndex = bestIdx;
    }
}

} // namespace byteon
