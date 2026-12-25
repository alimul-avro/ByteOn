#include "AppController.h"
#include "../config/PresetGallery.h"
#include "../core/Logger.h"
#include "../core/SingleInstance.h"
#include "../core/StartupManager.h"
#include "../core/WinUtils.h"
#include "../../resources/resource.h"

#include <commdlg.h>
#include <shellapi.h>
#include <algorithm>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace byteon {

namespace {
constexpr const wchar_t* kHostWndClass = L"ByteOnAppCoordinatorClass";
constexpr UINT WM_BYTEON_ALERT = WM_APP + 2;
constexpr UINT WM_BYTEON_UPDATE_RESULT = WM_APP + 3;

enum HotkeyId : int {
    HkShowDashboard = 101,
    HkToggleTaskbar = 102,
    HkToggleFloating = 103,
    HkToggleClickThrough = 104
};

DashboardPage PageFromMetric(MetricKind k) {
    switch (k) {
    case MetricKind::Cpu: return DashboardPage::Cpu;
    case MetricKind::Ram: return DashboardPage::Memory;
    case MetricKind::Gpu: return DashboardPage::Gpu;
    case MetricKind::Network: return DashboardPage::Network;
    case MetricKind::Storage: return DashboardPage::Storage;
    case MetricKind::Battery: return DashboardPage::Battery;
    case MetricKind::Power: return DashboardPage::Power;
    default: return DashboardPage::Overview;
    }
}
} // namespace

AppController::~AppController() {
    Shutdown();
}

