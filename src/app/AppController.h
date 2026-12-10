#pragma once

#include "../config/ConfigModel.h"
#include "../config/ProfileManager.h"
#include "../dashboard/DashboardWindow.h"
#include "../floating/FloatingMonitorWindow.h"
#include "../monitoring/MonitoringEngine.h"
#include "../taskbar/TaskbarMonitorWindow.h"
#include "../theme/ThemeEngine.h"
#include "../tray/TrayIconManager.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <filesystem>
#include <memory>

namespace byteon {

class AppController {
public:
    AppController() = default;
    ~AppController();

    bool Initialize(HINSTANCE hInst, bool startMinimized, int initialPageOverride = -1, bool forceFloating = false);
    int RunMessageLoop();
    void Shutdown();

private:
    static LRESULT CALLBACK HostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleHostMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void OnNewSnapshot();
    void OnConfigChanged(bool saveNow = true);
    void ApplyProfile(const std::string& profileId);
    void ApplyPreset(const std::string& presetId);
    void ResetDefaults();
    void ExportDiagnostics();
    void HandleModuleAction(ModuleClickAction action, MetricKind metric);
    void HandleTaskbarCommand(UINT cmd);
    void HandleTrayCommand(UINT cmd);

    ThemeDefinition ResolveMainTheme() const;
    ThemeDefinition ResolveFloatingTheme(const ThemeDefinition& mainTheme) const;

    HINSTANCE hInst_ = nullptr;
    HWND hostHwnd_ = nullptr;
    UINT raiseMsg_ = 0;

    std::filesystem::path dataDir_;
    std::filesystem::path configPath_;

    AppConfig config_;
    ThemeEngine themeEngine_;
    ProfileManager profileManager_;
    MonitoringEngine monitoring_;
    uint64_t subToken_ = 0;

    TaskbarMonitorWindow taskbarWnd_;
    FloatingMonitorWindow floatingWnd_;
    DashboardWindow dashboardWnd_;
    TrayIconManager trayIcon_;

    bool shuttingDown_ = false;
    static constexpr UINT WM_BYTEON_SNAPSHOT = WM_APP + 10;
};

} // namespace byteon
