#include "../core/Logger.h"
#include "../core/WinUtils.h"
#include "../monitoring/MonitoringEngine.h"

#include <chrono>
#include <thread>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR lpCmdLine, int) {
    using namespace byteon;
    Logger::Instance().Init(GetAppDataDir() / L"logs" / L"byteon.log", LogLevel::Info);

    MonitoringEngine engine;
    engine.SampleOnceNow();
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    engine.SampleOnceNow();
    auto snap = engine.GetLatestSnapshot();

    if (lpCmdLine && std::wstring(lpCmdLine).find(L"--smoke") != std::wstring::npos) {
        std::wstring gpuInfo = snap->gpu.Primary()
            ? (snap->gpu.Primary()->name + L" (" + FormatBytes(snap->gpu.Primary()->dedicatedTotalBytes, 1) + L")")
            : L"None";
        std::wstring summary = L"Hardware Smoke OK | CPU: " + snap->cpu.modelName +
            L" (" + FormatPercent(snap->cpu.utilizationPct, 1) + L", " +
            FormatFrequencyMhz(snap->cpu.frequencyMhz) + L")" +
            L" | RAM: " + FormatBytes(snap->memory.usedBytes, 1) + L"/" + FormatBytes(snap->memory.totalBytes, 1) +
            L" | GPU: " + gpuInfo +
            L" | Net adapters: " + std::to_wstring(snap->network.adapters.size()) +
            L" | Volumes: " + std::to_wstring(snap->storage.volumes.size()) +
            L" | Battery: " + (snap->battery.present ? L"Present" : L"Not present (Desktop)");
        LOG_INFOW("Smoke", summary);
        return 0;
    }
    return 0;
}