bool AppController::Initialize(HINSTANCE hInst, bool startMinimized, int initialPageOverride, bool forceFloating) {
    hInst_ = hInst;
    dataDir_ = GetAppDataDir();
    configPath_ = dataDir_ / L"config.json";

    Logger::Instance().Init(dataDir_ / L"logs" / L"byteon.log", LogLevel::Info);
    LOG_INFO("App", "Starting ByteOn System Monitor v" BYTEON_VERSION_UTF8);

    themeEngine_.SetCustomThemesDir(dataDir_ / L"themes");
    themeEngine_.LoadCustomThemes();

    profileManager_.SetProfilesDir(dataDir_ / L"profiles");
    profileManager_.LoadProfiles();

    std::error_code ec;
    const bool hasExistingConfig = std::filesystem::exists(configPath_, ec);
    config_ = AppConfig::LoadFromFile(configPath_);
    const bool regEnabled = StartupManager::IsEnabled();
    config_.general.startWithWindows = regEnabled;
    if (regEnabled && !hasExistingConfig) {
        config_.general.startMinimized = StartupManager::IsMinimizedFlagSet();
    }
    if (forceFloating) config_.floating.enabled = true;
    Logger::Instance().SetLevel(static_cast<LogLevel>(std::clamp(config_.advanced.logLevel, 0, 3)));

    // Coordinator message window
    raiseMsg_ = SingleInstance::GetRaiseMessageId();
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = AppController::HostWndProc;
    wc.hInstance = hInst_;
    wc.lpszClassName = kHostWndClass;
    RegisterClassExW(&wc);

    hostHwnd_ = CreateWindowExW(0, kHostWndClass, L"ByteOn Coordinator", WS_OVERLAPPED,
        0, 0, 0, 0, nullptr, nullptr, hInst_, this);
    if (!hostHwnd_) return false;

    // Start hardware monitoring engine and grab first real snapshot
    monitoring_.UpdateSettings(config_.monitoring);
    monitoring_.UpdateAlertSettings(AlertSettings{
        config_.alerts.enabled,
        config_.alerts.cpuThresholdPct,
        config_.alerts.ramThresholdPct,
        config_.alerts.tempThresholdC,
        config_.alerts.batteryLowPct,
        config_.alerts.sustainSeconds
    });
    monitoring_.SetAlertCallback([this](const std::wstring& title, const std::wstring& body) {
        {
            std::lock_guard<std::mutex> lk(alertMutex_);
            pendingAlertTitle_ = title;
            pendingAlertBody_ = body;
        }
        if (hostHwnd_ && IsWindow(hostHwnd_)) {
            PostMessageW(hostHwnd_, WM_BYTEON_ALERT, 0, 0);
        }
    });
    monitoring_.Start();

    // Wire UI components
    taskbarWnd_.Create(hInst_);
    floatingWnd_.Create(hInst_);
    dashboardWnd_.Create(hInst_);
    trayIcon_.Create(hInst_);
    popoverWnd_.Create(hInst_);

    draftConfig_ = config_;

    auto populateMenu = [this](std::vector<std::pair<std::string, std::string>>& profiles,
                               std::vector<std::pair<std::string, std::string>>& themes) {
        profiles.clear();
        for (const auto& p : profileManager_.GetAllProfiles()) {
            profiles.emplace_back(p.id, p.name);
        }
        themes.clear();
        for (const auto& t : themeEngine_.GetAllThemes()) {
            themes.emplace_back(t.id, t.name);
        }
    };

    taskbarWnd_.SetCallbacks(
        [this](ModuleClickAction act, MetricKind k) { HandleModuleAction(act, k); },
        [this](UINT cmd) { HandleTaskbarCommand(cmd); },
        populateMenu);

    floatingWnd_.SetCallbacks(
        [this]() { OnConfigChanged(true); },
        [this](int page) {
            dashboardWnd_.Show(static_cast<DashboardPage>(std::clamp(page, 0, static_cast<int>(DashboardPage::Count) - 1)));
        });

    trayIcon_.SetCallbacks(
        [this](UINT cmd) { HandleTrayCommand(cmd); },
        populateMenu);

    popoverWnd_.SetCallbacks(
        [this]() { dashboardWnd_.Show(DashboardPage::Overview); },
        [this]() {
            config_.taskbar.enabled = !config_.taskbar.enabled;
            draftConfig_.taskbar.enabled = config_.taskbar.enabled;
            OnConfigChanged(true);
            popoverWnd_.UpdateState(monitoring_.GetLatestSnapshot(), config_, ResolveMainTheme());
        },
        [this]() {
            config_.floating.enabled = !config_.floating.enabled;
            draftConfig_.floating.enabled = config_.floating.enabled;
            OnConfigChanged(true);
            popoverWnd_.UpdateState(monitoring_.GetLatestSnapshot(), config_, ResolveMainTheme());
        },
        [this]() {
            config_.monitoring.lowEndMode = !config_.monitoring.lowEndMode;
            draftConfig_.monitoring.lowEndMode = config_.monitoring.lowEndMode;
            OnConfigChanged(true);
            popoverWnd_.UpdateState(monitoring_.GetLatestSnapshot(), config_, ResolveMainTheme());
        });

    dashboardWnd_.SetOnRequestExit([this]() { PostQuitMessage(0); });
    dashboardWnd_.SetOnPageStateChanged([this](bool visible, DashboardPage page) {
        monitoring_.SetProcessesViewActive(visible && page == DashboardPage::Processes);
    });

    auto& ds = dashboardWnd_.State();
    ds.config = &draftConfig_;
    ds.themeEngine = &themeEngine_;
    ds.profileManager = &profileManager_;
    ds.onConfigChanged = [this]() { MarkDraftChanged(); };
    ds.onApplyProfile = [this](const std::string& id) { ApplyProfile(id, false); };
    ds.onApplyPreset = [this](const std::string& id) { ApplyPreset(id, false); };
    ds.onResetDefaults = [this]() { ResetDefaults(); };
    ds.onApplySettings = [this]() { ApplySettings(); };
    ds.onDiscardSettings = [this]() { DiscardSettings(); };
    ds.onRestoreDefaultSettings = [this]() { RestoreDefaultSettings(); };
    ds.onToggleBenchmarkRecord = [this]() { ToggleBenchmarkRecording(); };
    ds.onExportDiagnostics = [this]() { ExportDiagnostics(); };
    ds.onRequestProcessRefresh = [this]() { monitoring_.RequestImmediateSample(); };
    ds.onCheckUpdates = [this]() { StartUpdateCheck(true); };

    subToken_ = monitoring_.Subscribe([this](const std::shared_ptr<const SystemSnapshot>&) {
        if (hostHwnd_ && IsWindow(hostHwnd_)) {
            PostMessageW(hostHwnd_, WM_BYTEON_SNAPSHOT, 0, 0);
        }
    });

    OnConfigChanged(false);

    // Taskbar monitor is the primary experience; always show Dashboard on first launch unless minimized
    const bool hideDash = startMinimized || config_.general.startMinimized;
    if (!hideDash || initialPageOverride >= 0) {
        DashboardPage pg = (initialPageOverride >= 0 && initialPageOverride < static_cast<int>(DashboardPage::Count))
            ? static_cast<DashboardPage>(initialPageOverride)
            : DashboardPage::Processes;
        dashboardWnd_.Show(pg);
    }

    if (!config_.general.firstLaunchCompleted) {
        config_.general.firstLaunchCompleted = true;
        config_.SaveToFile(configPath_);
    }

    if (config_.general.checkUpdates) {
        StartUpdateCheck(false);
    }

    return true;
}

