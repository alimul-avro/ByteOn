#include "TelemetryRecorder.h"

#include <cstdio>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace byteon {

void TelemetryRecorder::Start() {
    std::lock_guard lock(mutex_);
    samples_.clear();
    samples_.reserve(512);
    startTimestampMs_ = 0;
    recording_ = true;
}

void TelemetryRecorder::Stop() {
    std::lock_guard lock(mutex_);
    recording_ = false;
}

bool TelemetryRecorder::IsRecording() const {
    std::lock_guard lock(mutex_);
    return recording_;
}

size_t TelemetryRecorder::SampleCount() const {
    std::lock_guard lock(mutex_);
    return samples_.size();
}

void TelemetryRecorder::Record(const SystemSnapshot& snap) {
    std::lock_guard lock(mutex_);
    if (!recording_) return;
    if (samples_.size() >= 172800) return; // Cap ~48h @ 1Hz in memory

    if (startTimestampMs_ == 0) {
        startTimestampMs_ = snap.timestampMs;
    }

    RecordedSample r;
    r.timestampMs = snap.timestampMs;
    r.elapsedSec = static_cast<double>(snap.timestampMs - startTimestampMs_) / 1000.0;
    r.cpuPct = snap.cpu.utilizationPct;
    r.cpuTempC = snap.cpu.temperatureC.value_or(0.0);
    r.ramPct = snap.memory.utilizationPct;
    r.ramUsedGb = static_cast<double>(snap.memory.usedBytes) / (1024.0 * 1024.0 * 1024.0);
    const auto* gpu = snap.gpu.Primary();
    r.gpuPct = gpu ? gpu->utilizationPct : 0.0;
    r.gpuTempC = (gpu && gpu->temperatureC) ? *gpu->temperatureC : 0.0;
    r.netDownMbps = (snap.network.downBytesPerSec * 8.0) / 1000000.0;
    r.netUpMbps = (snap.network.upBytesPerSec * 8.0) / 1000000.0;
    r.powerTotalW = snap.power.totalSystemWatts.value_or(0.0);
    r.batteryPct = snap.battery.present ? static_cast<double>(snap.battery.percentage) : 0.0;
    samples_.push_back(r);
}

bool TelemetryRecorder::ExportCsv(const std::wstring& path, std::wstring& errOut) const {
    std::vector<RecordedSample> copy;
    {
        std::lock_guard lock(mutex_);
        copy = samples_;
    }

    FILE* fp = nullptr;
    if (_wfopen_s(&fp, path.c_str(), L"wb") != 0 || !fp) {
        errOut = L"Unable to open output CSV file.";
        return false;
    }

    std::ostringstream oss;
    oss << "timestamp_ms,elapsed_sec,cpu_pct,cpu_temp_c,ram_pct,ram_used_gb,gpu_pct,gpu_temp_c,net_down_mbps,net_up_mbps,power_watts,battery_pct\r\n";
    oss << std::fixed << std::setprecision(2);
    for (const auto& s : copy) {
        oss << s.timestampMs << ','
            << s.elapsedSec << ','
            << s.cpuPct << ','
            << s.cpuTempC << ','
            << s.ramPct << ','
            << s.ramUsedGb << ','
            << s.gpuPct << ','
            << s.gpuTempC << ','
            << s.netDownMbps << ','
            << s.netUpMbps << ','
            << s.powerTotalW << ','
            << s.batteryPct << "\r\n";
    }
    const std::string data = oss.str();
    const size_t written = std::fwrite(data.data(), 1, data.size(), fp);
    std::fclose(fp);
    if (written != data.size()) {
        errOut = L"Failed writing all CSV bytes.";
        return false;
    }
    errOut.clear();
    return true;
}

bool TelemetryRecorder::ExportJson(const std::wstring& path, std::wstring& errOut) const {
    std::vector<RecordedSample> copy;
    {
        std::lock_guard lock(mutex_);
        copy = samples_;
    }

    FILE* fp = nullptr;
    if (_wfopen_s(&fp, path.c_str(), L"wb") != 0 || !fp) {
        errOut = L"Unable to open output JSON file.";
        return false;
    }

    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2);
    oss << "{\n  \"sampleCount\": " << copy.size() << ",\n  \"samples\": [\n";
    for (size_t i = 0; i < copy.size(); ++i) {
        const auto& s = copy[i];
        oss << "    {\"timestampMs\":" << s.timestampMs
            << ",\"elapsedSec\":" << s.elapsedSec
            << ",\"cpuPct\":" << s.cpuPct
            << ",\"cpuTempC\":" << s.cpuTempC
            << ",\"ramPct\":" << s.ramPct
            << ",\"ramUsedGb\":" << s.ramUsedGb
            << ",\"gpuPct\":" << s.gpuPct
            << ",\"gpuTempC\":" << s.gpuTempC
            << ",\"netDownMbps\":" << s.netDownMbps
            << ",\"netUpMbps\":" << s.netUpMbps
            << ",\"powerWatts\":" << s.powerTotalW
            << ",\"batteryPct\":" << s.batteryPct << "}";
        if (i + 1 < copy.size()) oss << ',';
        oss << '\n';
    }
    oss << "  ]\n}\n";
    const std::string data = oss.str();
    const size_t written = std::fwrite(data.data(), 1, data.size(), fp);
    std::fclose(fp);
    if (written != data.size()) {
        errOut = L"Failed writing all JSON bytes.";
        return false;
    }
    errOut.clear();
    return true;
}

} // namespace byteon
