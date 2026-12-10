#pragma once

#include "Snapshot.h"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace byteon {

class BatteryHistoryStore {
public:
    BatteryHistoryStore();
    explicit BatteryHistoryStore(std::filesystem::path customPath);

    void Load();
    void Flush();

    void ObserveState(
        bool present,
        bool acOnline,
        BatteryChargeState state,
        double percentage,
        std::optional<double> healthPercent);

    void PopulateSummary(BatterySnapshot& out) const;
    const std::vector<BatteryEventRecord>& Events() const { return events_; }

private:
    static std::string CurrentIsoUtc();
    void AppendEvent(BatteryEventRecord rec);

    std::filesystem::path path_;
    bool initialized_ = false;
    bool prevAcOnline_ = true;
    BatteryChargeState prevState_ = BatteryChargeState::NotPresent;
    int64_t unpluggedEpochSec_ = -1;
    int64_t chargeStartEpochSec_ = -1;

    std::string lastPluggedInIso_;
    std::string lastUnpluggedIso_;
    std::string lastFullChargeIso_;
    std::optional<int64_t> lastChargeDurationSec_;
    std::vector<BatteryEventRecord> events_;
    bool dirty_ = false;
};

} // namespace byteon