int AppController::RunMessageLoop() {
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

void AppController::Shutdown() {
    if (shuttingDown_) return;
    shuttingDown_ = true;

    if (updateThread_.joinable()) {
        updateThread_.join();
    }

    if (subToken_ != 0) {
        monitoring_.Unsubscribe(subToken_);
        subToken_ = 0;
    }
    monitoring_.Stop();
    config_.SaveToFile(configPath_);

    if (hostHwnd_) {
        UnregisterHotKey(hostHwnd_, HkShowDashboard);
        UnregisterHotKey(hostHwnd_, HkToggleTaskbar);
        UnregisterHotKey(hostHwnd_, HkToggleFloating);
        UnregisterHotKey(hostHwnd_, HkToggleClickThrough);
        hotkeysRegistered_ = false;
    }
    popoverWnd_.Destroy();
    trayIcon_.Destroy();
    taskbarWnd_.Destroy();
    floatingWnd_.Destroy();
    dashboardWnd_.Destroy();

    if (hostHwnd_) {
        DestroyWindow(hostHwnd_);
        hostHwnd_ = nullptr;
    }
    LOG_INFO("App", "ByteOn shutdown complete");
}

ThemeDefinition AppController::ResolveMainTheme() const {
    return ResolveThemeFor(config_);
}

ThemeDefinition AppController::ResolveThemeFor(const AppConfig& cfg) const {
    return themeEngine_.ResolveActiveTheme(
        cfg.theme.appearanceMode,
        cfg.theme.activeThemeId,
        cfg.theme.lightThemeId,
        cfg.theme.darkThemeId,
        cfg.theme.scheduleLightHour,
        cfg.theme.scheduleDarkHour);
}

ThemeDefinition AppController::ResolveFloatingTheme(const ThemeDefinition& mainTheme) const {
    if (config_.floating.syncWithTaskbar) return mainTheme;
    if (auto found = themeEngine_.FindById(config_.floating.themeId)) return *found;
    return mainTheme;
}

void AppController::OnNewSnapshot() {
    auto snap = monitoring_.GetLatestSnapshot();
    if (snap && recorder_.IsRecording()) {
        recorder_.Record(*snap);
    }

    const ThemeDefinition mainTheme = ResolveMainTheme();
    const ThemeDefinition floatTheme = ResolveFloatingTheme(mainTheme);
    const ThemeDefinition dashTheme = ResolveThemeFor(draftConfig_);

    auto& ds = dashboardWnd_.State();
    ds.snapshot = snap;
    ds.activeTheme = dashTheme;
    ds.isRecordingBenchmark = recorder_.IsRecording();
    ds.recordedBenchmarkSamples = recorder_.SampleCount();
    dashboardWnd_.RefreshState();

    taskbarWnd_.UpdateState(snap, config_, mainTheme);
    floatingWnd_.UpdateState(snap, &config_, floatTheme);
    trayIcon_.Update(snap, config_, mainTheme);
    popoverWnd_.UpdateState(snap, config_, mainTheme);
}

void AppController::OnConfigChanged(bool saveNow) {
    monitoring_.UpdateSettings(config_.monitoring);
    monitoring_.UpdateAlertSettings(AlertSettings{
        config_.alerts.enabled,
        config_.alerts.cpuThresholdPct,
        config_.alerts.ramThresholdPct,
        config_.alerts.tempThresholdC,
        config_.alerts.batteryLowPct,
        config_.alerts.sustainSeconds
    });
    Logger::Instance().SetLevel(static_cast<LogLevel>(std::clamp(config_.advanced.logLevel, 0, 3)));
    SyncHotkeys();
    if (saveNow) {
        StartupManager::SetEnabled(config_.general.startWithWindows, config_.general.startMinimized);
        config_.SaveToFile(configPath_);
    }
    OnNewSnapshot();
}

void AppController::MarkDraftChanged() {
    auto& ds = dashboardWnd_.State();
    ds.hasPendingSettings = (draftConfig_.ToJson().Dump(0) != config_.ToJson().Dump(0)) || ds.hasDraftTheme;
    ds.activeTheme = ResolveThemeFor(draftConfig_);
    dashboardWnd_.RefreshState();
}

void AppController::ApplySettings() {
    config_ = draftConfig_;
    dashboardWnd_.State().hasPendingSettings = false;
    dashboardWnd_.State().hasDraftTheme = false;
    dashboardWnd_.State().statusBanner = L"Settings applied and saved.";
    OnConfigChanged(true);
}

void AppController::DiscardSettings() {
    draftConfig_ = config_;
    dashboardWnd_.State().hasPendingSettings = false;
    dashboardWnd_.State().hasDraftTheme = false;
    dashboardWnd_.State().statusBanner = L"Pending changes discarded.";
    OnNewSnapshot();
}

void AppController::RestoreDefaultSettings() {
    bool keepStart = config_.general.startWithWindows;
    draftConfig_ = AppConfig::MakeDefault();
    draftConfig_.general.startWithWindows = keepStart;
    draftConfig_.general.firstLaunchCompleted = true;
    dashboardWnd_.State().hasDraftTheme = false;
    dashboardWnd_.State().hasPendingSettings = (draftConfig_.ToJson().Dump(0) != config_.ToJson().Dump(0));
    dashboardWnd_.State().statusBanner = dashboardWnd_.State().hasPendingSettings
        ? L"Default configuration staged — click Apply to commit or Discard to revert."
        : L"Configuration already matches factory defaults.";
    dashboardWnd_.State().activeTheme = ResolveThemeFor(draftConfig_);
    dashboardWnd_.RefreshState();
}

void AppController::SyncHotkeys() {
    if (!hostHwnd_ || !IsWindow(hostHwnd_)) return;
    if (config_.general.globalHotkeys && !hotkeysRegistered_) {
        RegisterHotKey(hostHwnd_, HkShowDashboard, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'B');
        RegisterHotKey(hostHwnd_, HkToggleTaskbar, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'M');
        RegisterHotKey(hostHwnd_, HkToggleFloating, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'F');
        RegisterHotKey(hostHwnd_, HkToggleClickThrough, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'O');
        hotkeysRegistered_ = true;
    } else if (!config_.general.globalHotkeys && hotkeysRegistered_) {
        UnregisterHotKey(hostHwnd_, HkShowDashboard);
        UnregisterHotKey(hostHwnd_, HkToggleTaskbar);
        UnregisterHotKey(hostHwnd_, HkToggleFloating);
        UnregisterHotKey(hostHwnd_, HkToggleClickThrough);
        hotkeysRegistered_ = false;
    }
}

void AppController::ToggleBenchmarkRecording() {
    auto& ds = dashboardWnd_.State();
    if (!recorder_.IsRecording()) {
        recorder_.Start();
        ds.isRecordingBenchmark = true;
        ds.recordedBenchmarkSamples = 0;
        ds.statusBanner = L"Telemetry benchmark recording started...";
        dashboardWnd_.RefreshState();
        return;
    }

    recorder_.Stop();
    ds.isRecordingBenchmark = false;
    ds.recordedBenchmarkSamples = recorder_.SampleCount();

    std::time_t now = std::time(nullptr);
    std::tm tmLocal{};
    localtime_s(&tmLocal, &now);
    wchar_t defName[96]{};
    std::swprintf(defName, std::size(defName), L"byteon_benchmark_%04d%02d%02d_%02d%02d%02d.csv",
        tmLocal.tm_year + 1900, tmLocal.tm_mon + 1, tmLocal.tm_mday,
        tmLocal.tm_hour, tmLocal.tm_min, tmLocal.tm_sec);

    wchar_t fileBuf[MAX_PATH]{};
    wcscpy_s(fileBuf, defName);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = dashboardWnd_.GetHwnd();
    ofn.lpstrFilter = L"CSV Files (*.csv)\0*.csv\0JSON Files (*.json)\0*.json\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"csv";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (GetSaveFileNameW(&ofn)) {
        std::wstring path = fileBuf;
        std::wstring err;
        bool ok = (ofn.nFilterIndex == 2) ? recorder_.ExportJson(path, err) : recorder_.ExportCsv(path, err);
        ds.statusBanner = ok
            ? (L"Saved " + std::to_wstring(recorder_.SampleCount()) + L" benchmark samples.")
            : err;
    } else {
        ds.statusBanner = L"Recording stopped (" + std::to_wstring(recorder_.SampleCount()) + L" samples not exported).";
    }
    dashboardWnd_.RefreshState();
}

