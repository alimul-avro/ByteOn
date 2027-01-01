#include "AppController.h"
#include "../core/Logger.h"
#include "../core/SingleInstance.h"
#include "../core/WinUtils.h"
#include "../core/Json.h"
#include "../../resources/resource.h"

#include <shellapi.h>
#include <string>
#include <chrono>
#include <thread>

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    using namespace byteon;

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    bool smokeMode = false;
    bool statusMode = false;
    bool jsonMode = false;
    bool startMinimized = false;
    bool forceFloating = false;
    bool safeMode = false;
    int pageOverride = -1;

    for (int i = 1; i < argc; ++i) {
        std::wstring arg = argv[i];
        if (arg == L"--smoke") smokeMode = true;
        else if (arg == L"--status") statusMode = true;
        else if (arg == L"--json") jsonMode = true;
        else if (arg == L"--minimized") startMinimized = true;
        else if (arg == L"--floating") forceFloating = true;
        else if (arg == L"--safe-mode") safeMode = true;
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

    if (statusMode || jsonMode) {
        Logger::Instance().Init(GetAppDataDir() / L"logs" / L"byteon.log", LogLevel::Info);
        MonitoringEngine engine;
        engine.SampleOnceNow();
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        engine.SampleOnceNow();
        auto snap = engine.GetLatestSnapshot();
        std::string out;
        if (jsonMode) {
            JsonValue j = JsonValue::MakeObject();
            j.Set("product", JsonValue("ByteOn System Monitor"));
            j.Set("version", JsonValue(BYTEON_VERSION_UTF8));
            j.Set("cpuModel", JsonValue(WideToUtf8(snap->cpu.modelName)));
            j.Set("cpuPercent", JsonValue(snap->cpu.utilizationPct));
            j.Set("cpuFrequencyMhz", JsonValue(snap->cpu.frequencyMhz));
            j.Set("ramUsedBytes", JsonValue(snap->memory.usedBytes));
            j.Set("ramTotalBytes", JsonValue(snap->memory.totalBytes));
            j.Set("ramPercent", JsonValue(snap->memory.utilizationPct));
            const auto* gpu = snap->gpu.Primary();
            j.Set("gpuName", JsonValue(gpu ? WideToUtf8(gpu->name) : std::string("")));
            j.Set("gpuPercent", JsonValue(gpu ? gpu->utilizationPct : 0.0));
            j.Set("netDownBytesPerSec", JsonValue(snap->network.downBytesPerSec));
            j.Set("netUpBytesPerSec", JsonValue(snap->network.upBytesPerSec));
            j.Set("batteryPresent", JsonValue(snap->battery.present));
            j.Set("batteryPercent", JsonValue(snap->battery.percentage));
            j.Set("batteryAcOnline", JsonValue(snap->battery.acOnline));
            j.Set("processCount", JsonValue(static_cast<uint64_t>(snap->processes.totalProcesses)));
            JsonValue vols = JsonValue::MakeArray();
            for (const auto& v : snap->storage.volumes) {
                JsonValue o = JsonValue::MakeObject();
                o.Set("path", JsonValue(WideToUtf8(v.rootPath)));
                o.Set("label", JsonValue(WideToUtf8(v.label)));
                o.Set("usedBytes", JsonValue(v.usedBytes));
                o.Set("totalBytes", JsonValue(v.totalBytes));
                vols.Push(std::move(o));
            }
            j.Set("volumes", std::move(vols));
            out = j.Dump(2);
        } else {
            std::wstring l = L"ByteOn v" BYTEON_VERSION_WSTR
                L" | CPU " + FormatPercent(snap->cpu.utilizationPct, 1) +
                L" | RAM " + FormatPercent(snap->memory.utilizationPct, 1) +
                L" (" + FormatBytes(snap->memory.usedBytes, 1) + L"/" + FormatBytes(snap->memory.totalBytes, 1) + L")" +
                L" | Net down " + FormatSpeed(snap->network.downBytesPerSec, true) +
                L" | Processes " + std::to_wstring(snap->processes.totalProcesses) +
                L" | Battery " + (snap->battery.present ? FormatPercent(snap->battery.percentage, 0) : std::wstring(L"N/A"));
            out = WideToUtf8(l);
        }
        out += "\r\n";
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        if (!hOut || hOut == INVALID_HANDLE_VALUE) {
            AttachConsole(ATTACH_PARENT_PROCESS);
            hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        }
        if (hOut && hOut != INVALID_HANDLE_VALUE) {
            DWORD mode = 0;
            if (GetConsoleMode(hOut, &mode)) {
                std::wstring wide = Utf8ToWide(out);
                DWORD written = 0;
                WriteConsoleW(hOut, wide.c_str(), static_cast<DWORD>(wide.size()), &written, nullptr);
            } else {
                DWORD written = 0;
                WriteFile(hOut, out.data(), static_cast<DWORD>(out.size()), &written, nullptr);
            }
        }
        return 0;
    }

    SingleInstance single;
    if (!single.TryAcquire()) {
        single.NotifyExistingInstance();
        return 0;
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    AppController app;
    if (!app.Initialize(hInstance, startMinimized, pageOverride, forceFloating, safeMode)) {
        CoUninitialize();
        return app.InstallerLaunched() ? 0 : 1;
    }

    int rc = app.RunMessageLoop();
    app.Shutdown();
    CoUninitialize();
    return rc;
}
