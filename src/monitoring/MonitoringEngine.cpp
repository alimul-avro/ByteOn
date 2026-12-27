#include "MonitoringEngine.h"
#include "CpuMonitor.h"
#include "MemoryMonitor.h"
#include "GpuMonitor.h"
#include "NetworkMonitor.h"
#include "StorageMonitor.h"
#include "BatteryMonitor.h"
#include "ProcessMonitor.h"
#include "PowerMonitor.h"
#include "../core/Logger.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <chrono>

namespace byteon {

MonitoringEngine::MonitoringEngine()
    : cpuMon_(std::make_unique<CpuMonitor>()),
      memMon_(std::make_unique<MemoryMonitor>()),
      gpuMon_(std::make_unique<GpuMonitor>()),
      netMon_(std::make_unique<NetworkMonitor>()),
      storMon_(std::make_unique<StorageMonitor>()),
      batMon_(std::make_unique<BatteryMonitor>()),
      procMon_(std::make_unique<ProcessMonitor>()),
      powMon_(std::make_unique<PowerMonitor>()) {
    latest_ = std::make_shared<SystemSnapshot>();
}

MonitoringEngine::~MonitoringEngine() {
    Stop();
}

void MonitoringEngine::Start() {
    if (running_.exchange(true)) return;
    CollectTick(true);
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
    if (batMon_) batMon_->FlushHistory();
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

void MonitoringEngine::UpdateAlertSettings(const AlertSettings& alerts) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    alertSettings_ = alerts;
}

void MonitoringEngine::SetAlertCallback(AlertCallback cb) {
    std::lock_guard<std::mutex> lock(subMutex_);
    onAlert_ = std::move(cb);
}

std::shared_ptr<const SystemSnapshot> MonitoringEngine::GetLatestSnapshot() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return latest_;
}

void MonitoringEngine::SampleOnceNow() {
    CollectTick(true);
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
    if (netMon_) netMon_->FlushHistory();
    if (batMon_) batMon_->FlushHistory();
    LOG_INFO("MonitoringEngine", "Power suspend received; pausing polling");
}

void MonitoringEngine::OnPowerResume() {
    suspended_.store(false);
    needsReinit_.store(true);
    cv_.notify_all();
    LOG_INFO("MonitoringEngine", "Power resume received; scheduling reinit");
}

void MonitoringEngine::SetProcessesViewActive(bool active) {
    const bool prev = processesViewActive_.exchange(active);
    if (active && !prev) {
        RequestImmediateSample();
    }
}

void MonitoringEngine::RequestImmediateSample() {
    immediateSampleRequested_.store(true);
    cv_.notify_all();
}

void MonitoringEngine::WorkerLoop() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    while (running_.load()) {
        int waitMs = 1000;
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            waitMs = settings_.refreshIntervalMs;
            if (settings_.lowEndMode) {
                waitMs = std::max(waitMs, 2000);
            }
        }

        std::unique_lock<std::mutex> lk(cvMutex_);
        cv_.wait_for(lk, std::chrono::milliseconds(waitMs), [this]() {
            return !running_.load() || immediateSampleRequested_.load();
        });
        if (!running_.load()) break;
        const bool forced = immediateSampleRequested_.exchange(false);
        if (suspended_.load()) continue;

        CollectTick(forced);
    }
}