void AppController::ApplyProfile(const std::string& profileId, bool commitImmediately) {
    AppConfig& target = commitImmediately ? config_ : draftConfig_;
    if (profileManager_.ApplyProfile(profileId, target)) {
        dashboardWnd_.State().hasDraftTheme = false;
        dashboardWnd_.State().statusBanner = L"Applied profile: " + Utf8ToWide(profileId);
        if (commitImmediately) {
            draftConfig_ = config_;
            dashboardWnd_.State().hasPendingSettings = false;
            OnConfigChanged(true);
        } else {
            MarkDraftChanged();
        }
    }
}

void AppController::ApplyPreset(const std::string& presetId, bool commitImmediately) {
    AppConfig& target = commitImmediately ? config_ : draftConfig_;
    if (PresetGallery::ApplyPreset(presetId, target)) {
        dashboardWnd_.State().hasDraftTheme = false;
        dashboardWnd_.State().statusBanner = L"Applied preset: " + Utf8ToWide(presetId);
        if (commitImmediately) {
            draftConfig_ = config_;
            dashboardWnd_.State().hasPendingSettings = false;
            OnConfigChanged(true);
        } else {
            MarkDraftChanged();
        }
    }
}

void AppController::ResetDefaults() {
    bool keepStart = config_.general.startWithWindows;
    config_ = AppConfig::MakeDefault();
    config_.general.startWithWindows = keepStart;
    config_.general.firstLaunchCompleted = true;
    draftConfig_ = config_;
    dashboardWnd_.State().hasPendingSettings = false;
    dashboardWnd_.State().hasDraftTheme = false;
    dashboardWnd_.State().statusBanner = L"All settings restored to defaults.";
    OnConfigChanged(true);
}

