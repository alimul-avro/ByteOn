#include "AppController.h"
#include "../core/Logger.h"
#include "../core/SingleInstance.h"
#include "../core/WinUtils.h"

#include <shellapi.h>
#include <chrono>
#include <thread>

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    using namespace byteon;

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    bool smokeMode = false;
    bool startMinimized = false;
    bool forceFloating = false;
    int pageOverride = -1;

    for (int i = 1; i < argc; ++i) {
        std::wstring arg = argv[i];
        if (arg == L"--smoke") smokeMode = true;
        else if (arg == L"--minimized") startMinimized = true;
        else if (arg == L"--floating") forceFloating = true;
        else if (arg == L"--page" && i + 1 < argc) {
            std::wstring p = argv[++i];
            if (p == L"overview") pageOverride = 0;
            else if (p == L"cpu") pageOverride = 1;
            else if (p == L"memory") pageOverride = 2;
            else if (p == L"gpu") pageOverride = 3;
            else if (p == L"network") pageOverride = 4;
            else if (p == L"storage") pageOverride = 5;
            else if (p == L"battery") pageOverride = 6;
            else if (p == L"processes") pageOverride = 7;
            else if (p == L"power") pageOverride = 8;
            else if (p == L"taskbar") pageOverride = 9;
            else if (p == L"floating") pageOverride = 10;
            else if (p == L"themes") pageOverride = 11;
            else if (p == L"settings") pageOverride = 12;
            else if (p == L"about") pageOverride = 13;
            else if (p == L"analyzer" || p == L"treesize") pageOverride = 14;
        }
    }
    if (argv) LocalFree(argv);

    if (smokeMode) {
        Logger::Instance().Init(GetAppDataDir() / L"logs" / L"byteon.log", LogLevel::Info);
        MonitoringEngine engine;
        engine.SampleOnceNow();
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        engine.SampleOnceNow();
        auto snap = engine.GetLatestSnapshot();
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

    SingleInstance single;
    if (!single.TryAcquire()) {
        single.NotifyExistingInstance();
        return 0;
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    AppController app;
    if (!app.Initialize(hInstance, startMinimized, pageOverride, forceFloating)) {
        CoUninitialize();
        return 1;
    }

    int rc = app.RunMessageLoop();
    app.Shutdown();
    CoUninitialize();
    return rc;
}
