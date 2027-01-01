#pragma once

#include "../config/ConfigModel.h"
#include "../config/ProfileManager.h"
#include "../dashboard/DashboardWindow.h"
#include "../floating/FloatingMonitorWindow.h"
#include "../monitoring/MonitoringEngine.h"
#include "../taskbar/TaskbarMonitorWindow.h"
#include "../theme/ThemeEngine.h"
#include "../tray/TrayIconManager.h"
#include "../tray/TrayPopoverWindow.h"
#include "../monitoring/TelemetryRecorder.h"
#include "../core/UpdateChecker.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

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

    bool Initialize(HINSTANCE hInst, bool startMinimized, int initialPageOverride = -1, bool forceFloating = false, bool safeMode = false);
    int RunMessageLoop();
    void Shutdown();
    bool InstallerLaunched() const { return installerLaunched_; }

private:
    static LRESULT CALLBACK HostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleHostMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void OnNewSnapshot();
    void OnConfigChanged(bool saveNow = true);
    void MarkDraftChanged();
    void ApplySettings();
    void DiscardSettings();
    void RestoreDefaultSettings();
    void ToggleBenchmarkRecording();
    void SyncHotkeys();
    enum class UpdatePhase { Idle, Checking, Downloading, Ready, UpToDate, Error };
    void StartUpdateCheck(bool userInitiated);
    void HandleUpdateCheckResult();
    void PromptInstallReadyUpdate();
    void InstallReadyUpdate();
    void OnUpdateTimer();
    bool AllowInternet();
    void SetInternet(bool on);
    void SetAutoUpdate(bool on);
    void ShowUpdateSwitches();
    void ForgetUpdate();
    bool LaunchInstaller(const std::wstring& options);
    void ExportAllSettings();
    void ExportAlertHistory();
    void ImportAllSettings();
    void RunFreeRam();
    void EmptyTempNow();
    void RunBackgroundTask(std::function<void()> task);
    void PostToast(const std::wstring& title, const std::wstring& body);
    void ApplyProfile(const std::string& profileId, bool commitImmediately = true);
    void ApplyPreset(const std::string& presetId, bool commitImmediately = true);
    void ResetDefaults();
    void ExportDiagnostics();
    void HandleModuleAction(ModuleClickAction action, MetricKind metric);
    void HandleTaskbarCommand(UINT cmd);
    void HandleTrayCommand(UINT cmd);

    ThemeDefinition ResolveMainTheme() const;
    ThemeDefinition ResolveThemeFor(const AppConfig& cfg) const;
    ThemeDefinition ResolveFloatingTheme(const ThemeDefinition& mainTheme) const;

    HINSTANCE hInst_ = nullptr;
    HWND hostHwnd_ = nullptr;
    UINT raiseMsg_ = 0;

    std::filesystem::path dataDir_;
    std::filesystem::path configPath_;

    AppConfig config_;
    AppConfig draftConfig_;
    ThemeEngine themeEngine_;
    ProfileManager profileManager_;
    MonitoringEngine monitoring_;
    TelemetryRecorder recorder_;
    uint64_t subToken_ = 0;

    TaskbarMonitorWindow taskbarWnd_;
    FloatingMonitorWindow floatingWnd_;
    DashboardWindow dashboardWnd_;
    TrayIconManager trayIcon_;
    TrayPopoverWindow popoverWnd_;
    bool hotkeysRegistered_ = false;
    std::mutex alertMutex_;
    std::wstring pendingAlertTitle_;
    std::wstring pendingAlertBody_;
    std::wstring pendingToastTitle_;
    std::wstring pendingToastBody_;
    std::vector<std::wstring> alertHistory_;
    ULONGLONG alertsMutedUntil_ = 0;
    bool safeMode_ = false;
    int lastSummaryDay_ = -1;

    UpdateState updates_;
    bool askingInternet_ = false;
    bool installerLaunched_ = false;
    bool sessionEnding_ = false;
    std::mutex updateMutex_;
    UpdatePhase updatePhase_ = UpdatePhase::Idle;
    std::wstring updateVersion_;
    std::wstring updateInstallerPath_;
    std::wstring updateError_;
    std::string updateNotes_;
    uint64_t updateDownloaded_ = 0;
    uint64_t updateTotal_ = 0;
    bool updateUserInitiated_ = false;
    bool updateSkipped_ = false;
    std::atomic<bool> updateCheckRunning_{false};
    std::atomic<bool> updateCancel_{false};
    std::thread updateThread_;
    std::thread bgThread_;

    std::atomic<bool> shuttingDown_{false};
    static constexpr UINT WM_BYTEON_SNAPSHOT = WM_APP + 10;
};

} // namespace byteon