void AppController::ExportDiagnostics() {
    wchar_t fileBuf[MAX_PATH] = L"byteon_diagnostics.json";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = dashboardWnd_.GetHwnd();
    ofn.lpstrFilter = L"JSON Files (*.json)\0*.json\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"json";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return;

    auto snap = monitoring_.GetLatestSnapshot();
    auto os = GetWindowsVersion();
    JsonValue diag = JsonValue::MakeObject();
    diag.Set("product", "ByteOn System Monitor");
    diag.Set("version", BYTEON_VERSION_STR);
    diag.Set("osBuild", static_cast<int>(os.build));
    diag.Set("isWindows11", os.isWindows11);
    diag.Set("taskbarMode", taskbarWnd_.IsEmbeddedMode() ? "EmbeddedChild" : "DockedOverlay");
    diag.Set("config", config_.ToJson());

    if (snap) {
        JsonValue hw = JsonValue::MakeObject();
        hw.Set("cpuModel", WideToUtf8(snap->cpu.modelName));
        hw.Set("cpuLogicalCores", static_cast<int>(snap->cpu.logicalCores));
        hw.Set("cpuPct", snap->cpu.utilizationPct);
        hw.Set("ramTotalBytes", snap->memory.totalBytes);
        hw.Set("ramUsedBytes", snap->memory.usedBytes);
        hw.Set("gpuCount", static_cast<int>(snap->gpu.adapters.size()));
        hw.Set("networkAdapters", static_cast<int>(snap->network.adapters.size()));
        hw.Set("storageVolumes", static_cast<int>(snap->storage.volumes.size()));
        hw.Set("batteryPresent", snap->battery.present);
        diag.Set("hardwareSnapshot", std::move(hw));
    }

    if (auto logTxt = ReadTextFileUtf8(Logger::Instance().GetLogPath())) {
        diag.Set("recentLogTail", logTxt->size() > 8192 ? logTxt->substr(logTxt->size() - 8192) : *logTxt);
    }

    if (WriteTextFileUtf8Atomic(fileBuf, diag.Dump(2))) {
        dashboardWnd_.State().statusBanner = L"Diagnostic report exported.";
        dashboardWnd_.Invalidate();
    }
}

