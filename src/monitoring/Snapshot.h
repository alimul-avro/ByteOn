#pragma once

#include "../core/RingBuffer.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace byteon {

constexpr size_t kHistoryCapacity = 300; // Up to 5 minutes at 1s interval

struct CpuSnapshot {
    std::wstring modelName = L"Processor";
    uint32_t physicalCores = 0;
    uint32_t logicalCores = 0;
    double utilizationPct = 0.0;
    double frequencyMhz = 0.0;
    double baseFrequencyMhz = 0.0;
    std::optional<double> temperatureC;
    std::optional<double> packagePowerWatts;
    std::vector<double> perCorePct;
    std::vector<double> perCoreMhz;
};

struct MemorySnapshot {
    uint64_t totalBytes = 0;
    uint64_t usedBytes = 0;
    uint64_t availableBytes = 0;
    double utilizationPct = 0.0;
    uint64_t pagefileTotalBytes = 0;
    uint64_t pagefileUsedBytes = 0;
};

struct GpuDeviceSnapshot {
    std::wstring name;
    uint64_t luidLow = 0;
    int64_t luidHigh = 0;
    double utilizationPct = 0.0;
    uint64_t dedicatedTotalBytes = 0;
    uint64_t dedicatedUsedBytes = 0;
    uint64_t sharedUsedBytes = 0;
    double memoryUtilizationPct = 0.0;
    std::optional<double> temperatureC;
    std::optional<double> coreClockMhz;
    std::optional<double> memoryClockMhz;
    std::optional<double> powerWatts;
    std::optional<double> powerLimitWatts;
    std::wstring powerSource;
    bool isSoftwareAdapter = false;
};

struct GpuSnapshot {
    std::vector<GpuDeviceSnapshot> adapters;
    size_t primaryIndex = 0;

    bool HasGpu() const { return !adapters.empty(); }
    const GpuDeviceSnapshot* Primary() const {
        if (adapters.empty()) return nullptr;
        size_t idx = (primaryIndex < adapters.size()) ? primaryIndex : 0;
        return &adapters[idx];
    }
};

struct NetworkAdapterInfo {
    std::string id;
    std::wstring friendlyName;
    std::wstring description;
    std::wstring ipv4;
    uint64_t linkSpeedBps = 0;
    double downBytesPerSec = 0.0;
    double upBytesPerSec = 0.0;
    uint64_t sessionDownBytes = 0;
    uint64_t sessionUpBytes = 0;
    bool isUp = false;
};

struct NetworkSnapshot {
    std::string activeAdapterId = "auto";
    std::wstring activeAdapterName = L"All Active Adapters";
    double downBytesPerSec = 0.0;
    double upBytesPerSec = 0.0;
    double combinedBytesPerSec = 0.0;
    uint64_t sessionDownBytes = 0;
    uint64_t sessionUpBytes = 0;
    uint64_t totalDownBytes = 0;
    uint64_t totalUpBytes = 0;
    std::vector<NetworkAdapterInfo> adapters;
};

struct StorageVolumeInfo {
    std::wstring rootPath; // e.g. L"C:\\"
    std::wstring label;
    std::wstring fileSystem;
    uint64_t totalBytes = 0;
    uint64_t freeBytes = 0;
    uint64_t usedBytes = 0;
    double usedPct = 0.0;
};

struct StorageSnapshot {
    double activeTimePct = 0.0;
    double readBytesPerSec = 0.0;
    double writeBytesPerSec = 0.0;
    std::optional<double> primaryTempC;
    std::vector<StorageVolumeInfo> volumes;
    uint64_t totalCapacityBytes = 0;
    uint64_t totalFreeBytes = 0;
};

enum class BatteryChargeState : uint8_t {
    NotPresent = 0,
    Discharging = 1,
    Charging = 2,
    FullOnAC = 3,
    Unknown = 4
};

