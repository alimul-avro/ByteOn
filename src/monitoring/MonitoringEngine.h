#pragma once

#include "Snapshot.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace byteon {

class CpuMonitor;
class MemoryMonitor;
class GpuMonitor;
class NetworkMonitor;
class StorageMonitor;
class BatteryMonitor;
class ProcessMonitor;
class PowerMonitor;

struct MonitoringSettings {
    int refreshIntervalMs = 1000;
    bool lowEndMode = false;
    bool enableCpu = true;
    bool enableRam = true;
    bool enableGpu = true;
    bool enableNetwork = true;
    bool enableStorage = true;
    bool enableBattery = true;
    bool enableProcesses = true;
    bool enablePower = true;
    std::string selectedNetworkAdapterId = "auto";
};

struct AlertSettings {
    bool enabled = false;
    int cpuThresholdPct = 90;
    int ramThresholdPct = 90;
    int tempThresholdC = 85;
    int batteryLowPct = 20;
    int sustainSeconds = 5;
    bool quietHours = false;
    int quietStartHour = 23;
    int quietEndHour = 7;
    bool alertCpu = true;
    bool alertRam = true;
    bool alertTemp = true;
    bool alertBattery = true;
    bool alertDisk = true;
    int diskLowPct = 10;
};

class MonitoringEngine {
public:
    using SnapshotCallback = std::function<void(const std::shared_ptr<const SystemSnapshot>&)>;
    using AlertCallback = std::function<void(const std::wstring& title, const std::wstring& message)>;

    MonitoringEngine();
    ~MonitoringEngine();

    MonitoringEngine(const MonitoringEngine&) = delete;
    MonitoringEngine& operator=(const MonitoringEngine&) = delete;

    void Start();
    void Stop();

    void UpdateSettings(const MonitoringSettings& settings);
    MonitoringSettings GetSettings() const;
    void UpdateAlertSettings(const AlertSettings& alerts);
    void SetAlertCallback(AlertCallback cb);

    std::shared_ptr<const SystemSnapshot> GetLatestSnapshot() const;
    void SampleOnceNow();

    uint64_t Subscribe(SnapshotCallback cb);
    void Unsubscribe(uint64_t token);

    void OnPowerSuspend();
    void OnPowerResume();

    void SetProcessesViewActive(bool active);
    void RequestImmediateSample();

private:
    void WorkerLoop();
    void CollectTick(bool forceProcesses = false);

    mutable std::mutex stateMutex_;
    MonitoringSettings settings_;
    AlertSettings alertSettings_;
    std::shared_ptr<const SystemSnapshot> latest_;
    MetricHistory history_;
    uint64_t sequence_ = 0;

    int64_t cpuSustainMs_ = 0;
    int64_t ramSustainMs_ = 0;
    int64_t tempSustainMs_ = 0;
    int64_t batSustainMs_ = 0;
    int64_t lastAlertTickMs_ = 0;
    int64_t lastEvalTickMs_ = 0;
    AlertCallback onAlert_;

    mutable std::mutex subMutex_;
    struct Subscriber {
        uint64_t id;
        SnapshotCallback cb;
    };
    std::vector<Subscriber> subscribers_;
    uint64_t nextSubId_ = 1;

    std::atomic<bool> running_{false};
    std::atomic<bool> suspended_{false};
    std::atomic<bool> needsReinit_{false};
    std::atomic<bool> processesViewActive_{false};
    std::atomic<bool> immediateSampleRequested_{false};
    std::condition_variable cv_;
    std::mutex cvMutex_;
    std::thread worker_;

    std::unique_ptr<CpuMonitor> cpuMon_;
    std::unique_ptr<MemoryMonitor> memMon_;
    std::unique_ptr<GpuMonitor> gpuMon_;
    std::unique_ptr<NetworkMonitor> netMon_;
    std::unique_ptr<StorageMonitor> storMon_;
    std::unique_ptr<BatteryMonitor> batMon_;
    std::unique_ptr<ProcessMonitor> procMon_;
    std::unique_ptr<PowerMonitor> powMon_;
};

} // namespace byteon
