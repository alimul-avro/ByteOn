#include "BatteryHistoryStore.h"
#include "../core/Json.h"
#include "../core/WinUtils.h"

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace byteon {

namespace {
int64_t NowEpochSec() {
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
} // namespace

BatteryHistoryStore::BatteryHistoryStore()
    : path_(GetAppDataDir() / L"battery_history.json") {
    Load();
}

BatteryHistoryStore::BatteryHistoryStore(std::filesystem::path customPath)
    : path_(std::move(customPath)) {
    Load();
}

std::string BatteryHistoryStore::CurrentIsoUtc() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02u %02u:%02u:%02u",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

void BatteryHistoryStore::Load() {
    auto txt = ReadTextFileUtf8(path_);
    if (!txt) return;
    auto parsed = JsonValue::Parse(*txt);
    if (!parsed || !parsed->IsObject()) return;

    lastPluggedInIso_ = parsed->Get("lastPluggedInIso").AsString("");
    lastUnpluggedIso_ = parsed->Get("lastUnpluggedIso").AsString("");
    lastFullChargeIso_ = parsed->Get("lastFullChargeIso").AsString("");
    if (parsed->Has("lastChargeDurationSec")) {
        int64_t d = parsed->Get("lastChargeDurationSec").AsInt64(-1);
        if (d >= 0) lastChargeDurationSec_ = d;
    }

    events_.clear();
    const auto& arr = parsed->Get("events");
    if (arr.IsArray()) {
        for (const auto& item : arr.AsArray()) {
            if (!item.IsObject()) continue;
            BatteryEventRecord rec;
            rec.timestampIso = item.Get("timestamp").AsString("");
            rec.eventType = item.Get("eventType").AsString("");
            rec.source = item.Get("source").AsString("ByteOn-observed");
            rec.batteryPercent = item.Get("batteryPercent").AsDouble(0.0);
            rec.durationSeconds = item.Get("durationSeconds").AsInt64(-1);
            if (item.Has("healthPercent")) {
                rec.healthPercent = item.Get("healthPercent").AsDouble();
            }
            events_.push_back(std::move(rec));
        }
    }
}

void BatteryHistoryStore::Flush() {
    if (!dirty_) return;
    JsonValue root = JsonValue::MakeObject();
    root.Set("lastPluggedInIso", lastPluggedInIso_);
    root.Set("lastUnpluggedIso", lastUnpluggedIso_);
    root.Set("lastFullChargeIso", lastFullChargeIso_);
    if (lastChargeDurationSec_) {
        root.Set("lastChargeDurationSec", *lastChargeDurationSec_);
    }

    JsonValue arr = JsonValue::MakeArray();
    for (const auto& ev : events_) {
        JsonValue item = JsonValue::MakeObject();
        item.Set("timestamp", ev.timestampIso);
        item.Set("eventType", ev.eventType);
        item.Set("source", ev.source);
        item.Set("batteryPercent", ev.batteryPercent);
        item.Set("durationSeconds", ev.durationSeconds);
        if (ev.healthPercent) {
            item.Set("healthPercent", *ev.healthPercent);
        }
        arr.Push(std::move(item));
    }
    root.Set("events", std::move(arr));

    if (WriteTextFileUtf8Atomic(path_, root.Dump(2))) {
        dirty_ = false;
    }
}

void BatteryHistoryStore::AppendEvent(BatteryEventRecord rec) {
    events_.push_back(std::move(rec));
    if (events_.size() > 200) {
        events_.erase(events_.begin(), events_.begin() + static_cast<ptrdiff_t>(events_.size() - 200));
    }
    dirty_ = true;
}

void BatteryHistoryStore::ObserveState(
    bool present,
    bool acOnline,
    BatteryChargeState state,
    double percentage,
    std::optional<double> healthPercent) {
    if (!present) return;

    const int64_t now = NowEpochSec();
    const std::string ts = CurrentIsoUtc();

    if (!initialized_) {
        initialized_ = true;
        prevAcOnline_ = acOnline;
        prevState_ = state;
        if (!acOnline) {
            unpluggedEpochSec_ = now;
        } else if (state == BatteryChargeState::Charging) {
            chargeStartEpochSec_ = now;
        }
        return;
    }

    if (acOnline != prevAcOnline_) {
        if (!acOnline) {
            // Transitioned from AC -> Battery
            unpluggedEpochSec_ = now;
            lastUnpluggedIso_ = ts;
            chargeStartEpochSec_ = -1;
            AppendEvent({ts, "unplugged", "ByteOn-observed", percentage, -1, healthPercent});
        } else {
            // Transitioned from Battery -> AC
            int64_t batDuration = (unpluggedEpochSec_ >= 0) ? std::max<int64_t>(0, now - unpluggedEpochSec_) : -1;
            if (batDuration >= 0) {
                AppendEvent({ts, "session", "ByteOn-observed", percentage, batDuration, healthPercent});
            }
            unpluggedEpochSec_ = -1;
            lastPluggedInIso_ = ts;
            if (state == BatteryChargeState::Charging) {
                chargeStartEpochSec_ = now;
            }
            AppendEvent({ts, "plugged_in", "ByteOn-observed", percentage, -1, healthPercent});
        }
        Flush();
    }

    if (state == BatteryChargeState::Charging && prevState_ != BatteryChargeState::Charging) {
        chargeStartEpochSec_ = now;
    }

    if (state == BatteryChargeState::FullOnAC && prevState_ != BatteryChargeState::FullOnAC) {
        lastFullChargeIso_ = ts;
        int64_t chgDur = (chargeStartEpochSec_ >= 0) ? std::max<int64_t>(0, now - chargeStartEpochSec_) : -1;
        if (chgDur >= 0) lastChargeDurationSec_ = chgDur;
        chargeStartEpochSec_ = -1;
        AppendEvent({ts, "full_charge", "ByteOn-observed", percentage, chgDur, healthPercent});
        Flush();
    }

    prevAcOnline_ = acOnline;
    prevState_ = state;
}

void BatteryHistoryStore::PopulateSummary(BatterySnapshot& out) const {
    if (!out.present) return;
    if (!out.acOnline && unpluggedEpochSec_ >= 0) {
        out.timeOnBatterySeconds = std::max<int64_t>(0, NowEpochSec() - unpluggedEpochSec_);
    } else {
        out.timeOnBatterySeconds = 0;
    }
    out.lastPluggedInIso = lastPluggedInIso_;
    out.lastUnpluggedIso = lastUnpluggedIso_;
    out.lastFullChargeIso = lastFullChargeIso_;
    out.lastChargeDurationSec = lastChargeDurationSec_;
    out.recentEvents = events_;
}

} // namespace byteon