void AppController::HandleModuleAction(ModuleClickAction action, MetricKind metric) {
    switch (action) {
    case ModuleClickAction::OpenDetails:
        dashboardWnd_.Show(PageFromMetric(metric));
        break;
    case ModuleClickAction::ToggleFloating:
        config_.floating.enabled = !config_.floating.enabled;
        draftConfig_.floating.enabled = config_.floating.enabled;
        OnConfigChanged(true);
        break;
    case ModuleClickAction::OpenSettings:
        dashboardWnd_.Show(DashboardPage::Settings);
        break;
    case ModuleClickAction::OpenTaskManager:
        ShellExecuteW(nullptr, L"open", L"taskmgr.exe", nullptr, nullptr, SW_SHOWNORMAL);
        break;
    case ModuleClickAction::SwitchNextProfile: {
        auto all = profileManager_.GetAllProfiles();
        if (!all.empty()) {
            size_t nextIdx = 0;
            for (size_t i = 0; i < all.size(); ++i) {
                if (all[i].id == config_.activeProfileId) {
                    nextIdx = (i + 1) % all.size();
                    break;
                }
            }
            ApplyProfile(all[nextIdx].id);
        }
        break;
    }
    case ModuleClickAction::None:
    default:
        break;
    }
}

void AppController::HandleTaskbarCommand(UINT cmd) {
    if (cmd == TaskbarMonitorWindow::CmdOpenDashboard) {
        dashboardWnd_.Show(DashboardPage::Overview);
    } else if (cmd == TaskbarMonitorWindow::CmdTaskbarSettings) {
        dashboardWnd_.Show(DashboardPage::Taskbar);
    } else if (cmd == TaskbarMonitorWindow::CmdOpenThemes) {
        dashboardWnd_.Show(DashboardPage::Themes);
    } else if (cmd == TaskbarMonitorWindow::CmdToggleFloating) {
        config_.floating.enabled = !config_.floating.enabled;
        draftConfig_.floating.enabled = config_.floating.enabled;
        OnConfigChanged(true);
    } else if (cmd == TaskbarMonitorWindow::CmdToggleTaskbar) {
        config_.taskbar.enabled = !config_.taskbar.enabled;
        draftConfig_.taskbar.enabled = config_.taskbar.enabled;
        OnConfigChanged(true);
    } else if (cmd == TaskbarMonitorWindow::CmdToggleStartWithWindows) {
        config_.general.startWithWindows = !config_.general.startWithWindows;
        draftConfig_.general.startWithWindows = config_.general.startWithWindows;
        dashboardWnd_.State().statusBanner = config_.general.startWithWindows
            ? L"Start with Windows enabled." : L"Start with Windows disabled.";
        OnConfigChanged(true);
    } else if (cmd == TaskbarMonitorWindow::CmdToggleStartMinimized) {
        config_.general.startMinimized = !config_.general.startMinimized;
        draftConfig_.general.startMinimized = config_.general.startMinimized;
        dashboardWnd_.State().statusBanner = config_.general.startMinimized
            ? L"Start Minimized enabled." : L"Start Minimized disabled.";
        OnConfigChanged(true);
    } else if (cmd == TaskbarMonitorWindow::CmdOpenTaskManager) {
        ShellExecuteW(nullptr, L"open", L"taskmgr.exe", nullptr, nullptr, SW_SHOWNORMAL);
    } else if (cmd == TaskbarMonitorWindow::CmdExitApp) {
        PostQuitMessage(0);
    } else if (cmd >= TaskbarMonitorWindow::CmdProfileBase && cmd < TaskbarMonitorWindow::CmdThemeBase) {
        auto profiles = profileManager_.GetAllProfiles();
        size_t idx = cmd - TaskbarMonitorWindow::CmdProfileBase;
        if (idx < profiles.size()) ApplyProfile(profiles[idx].id, true);
    } else if (cmd >= TaskbarMonitorWindow::CmdThemeBase) {
        auto themes = themeEngine_.GetAllThemes();
        size_t idx = cmd - TaskbarMonitorWindow::CmdThemeBase;
        if (idx < themes.size()) {
            config_.theme.appearanceMode = ThemeAppearanceMode::Manual;
            config_.theme.activeThemeId = themes[idx].id;
            draftConfig_.theme = config_.theme;
            dashboardWnd_.State().hasDraftTheme = false;
            OnConfigChanged(true);
        }
    }
}

