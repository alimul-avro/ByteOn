#pragma once

#include "Snapshot.h"
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace byteon {

struct RecordedSample {
    int64_t timestampMs = 0;
    double elapsedSec = 0.0;
    double cpuPct = 0.0;
    double cpuTempC = 0.0;
    double ramPct = 0.0;
    double ramUsedGb = 0.0;
    double gpuPct = 0.0;
    double gpuTempC = 0.0;
    double netDownMbps = 0.0;
    double netUpMbps = 0.0;
    double powerTotalW = 0.0;
    double batteryPct = 0.0;
};

class TelemetryRecorder {
public:
    void Start();
    void Stop();
    bool IsRecording() const;
    size_t SampleCount() const;
    void Record(const SystemSnapshot& snap);
    bool ExportCsv(const std::wstring& path, std::wstring& errOut) const;
    bool ExportJson(const std::wstring& path, std::wstring& errOut) const;

private:
    mutable std::mutex mutex_;
    bool recording_ = false;
    int64_t startTimestampMs_ = 0;
    std::vector<RecordedSample> samples_;
};

} // namespace byteon
