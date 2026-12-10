#include "MonitoringEngine.h"
#include "../core/Logger.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <chrono>

namespace byteon {

// Phase 3 baseline empty-provider stubs replaced by full monitors in Phases 7-8.
class CpuMonitor {
public:
    void Sample(CpuSnapshot& out) {
        SYSTEM_INFO si{};
        GetSystemInfo(&si);
        out.logicalCores = si.dwNumberOfProcessors;
        out.physicalCores = si.dwNumberOfProcessors;
    }
    void Reinit() {}
};

class MemoryMonitor {
public:
    void Sample(MemorySnapshot& out) {
        MEMORYSTATUSEX ms{};
        ms.dwLength = sizeof(ms);
        if (GlobalMemoryStatusEx(&ms)) {
            out.totalBytes = ms.ullTotalPhys;
            out.availableBytes = ms.ullAvailPhys;
            out.usedBytes = (ms.ullTotalPhys >= ms.ullAvailPhys) ? (ms.ullTotalPhys - ms.ullAvailPhys) : 0;
            out.utilizationPct = static_cast<double>(ms.dwMemoryLoad);
        }
    }
};

class GpuMonitor {
public:
    void Sample(GpuSnapshot&) {}
    void Reinit() {}
};

class NetworkMonitor {
public:
    void Sample(NetworkSnapshot&, const std::string&) {}
    void Reinit() {}
    void FlushHistory() {}
};

class StorageMonitor {
public:
    void Sample(StorageSnapshot&) {}
    void Reinit() {}
};

class BatteryMonitor {
public:
    void Sample(BatterySnapshot& out) {
        SYSTEM_POWER_STATUS sps{};
        if (GetSystemPowerStatus(&sps)) {
            out.present = (sps.BatteryFlag != 128 && sps.BatteryFlag != 255);
            out.acOnline = (sps.ACLineStatus == 1);
            if (out.present && sps.BatteryLifePercent <= 100) {
                out.percentage = static_cast<double>(sps.BatteryLifePercent);
            }
        }
    }
};

MonitoringEngine::MonitoringEngine()
    : cpuMon_(std::make_unique<CpuMonitor>()),
      memMon_(std::make_unique<MemoryMonitor>()),
      gpuMon_(std::make_unique<GpuMonitor>()),
      netMon_(std::make_unique<NetworkMonitor>()),
      storMon_(std::make_unique<StorageMonitor>()),
      batMon_(std::make_unique<BatteryMonitor>()) {
    latest_ = std::make_shared<SystemSnapshot>();
}

MonitoringEngine::~MonitoringEngine() {
    Stop();
}

void MonitoringEngine::Start() {
    if (running_.exchange(true)) return;
    CollectTick();
    worker_ = std::thread(&MonitoringEngine::WorkerLoop, this);
    LOG_INFO("MonitoringEngine", "Started monitoring worker thread");
}

void MonitoringEngine::Stop() {
    if (!running_.exchange(false)) return;
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
    if (netMon_) netMon_->FlushHistory();
    LOG_INFO("MonitoringEngine", "Stopped monitoring worker thread");
}

void MonitoringEngine::UpdateSettings(const MonitoringSettings& settings) {
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        settings_ = settings;
        if (settings_.refreshIntervalMs < 250) settings_.refreshIntervalMs = 250;
        if (settings_.refreshIntervalMs > 10000) settings_.refreshIntervalMs = 10000;
    }
    cv_.notify_all();
}

MonitoringSettings MonitoringEngine::GetSettings() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return settings_;
}

std::shared_ptr<const SystemSnapshot> MonitoringEngine::GetLatestSnapshot() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return latest_;
}

void MonitoringEngine::SampleOnceNow() {
    CollectTick();
}

uint64_t MonitoringEngine::Subscribe(SnapshotCallback cb) {
    std::lock_guard<std::mutex> lock(subMutex_);
    uint64_t id = nextSubId_++;
    subscribers_.push_back({id, std::move(cb)});
    return id;
}

void MonitoringEngine::Unsubscribe(uint64_t token) {
    std::lock_guard<std::mutex> lock(subMutex_);
    std::erase_if(subscribers_, [token](const Subscriber& s) { return s.id == token; });
}

void MonitoringEngine::OnPowerSuspend() {
    suspended_.store(true);
    LOG_INFO("MonitoringEngine", "Power suspend received; pausing polling");
}

void MonitoringEngine::OnPowerResume() {
    suspended_.store(false);
    needsReinit_.store(true);
    cv_.notify_all();
    LOG_INFO("MonitoringEngine", "Power resume received; scheduling reinit");
}

void MonitoringEngine::WorkerLoop() {
    while (running_.load()) {
        int waitMs = 1000;
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            waitMs = settings_.refreshIntervalMs;
        }

        std::unique_lock<std::mutex> lk(cvMutex_);
        cv_.wait_for(lk, std::chrono::milliseconds(waitMs), [this]() { return !running_.load(); });
        if (!running_.load()) break;
        if (suspended_.load()) continue;

        CollectTick();
    }
}

void MonitoringEngine::CollectTick() {
    if (needsReinit_.exchange(false)) {
        cpuMon_->Reinit();
        gpuMon_->Reinit();
        netMon_->Reinit();
        storMon_->Reinit();
    }

    MonitoringSettings cfg;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        cfg = settings_;
    }

    auto snap = std::make_shared<SystemSnapshot>();
    snap->timestampMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    if (cfg.enableCpu) cpuMon_->Sample(snap->cpu);
    if (cfg.enableRam) memMon_->Sample(snap->memory);
    if (cfg.enableGpu) gpuMon_->Sample(snap->gpu);
    if (cfg.enableNetwork) netMon_->Sample(snap->network, cfg.selectedNetworkAdapterId);
    if (cfg.enableStorage) storMon_->Sample(snap->storage);
    if (cfg.enableBattery) batMon_->Sample(snap->battery);

    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        snap->sequence = ++sequence_;
        history_.cpuPct.Push(static_cast<float>(snap->cpu.utilizationPct));
        history_.ramPct.Push(static_cast<float>(snap->memory.utilizationPct));
        const double gpuPct = snap->gpu.Primary() ? snap->gpu.Primary()->utilizationPct : 0.0;
        history_.gpuPct.Push(static_cast<float>(gpuPct));
        history_.netDownKbps.Push(static_cast<float>(snap->network.downBytesPerSec / 1024.0));
        history_.netUpKbps.Push(static_cast<float>(snap->network.upBytesPerSec / 1024.0));
        history_.diskActivePct.Push(static_cast<float>(snap->storage.activeTimePct));
        history_.batteryPct.Push(static_cast<float>(snap->battery.present ? snap->battery.percentage : 0.0));
        snap->history = history_;
        latest_ = snap;
    }

    std::vector<Subscriber> subsCopy;
    {
        std::lock_guard<std::mutex> lock(subMutex_);
        subsCopy = subscribers_;
    }
    for (const auto& s : subsCopy) {
        if (s.cb) s.cb(snap);
    }
}

} // namespace byteon