struct BatteryEventRecord {
    std::string timestampIso;
    std::string eventType;   // "plugged_in", "unplugged", "full_charge", "session"
    std::string source;      // "ByteOn-observed" or "Windows-reported"
    double batteryPercent = 0.0;
    int64_t durationSeconds = -1;
    std::optional<double> healthPercent;
};

struct BatterySnapshot {
    bool present = false;
    bool acOnline = true;
    BatteryChargeState state = BatteryChargeState::NotPresent;
    double percentage = 0.0;
    std::optional<double> healthPercent;
    std::optional<double> wearPercent;
    std::optional<uint32_t> designCapacityMwh;
    std::optional<uint32_t> fullChargeCapacityMwh;
    std::optional<uint32_t> currentCapacityMwh;
    std::optional<int32_t> rateMw;         // + charging, - discharging
    std::optional<uint32_t> voltageMv;
    std::optional<uint32_t> cycleCount;
    std::wstring manufacturer;
    std::optional<int64_t> estimatedRemainingSeconds;
    int64_t timeOnBatterySeconds = 0;
    std::string lastPluggedInIso;
    std::string lastUnpluggedIso;
    std::string lastFullChargeIso;
    std::optional<int64_t> lastChargeDurationSec;
    std::vector<BatteryEventRecord> recentEvents;
};

struct ProcessEntry {
    uint32_t pid = 0;
    uint32_t parentPid = 0;
    std::wstring name;
    std::wstring exePath;
    double cpuPct = 0.0;
    uint64_t workingSetBytes = 0;
    uint64_t privateBytes = 0;
    double ioReadBytesPerSec = 0.0;
    double ioWriteBytesPerSec = 0.0;
    uint32_t threadCount = 0;
    uint32_t netConnections = 0;
};

struct ProcessSnapshot {
    uint32_t totalProcesses = 0;
    uint32_t totalThreads = 0;
    std::vector<ProcessEntry> processes;
};

struct PowerRailReading {
    std::wstring name;
    double watts = 0.0;
    std::wstring source;
};

struct PowerSnapshot {
    std::optional<double> cpuPackageWatts;
    std::optional<double> cpuCoresWatts;
    std::optional<double> igpuWatts;
    std::optional<double> dramWatts;
    std::optional<double> gpuWatts;
    std::optional<double> gpuPowerLimitWatts;
    std::wstring gpuPowerSource;
    bool gpuPowerIsIgpuRapl = false;
    std::optional<double> acpiPlatformWatts;
    std::optional<double> batteryDischargeWatts;
    std::optional<double> totalSystemWatts;
    std::wstring totalSourceLabel;
    double sessionEnergyWh = 0.0;
    std::vector<PowerRailReading> rails;
};

struct MetricHistory {
    RingBuffer<float, kHistoryCapacity> cpuPct;
    RingBuffer<float, kHistoryCapacity> ramPct;
    RingBuffer<float, kHistoryCapacity> gpuPct;
    RingBuffer<float, kHistoryCapacity> netDownKbps;
    RingBuffer<float, kHistoryCapacity> netUpKbps;
    RingBuffer<float, kHistoryCapacity> diskActivePct;
    RingBuffer<float, kHistoryCapacity> batteryPct;
    RingBuffer<float, kHistoryCapacity> cpuPowerW;
    RingBuffer<float, kHistoryCapacity> gpuPowerW;
    RingBuffer<float, kHistoryCapacity> totalPowerW;
};

struct SystemSnapshot {
    uint64_t sequence = 0;
    int64_t timestampMs = 0;
    CpuSnapshot cpu;
    MemorySnapshot memory;
    GpuSnapshot gpu;
    NetworkSnapshot network;
    StorageSnapshot storage;
    BatterySnapshot battery;
    ProcessSnapshot processes;
    PowerSnapshot power;
    MetricHistory history;
    bool alertActive = false;
    std::wstring alertSummary;
};

} // namespace byteon
