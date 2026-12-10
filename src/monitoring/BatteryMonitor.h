#pragma once

#include "BatteryHistoryStore.h"
#include "Snapshot.h"
#include <utility>

namespace byteon {

class BatteryMonitor {
public:
    BatteryMonitor();
    ~BatteryMonitor();

    void Sample(BatterySnapshot& out);
    void FlushHistory();

    // Pure helper for deterministic unit testing: returns (healthPct, wearPct)
    static std::optional<std::pair<double, double>> ComputeHealthAndWear(
        uint32_t designCapacityMwh,
        uint32_t fullChargeCapacityMwh);

private:
    BatteryHistoryStore history_;
};

} // namespace byteon