void AppController::HandleTrayCommand(UINT cmd) {
    if (cmd == TrayIconManager::CmdTogglePopover) {
        popoverWnd_.Toggle(monitoring_.GetLatestSnapshot(), config_, ResolveMainTheme());
    } else if (cmd == TrayIconManager::CmdShowDashboard) {
        popoverWnd_.Hide();
        dashboardWnd_.Show(DashboardPage::Overview);
    } else if (cmd == TrayIconManager::CmdToggleTaskbar) {
        config_.taskbar.enabled = !config_.taskbar.enabled;
        draftConfig_.taskbar.enabled = config_.taskbar.enabled;
        OnConfigChanged(true);
    } else if (cmd == TrayIconManager::CmdToggleFloating) {
        config_.floating.enabled = !config_.floating.enabled;
        draftConfig_.floating.enabled = config_.floating.enabled;
        OnConfigChanged(true);
    } else if (cmd == TrayIconManager::CmdToggleStartWithWindows) {
        config_.general.startWithWindows = !config_.general.startWithWindows;
        draftConfig_.general.startWithWindows = config_.general.startWithWindows;
        dashboardWnd_.State().statusBanner = config_.general.startWithWindows
            ? L"Start with Windows enabled." : L"Start with Windows disabled.";
        OnConfigChanged(true);
    } else if (cmd == TrayIconManager::CmdToggleStartMinimized) {
        config_.general.startMinimized = !config_.general.startMinimized;
        draftConfig_.general.startMinimized = config_.general.startMinimized;
        dashboardWnd_.State().statusBanner = config_.general.startMinimized
            ? L"Start Minimized enabled." : L"Start Minimized disabled.";
        OnConfigChanged(true);
    } else if (cmd == TrayIconManager::CmdOpenSettings) {
        dashboardWnd_.Show(DashboardPage::Settings);
    } else if (cmd == TrayIconManager::CmdBatteryDetails) {
        dashboardWnd_.Show(DashboardPage::Battery);
    } else if (cmd == TrayIconManager::CmdExit) {
        PostQuitMessage(0);
    } else if (cmd >= TrayIconManager::CmdProfileBase && cmd < TrayIconManager::CmdThemeBase) {
        auto profiles = profileManager_.GetAllProfiles();
        size_t idx = cmd - TrayIconManager::CmdProfileBase;
        if (idx < profiles.size()) ApplyProfile(profiles[idx].id, true);
    } else if (cmd >= TrayIconManager::CmdThemeBase) {
        auto themes = themeEngine_.GetAllThemes();
        size_t idx = cmd - TrayIconManager::CmdThemeBase;
        if (idx < themes.size()) {
            config_.theme.appearanceMode = ThemeAppearanceMode::Manual;
            config_.theme.activeThemeId = themes[idx].id;
            draftConfig_.theme = config_.theme;
            dashboardWnd_.State().hasDraftTheme = false;
            OnConfigChanged(true);
        }
    }
}

LRESULT CALLBACK AppController::HostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* self = static_cast<AppController*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hostHwnd_ = hwnd;
    }
    auto* self = reinterpret_cast<AppController*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) return self->HandleHostMessage(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT AppController::HandleHostMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (raiseMsg_ != 0 && msg == raiseMsg_) {
        dashboardWnd_.Show(DashboardPage::Overview);
        return 0;
    }
    switch (msg) {
    case WM_BYTEON_SNAPSHOT:
        OnNewSnapshot();
        return 0;

    case WM_BYTEON_ALERT: {
        std::wstring title, body;
        {
            std::lock_guard<std::mutex> lk(alertMutex_);
            title.swap(pendingAlertTitle_);
            body.swap(pendingAlertBody_);
        }
        if (config_.alerts.trayNotifications && !body.empty()) {
            trayIcon_.ShowBalloonAlert(title, body);
        }
        return 0;
    }

    case WM_BYTEON_UPDATE_RESULT:
        HandleUpdateCheckResult();
        return 0;

    case WM_HOTKEY: {
        if (wParam == HkShowDashboard) {
            HWND dw = dashboardWnd_.GetHwnd();
            if (dw && IsWindowVisible(dw)) {
                ShowWindow(dw, SW_HIDE);
                monitoring_.SetProcessesViewActive(false);
            } else {
                dashboardWnd_.Show(DashboardPage::Processes);
            }
        } else if (wParam == HkToggleTaskbar) {
            config_.taskbar.enabled = !config_.taskbar.enabled;
            draftConfig_.taskbar.enabled = config_.taskbar.enabled;
            OnConfigChanged(true);
        } else if (wParam == HkToggleFloating) {
            config_.floating.enabled = !config_.floating.enabled;
            draftConfig_.floating.enabled = config_.floating.enabled;
            OnConfigChanged(true);
        } else if (wParam == HkToggleClickThrough) {
            config_.floating.clickThrough = !config_.floating.clickThrough;
            draftConfig_.floating.clickThrough = config_.floating.clickThrough;
            OnConfigChanged(true);
        }
        return 0;
    }

    case WM_SETTINGCHANGE:
        trayIcon_.RefreshIconForSystemTheme();
        OnNewSnapshot();
        return 0;

    case WM_DISPLAYCHANGE:
        taskbarWnd_.RefreshPositionAndRender(true);
        floatingWnd_.Render();
        return 0;

    case WM_POWERBROADCAST:
        if (wParam == PBT_APMSUSPEND) {
            monitoring_.OnPowerSuspend();
        } else if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) {
            monitoring_.OnPowerResume();
        }
        return TRUE;

    case WM_QUERYENDSESSION:
        config_.SaveToFile(configPath_);
        return TRUE;

    case WM_ENDSESSION:
        if (wParam) Shutdown();
        return 0;
    }
    return DefWindowProcW(hostHwnd_, msg, wParam, lParam);
}

