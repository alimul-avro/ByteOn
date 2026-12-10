#pragma once

#include "Snapshot.h"
#include <memory>

namespace byteon {

class PowerMonitor {
public:
    PowerMonitor();
    ~PowerMonitor();

    void Sample(
        PowerSnapshot& out,
        const GpuSnapshot& gpuSnap,
        const BatterySnapshot& batSnap);
    void Reinit();

    // Pure aggregation helper for unit testing and deterministic telemetry.
    static void ComputeTotalSystemPower(PowerSnapshot& snap);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace byteon