void MonitoringEngine::CollectTick(bool forceProcesses) {
    if (needsReinit_.exchange(false)) {
        cpuMon_->Reinit();
        gpuMon_->Reinit();
        netMon_->Reinit();
        storMon_->Reinit();
        procMon_->Reinit();
        powMon_->Reinit();
    }

    MonitoringSettings cfg;
    AlertSettings alertCfg;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        cfg = settings_;
        alertCfg = alertSettings_;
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
    if (cfg.enablePower) {
        powMon_->Sample(snap->power, snap->gpu, snap->battery);
        snap->cpu.packagePowerWatts = snap->power.cpuPackageWatts;
    }
    if (cfg.enableProcesses) {
        if (forceProcesses || processesViewActive_.load()) {
            procMon_->Sample(snap->processes);
        } else {
            std::lock_guard<std::mutex> lock(stateMutex_);
            if (latest_) {
                snap->processes.totalProcesses = latest_->processes.totalProcesses;
                snap->processes.totalThreads = latest_->processes.totalThreads;
            }
        }
    }

    std::wstring pendingAlertTitle;
    std::wstring pendingAlertBody;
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
        history_.cpuPowerW.Push(static_cast<float>(snap->power.cpuPackageWatts.value_or(0.0)));
        history_.gpuPowerW.Push(static_cast<float>(snap->power.gpuWatts.value_or(0.0)));
        history_.totalPowerW.Push(static_cast<float>(snap->power.totalSystemWatts.value_or(0.0)));
        snap->history = history_;

        // Evaluate threshold alerts
        const int64_t nowMs = snap->timestampMs;
        int64_t dtMs = (lastEvalTickMs_ > 0 && nowMs > lastEvalTickMs_) ? (nowMs - lastEvalTickMs_) : cfg.refreshIntervalMs;
        dtMs = std::clamp<int64_t>(dtMs, 200, 10000);
        lastEvalTickMs_ = nowMs;

        if (alertCfg.enabled) {
            const int64_t sustainReqMs = static_cast<int64_t>(std::max(1, alertCfg.sustainSeconds)) * 1000;
            const double cpuPct = snap->cpu.utilizationPct;
            const double ramPct = snap->memory.utilizationPct;
            double maxTemp = snap->cpu.temperatureC.value_or(0.0);
            if (snap->gpu.Primary() && snap->gpu.Primary()->temperatureC.has_value()) {
                maxTemp = std::max(maxTemp, *snap->gpu.Primary()->temperatureC);
            }
            const bool lowBat = snap->battery.present && !snap->battery.acOnline &&
                                snap->battery.percentage <= alertCfg.batteryLowPct;

            cpuSustainMs_ = (alertCfg.alertCpu && cpuPct >= alertCfg.cpuThresholdPct) ? (cpuSustainMs_ + dtMs) : 0;
            ramSustainMs_ = (alertCfg.alertRam && ramPct >= alertCfg.ramThresholdPct) ? (ramSustainMs_ + dtMs) : 0;
            tempSustainMs_ = (alertCfg.alertTemp && maxTemp >= alertCfg.tempThresholdC && maxTemp > 0.0) ? (tempSustainMs_ + dtMs) : 0;
            batSustainMs_ = (alertCfg.alertBattery && lowBat) ? (batSustainMs_ + dtMs) : 0;

            std::vector<std::wstring> activeMsgs;
            if (cpuSustainMs_ >= sustainReqMs) {
                activeMsgs.push_back(L"CPU at " + std::to_wstring(static_cast<int>(cpuPct + 0.5)) + L"%");
            }
            if (ramSustainMs_ >= sustainReqMs) {
                activeMsgs.push_back(L"RAM at " + std::to_wstring(static_cast<int>(ramPct + 0.5)) + L"%");
            }
            if (tempSustainMs_ >= sustainReqMs) {
                activeMsgs.push_back(L"Temp at " + std::to_wstring(static_cast<int>(maxTemp + 0.5)) + L"\u00B0C");
            }
            if (batSustainMs_ >= sustainReqMs) {
                activeMsgs.push_back(L"Battery low (" + std::to_wstring(static_cast<int>(snap->battery.percentage + 0.5)) + L"%)");
            }
            if (alertCfg.alertDisk) {
                for (const auto& vol : snap->storage.volumes) {
                    if (vol.totalBytes == 0) continue;
                    const double freePct = 100.0 * static_cast<double>(vol.freeBytes) / static_cast<double>(vol.totalBytes);
                    if (freePct < static_cast<double>(alertCfg.diskLowPct)) {
                        activeMsgs.push_back(L"Disk " + vol.rootPath + L" low (" +
                            std::to_wstring(static_cast<int>(freePct + 0.5)) + L"% free)");
                        break;
                    }
                }
            }

            if (!activeMsgs.empty()) {
                snap->alertActive = true;
                for (size_t i = 0; i < activeMsgs.size(); ++i) {
                    if (i > 0) snap->alertSummary += L" \u2022 ";
                    snap->alertSummary += activeMsgs[i];
                }
                bool quietNow = false;
                if (alertCfg.quietHours) {
                    SYSTEMTIME lt{};
                    GetLocalTime(&lt);
                    const int s = alertCfg.quietStartHour;
                    const int e = alertCfg.quietEndHour;
                    quietNow = (s != e) && (s < e ? (lt.wHour >= s && lt.wHour < e)
                                                  : (lt.wHour >= s || lt.wHour < e));
                }
                if (quietNow) {
                    lastAlertTickMs_ = 0; // fire right after quiet hours end
                } else if (lastAlertTickMs_ == 0 || (nowMs - lastAlertTickMs_) >= 60000) {
                    lastAlertTickMs_ = nowMs;
                    pendingAlertTitle = L"ByteOn Resource Alert";
                    pendingAlertBody = snap->alertSummary;
                }
            }
        } else {
            cpuSustainMs_ = ramSustainMs_ = tempSustainMs_ = batSustainMs_ = 0;
        }

        latest_ = snap;
    }

    AlertCallback alertCbCopy;
    std::vector<Subscriber> subsCopy;
    {
        std::lock_guard<std::mutex> lock(subMutex_);
        subsCopy = subscribers_;
        alertCbCopy = onAlert_;
    }
    if (!pendingAlertBody.empty() && alertCbCopy) {
        alertCbCopy(pendingAlertTitle, pendingAlertBody);
    }
    for (const auto& s : subsCopy) {
        if (s.cb) s.cb(snap);
    }
}

} // namespace byteon