void AppController::StartUpdateCheck(bool userInitiated) {
    if (updateCheckRunning_.exchange(true)) return;
    if (updateThread_.joinable()) updateThread_.join();
    if (userInitiated) {
        dashboardWnd_.State().statusBanner = L"Checking GitHub Releases for updates...";
        dashboardWnd_.RefreshState();
    }
    updateThread_ = std::thread([this, userInitiated]() {
        if (!userInitiated) {
            for (int i = 0; i < 30 && !shuttingDown_; ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        }
        if (shuttingDown_) {
            updateCheckRunning_.store(false);
            return;
        }
        ReleaseUpdateInfo res = UpdateChecker::CheckLatestGitHubRelease("alimul-avro", "ByteOn", BYTEON_VERSION_UTF8);
        {
            std::lock_guard<std::mutex> lk(updateMutex_);
            pendingUpdateInfo_ = std::move(res);
            pendingUpdateUserInitiated_ = userInitiated;
        }
        updateCheckRunning_.store(false);
        if (!shuttingDown_ && hostHwnd_ && IsWindow(hostHwnd_)) {
            PostMessageW(hostHwnd_, WM_BYTEON_UPDATE_RESULT, 0, 0);
        }
    });
}

void AppController::HandleUpdateCheckResult() {
    ReleaseUpdateInfo info;
    bool userInit = false;
    {
        std::lock_guard<std::mutex> lk(updateMutex_);
        info = pendingUpdateInfo_;
        userInit = pendingUpdateUserInitiated_;
    }
    if (!info.success) {
        if (userInit) {
            dashboardWnd_.State().statusBanner = info.error.empty() ? L"Update check failed." : info.error;
            dashboardWnd_.RefreshState();
        }
        return;
    }
    if (!info.available) {
        if (userInit) {
            dashboardWnd_.State().statusBanner = L"ByteOn is up to date (v" BYTEON_VERSION_WSTR L").";
            dashboardWnd_.RefreshState();
        }
        return;
    }

    std::wstring tagW = Utf8ToWide(info.latestTag);
    dashboardWnd_.State().statusBanner = L"New version " + tagW + L" is available on GitHub!";
    dashboardWnd_.RefreshState();

    std::wstring prompt = L"A new version of ByteOn (" + tagW + L") is available on GitHub Releases.\n\n"
        L"Would you like to download and install the update now?";
    HWND owner = (dashboardWnd_.GetHwnd() && IsWindowVisible(dashboardWnd_.GetHwnd())) ? dashboardWnd_.GetHwnd() : nullptr;
    if (MessageBoxW(owner, prompt.c_str(), L"ByteOn Update Available", MB_YESNO | MB_ICONINFORMATION) == IDYES) {
        if (!info.assetUrl.empty()) {
            std::wstring localExe, dlErr;
            if (UpdateChecker::DownloadAssetToTemp(info.assetUrl, info.assetName.empty() ? L"ByteOn-Setup.exe" : info.assetName, localExe, dlErr)) {
                ShellExecuteW(nullptr, L"open", localExe.c_str(), L"/SILENT", nullptr, SW_SHOWNORMAL);
                PostQuitMessage(0);
                return;
            }
        }
        if (!info.releaseUrl.empty()) {
            ShellExecuteW(nullptr, L"open", info.releaseUrl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    }
}

} // namespace byteon
