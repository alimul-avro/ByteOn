#include "../core/Logger.h"
#include "../core/WinUtils.h"
#include "../monitoring/MonitoringEngine.h"

#include <cstdio>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR lpCmdLine, int) {
    using namespace byteon;
    Logger::Instance().Init(GetAppDataDir() / L"logs" / L"byteon.log", LogLevel::Info);
    LOG_INFO("App", "ByteOn Phase 3 baseline initialized");

    MonitoringEngine engine;
    engine.SampleOnceNow();
    auto snap = engine.GetLatestSnapshot();

    if (lpCmdLine && std::wstring(lpCmdLine).find(L"--smoke") != std::wstring::npos) {
        std::wstring summary = L"ByteOn Core Smoke OK | RAM: " +
            FormatBytes(snap->memory.usedBytes) + L" / " + FormatBytes(snap->memory.totalBytes) +
            L" | Cores: " + std::to_wstring(snap->cpu.logicalCores);
        LOG_INFOW("Smoke", summary);
        return 0;
    }
    return 0;
}
