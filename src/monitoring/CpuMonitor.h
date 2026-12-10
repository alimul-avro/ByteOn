#pragma once

#include "Snapshot.h"
#include <cstdint>
#include <optional>
#include <vector>

namespace byteon {

class CpuMonitor {
public:
    CpuMonitor();
    ~CpuMonitor();

    void Sample(CpuSnapshot& out);
    void Reinit();

private:
    void LoadStaticCpuInfo();
    std::optional<double> QueryAcpiTemperatureC();
    std::optional<double> QueryPdhThermalZoneC();
    void ShutdownWmi();

    std::wstring modelName_ = L"Processor";
    uint32_t physicalCores_ = 0;
    uint32_t logicalCores_ = 0;

    bool hasPrevTimes_ = false;
    uint64_t prevIdle_ = 0;
    uint64_t prevKernel_ = 0;
    uint64_t prevUser_ = 0;

    struct CorePrevTimes {
        int64_t idle = 0;
        int64_t kernel = 0;
        int64_t user = 0;
    };
    std::vector<CorePrevTimes> prevPerCore_;

    struct WmiState;
    WmiState* wmi_ = nullptr;
    int tempPollCooldown_ = 0;
    std::optional<double> cachedTempC_;
};

} // namespace byteon
