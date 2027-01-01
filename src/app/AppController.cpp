#include "AppController.h"
#include "../config/PresetGallery.h"
#include "../core/Logger.h"
#include "../core/SingleInstance.h"
#include "../core/StartupManager.h"
#include "../core/WinUtils.h"
#include "../../resources/resource.h"

#include <commdlg.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <chrono>
#include <algorithm>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace byteon {

namespace {
constexpr const wchar_t* kHostWndClass = L"ByteOnAppCoordinatorClass";
constexpr UINT WM_BYTEON_ALERT = WM_APP + 2;
constexpr UINT WM_BYTEON_UPDATE_RESULT = WM_APP + 3;
constexpr UINT WM_BYTEON_TOAST = WM_APP + 12;
constexpr UINT_PTR kUpdateTimer = 77;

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

bool AppController::Initialize(HINSTANCE hInst, bool startMinimized, int initialPageOverride, bool forceFloating, bool safeMode) {
    hInst_ = hInst;
    safeMode_ = safeMode;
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
    if (hasExistingConfig && !safeMode_) {
        std::error_code bec;
        std::filesystem::copy_file(configPath_, dataDir_ / L"config.backup.json",
            std::filesystem::copy_options::overwrite_existing, bec);
    }
    config_ = safeMode_ ? AppConfig{} : AppConfig::LoadFromFile(configPath_);
    if (safeMode_) {
        config_.general.startWithWindows = false;
        config_.general.cleanTempOnStart = false;
        config_.general.startMinimized = false;
    }
    const bool regEnabled = StartupManager::IsEnabled();
    config_.general.startWithWindows = regEnabled;
    if (regEnabled && !hasExistingConfig) {
        config_.general.startMinimized = StartupManager::IsMinimizedFlagSet();
    }
    updates_.Load(config_.general.checkUpdates);
    if (!UpdateChecker::IsNewerVersion(updates_.ready, BYTEON_VERSION_UTF8)) {
        ForgetUpdate();
    } else if (!safeMode_ && updates_.automatic && updates_.tried != updates_.ready &&
               LaunchInstaller(startMinimized ? L"/MINIMIZED" : L"/NOMINIMIZED")) {
        return false; // The new version takes over.
    } else {
        updatePhase_ = UpdatePhase::Ready;
        updateVersion_ = Utf8ToWide(updates_.ready);
        updateInstallerPath_ = (UpdateChecker::UpdateDownloadDir() / UpdateChecker::SetupName(updates_.ready)).wstring();
    }
    if (forceFloating) config_.floating.enabled = true;
    Logger::Instance().SetLevel(static_cast<LogLevel>(std::clamp(config_.advanced.logLevel, 0, 3)));
    {
        std::error_code lec;
        const auto logsDir = dataDir_ / L"logs";
        const int keepDays = std::max(1, config_.advanced.historyRetentionDays);
        const auto cutoff = std::filesystem::file_time_type::clock::now() - std::chrono::hours(24 * keepDays);
        for (const auto& entry : std::filesystem::directory_iterator(logsDir, lec)) {
            if (lec) break;
            std::error_code sec;
            if (!entry.is_regular_file(sec)) continue;
            if (entry.path().filename() == L"byteon.log") continue;
            auto wt = entry.last_write_time(sec);
            if (!sec && wt < cutoff) std::filesystem::remove(entry.path(), sec);
        }
    }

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
        config_.alerts.sustainSeconds,
        config_.alerts.quietHours,
        config_.alerts.quietStartHour,
        config_.alerts.quietEndHour,
        config_.alerts.alertCpu,
        config_.alerts.alertRam,
        config_.alerts.alertTemp,
        config_.alerts.alertBattery,
        config_.alerts.alertDisk,
        config_.alerts.diskLowPct
    });
    SetThreadExecutionState(ES_CONTINUOUS | (config_.general.keepAwake ? ES_SYSTEM_REQUIRED : 0));
    monitoring_.SetAlertCallback([this](const std::wstring& title, const std::wstring& body) {
        {
            std::lock_guard<std::mutex> lk(alertMutex_);
            pendingAlertTitle_ = title;
            pendingAlertBody_ = body;
            SYSTEMTIME st{};
            GetLocalTime(&st);
            wchar_t stamp[48]{};
            std::swprintf(stamp, 48, L"%04d-%02d-%02d %02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
            alertHistory_.push_back(std::wstring(stamp) + L"  " + body);
            if (alertHistory_.size() > 50) alertHistory_.erase(alertHistory_.begin());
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
        },
        [this]() { RunFreeRam(); },
        [this]() { EmptyTempNow(); },
        [this]() { ShellExecuteW(nullptr, L"open", L"taskmgr.exe", nullptr, nullptr, SW_SHOWNORMAL); },
        [this]() { StartUpdateCheck(true); });

    dashboardWnd_.SetOnRequestExit([this]() { PostQuitMessage(0); });
    dashboardWnd_.SetOnPageStateChanged([this](bool visible, DashboardPage page) {
        monitoring_.SetProcessesViewActive(visible && page == DashboardPage::Processes);
        if (visible && config_.general.rememberLastPage) {
            config_.general.lastPage = static_cast<int>(page);
        }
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
    ds.onSetInternet = [this](bool on) { SetInternet(on); };
    ds.onSetAutoUpdate = [this](bool on) { SetAutoUpdate(on); };
    ShowUpdateSwitches();
    ds.onExportAllSettings = [this]() { ExportAllSettings(); };
    ds.onExportAlertHistory = [this]() { ExportAlertHistory(); };
    ds.onImportAllSettings = [this]() { ImportAllSettings(); };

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
            : ((config_.general.rememberLastPage && config_.general.lastPage >= 0 &&
                config_.general.lastPage < static_cast<int>(DashboardPage::Count))
                ? static_cast<DashboardPage>(config_.general.lastPage)
                : DashboardPage::Processes);
        dashboardWnd_.Show(pg);
    }

    if (!config_.general.firstLaunchCompleted) {
        config_.general.firstLaunchCompleted = true;
        config_.SaveToFile(configPath_);
    }

    if (config_.general.cleanTempOnStart) {
        EmptyTempNow();
    }

    if (!safeMode_) SetTimer(hostHwnd_, kUpdateTimer, 3000, nullptr);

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
    updateCancel_.store(true);

    if (updateThread_.joinable()) {
        updateThread_.join();
    }
    if (bgThread_.joinable()) {
        bgThread_.join();
    }

    if (subToken_ != 0) {
        monitoring_.Unsubscribe(subToken_);
        subToken_ = 0;
    }
    monitoring_.Stop();
    SetThreadExecutionState(ES_CONTINUOUS);
    if (!safeMode_) config_.SaveToFile(configPath_);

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
    // While Windows shuts down, the next start installs the update instead.
    if (!sessionEnding_ && !safeMode_ && !installerLaunched_ && updates_.automatic &&
        !updates_.ready.empty() && updates_.tried != updates_.ready) {
        LaunchInstaller(L"/NOSTART");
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
    if (snap && config_.general.dailySummary) {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        const int dayKey = st.wYear * 10000 + st.wMonth * 100 + st.wDay;
        if (st.wHour == config_.general.dailySummaryHour && lastSummaryDay_ != dayKey) {
            lastSummaryDay_ = dayKey;
            std::wstring msg = L"CPU " + FormatPercent(snap->cpu.utilizationPct, 1) +
                L" | RAM " + FormatPercent(snap->memory.utilizationPct, 1) +
                L" | Processes " + std::to_wstring(snap->processes.totalProcesses);
            if (snap->battery.present) msg += L" | Battery " + FormatPercent(snap->battery.percentage, 0);
            PostToast(L"ByteOn Daily Summary", msg);
        }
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
        config_.alerts.sustainSeconds,
        config_.alerts.quietHours,
        config_.alerts.quietStartHour,
        config_.alerts.quietEndHour,
        config_.alerts.alertCpu,
        config_.alerts.alertRam,
        config_.alerts.alertTemp,
        config_.alerts.alertBattery,
        config_.alerts.alertDisk,
        config_.alerts.diskLowPct
    });
    SetThreadExecutionState(ES_CONTINUOUS | (config_.general.keepAwake ? ES_SYSTEM_REQUIRED : 0));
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

void AppController::ExportAlertHistory() {
    wchar_t fileBuf[MAX_PATH] = L"byteon_alerts.csv";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hostHwnd_;
    ofn.lpstrFilter = L"CSV Files (*.csv)\0*.csv\0All Files (*.*)\0*.*\0\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"csv";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return;
    std::vector<std::wstring> hist;
    {
        std::lock_guard<std::mutex> lk(alertMutex_);
        hist = alertHistory_;
    }
    auto esc = [](const std::string& s) {
        std::string o;
        for (char c : s) {
            if (c == '"') o += "\"\"";
            else if (c != '\r' && c != '\n') o += c;
        }
        return o;
    };
    std::string csv = "time,message\n";
    for (const auto& line : hist) {
        const std::string u = WideToUtf8(line);
        std::string ts = u.size() > 16 ? u.substr(0, 16) : "";
        std::string msg = u.size() > 18 ? u.substr(18) : u;
        csv += "\"" + esc(ts) + "\",\"" + esc(msg) + "\"\n";
    }
    const bool ok = WriteTextFileUtf8Atomic(fileBuf, csv);
    dashboardWnd_.State().statusBanner = ok ? L"Alert history exported to CSV." : L"Could not write the alert history file.";
    dashboardWnd_.RefreshState();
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
    } else if (cmd == TrayIconManager::CmdMuteAlerts) {
        alertsMutedUntil_ = GetTickCount64() + 3600000ULL;
        dashboardWnd_.State().statusBanner = L"Alert tray balloons muted for 1 hour.";
        dashboardWnd_.RefreshState();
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
            dashboardWnd_.State().alertHistory = alertHistory_;
        }
        if (!body.empty() && !dataDir_.empty()) {
            std::string logText;
            for (const auto& h : dashboardWnd_.State().alertHistory) {
                logText += WideToUtf8(h) + "\n";
            }
            WriteTextFileUtf8Atomic(dataDir_ / L"alerts_history.log", logText);
        }
        const bool muted = GetTickCount64() < alertsMutedUntil_;
        if (config_.alerts.trayNotifications && !body.empty() && !muted) {
            trayIcon_.ShowBalloonAlert(title, body);
        }
        if (config_.alerts.soundAlerts && !body.empty() && !muted) {
            MessageBeep(MB_ICONEXCLAMATION);
        }
        return 0;
    }

    case WM_BYTEON_TOAST: {
        std::wstring title, body;
        {
            std::lock_guard<std::mutex> lk(alertMutex_);
            title.swap(pendingToastTitle_);
            body.swap(pendingToastBody_);
        }
        if (!body.empty()) trayIcon_.ShowBalloonAlert(title, body);
        return 0;
    }

    case WM_TIMER:
        if (wParam == kUpdateTimer) OnUpdateTimer();
        return 0;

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
        sessionEnding_ = wParam != 0;
        if (wParam) Shutdown();
        return 0;
    }
    return DefWindowProcW(hostHwnd_, msg, wParam, lParam);
}

void AppController::OnUpdateTimer() {
    SetTimer(hostHwnd_, kUpdateTimer, updates_.internet < 0 ? 3000 : 3600 * 1000, nullptr);
    if (updates_.internet < 0) {
        // The one question about internet access, asked while the Dashboard is open.
        const HWND owner = dashboardWnd_.GetHwnd();
        if (askingInternet_ || !owner || !IsWindowVisible(owner) || IsIconic(owner)) return;
        askingInternet_ = true;
        const bool yes = MessageBoxW(owner,
            L"May ByteOn go online for updates?\n\n"
            L"It contacts only GitHub and never sends your data. You can change this in Settings at any time.",
            L"ByteOn Updates", MB_YESNO | MB_ICONQUESTION) == IDYES;
        askingInternet_ = false;
        if (!shuttingDown_) SetInternet(yes);
        return;
    }
    if (updates_.internet != 1 || !updates_.automatic || !updates_.ready.empty()) return;
    // A clock that was set back must not stop the checks.
    const int64_t since = static_cast<int64_t>(std::time(nullptr)) - updates_.checked;
    if (since >= 0 && since < 23 * 3600) return;
    StartUpdateCheck(false);
}

void AppController::ShowUpdateSwitches() {
    auto& ds = dashboardWnd_.State();
    ds.internetOn = updates_.internet == 1;
    ds.autoUpdateOn = updates_.internet == 1 && updates_.automatic;
}

void AppController::SetInternet(bool on) {
    updates_.internet = on ? 1 : 0;
    updates_.Save();
    if (!on) updateCancel_.store(true);
    ShowUpdateSwitches();
    dashboardWnd_.State().statusBanner = on ? L"Internet access is on, for updates only." : L"Internet access is off.";
    dashboardWnd_.RefreshState();
    if (on) OnUpdateTimer();
}

void AppController::SetAutoUpdate(bool on) {
    if (updates_.internet != 1) {
        dashboardWnd_.State().statusBanner = L"Turn on Internet Access first.";
    } else {
        updates_.automatic = on;
        updates_.Save();
        dashboardWnd_.State().statusBanner = on ? L"Automatic updates are on." : L"Automatic updates are off.";
    }
    ShowUpdateSwitches();
    dashboardWnd_.RefreshState();
    if (on) OnUpdateTimer();
}

bool AppController::AllowInternet() {
    if (updates_.internet == 1) return true;
    if (MessageBoxW(dashboardWnd_.GetHwnd(), L"ByteOn asks GitHub for a new version.\n\nInternet access is off. Turn it on?",
            L"ByteOn Updates", MB_YESNO | MB_ICONQUESTION) != IDYES) return false;
    updates_.internet = 1;
    updates_.Save();
    ShowUpdateSwitches();
    return true;
}

// Removes the download and keeps the settings.
void AppController::ForgetUpdate() {
    if (!updates_.ready.empty()) {
        updates_.ready.clear();
        updates_.Save();
    }
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(UpdateChecker::UpdateDownloadDir(), ec)) {
        std::error_code rec;
        if (entry.path().filename() != UpdateState::File().filename()) std::filesystem::remove(entry.path(), rec);
    }
}

// Starts the new version's setup, which waits for ByteOn to end and then replaces its files.
bool AppController::LaunchInstaller(const std::wstring& options) {
    const auto folder = UpdateChecker::UpdateDownloadDir();
    const std::wstring name = UpdateChecker::SetupName(updates_.ready);
    const auto sums = ReadTextFileUtf8(folder / L"SHA256SUMS.txt");
    const std::string hash = sums ? UpdateChecker::SignedHash(*sums, name) : std::string();
    if (hash.empty() || UpdateChecker::FileHash(folder / name) != hash) return false;

    const auto own = GetExecutableDir();
    const auto probe = own / L"update-probe.tmp";
    HANDLE file = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    CloseHandle(file);

    // Each version is tried once by itself, so that a problem can't come back every time.
    updates_.tried = updates_.ready;
    updates_.Save();
    std::wstring line = L"\"" + (folder / name).wstring() + L"\" /UPDATE /WAIT=" + std::to_wstring(GetCurrentProcessId()) +
        L" \"/D=" + own.wstring() + L"\" " + options;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW((folder / name).c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, folder.c_str(), &si, &pi)) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return installerLaunched_ = true;
}

void AppController::StartUpdateCheck(bool userInitiated) {
    bool alreadyReady = false;
    {
        std::lock_guard<std::mutex> lk(updateMutex_);
        alreadyReady = (updatePhase_ == UpdatePhase::Ready && !updateInstallerPath_.empty());
    }
    if (alreadyReady) {
        if (userInitiated) PromptInstallReadyUpdate();
        return;
    }
    if (updates_.internet != 1 && !(userInitiated && AllowInternet())) return;
    if (updateCheckRunning_.exchange(true)) {
        if (userInitiated) {
            dashboardWnd_.State().statusBanner = L"An update check is already running.";
            dashboardWnd_.RefreshState();
        }
        return;
    }
    if (updateThread_.joinable()) updateThread_.join();
    updateCancel_.store(false);
    {
        std::lock_guard<std::mutex> lk(updateMutex_);
        updatePhase_ = UpdatePhase::Checking;
        updateVersion_.clear();
        updateInstallerPath_.clear();
        updateError_.clear();
        updateDownloaded_ = 0;
        updateTotal_ = 0;
        updateUserInitiated_ = userInitiated;
        updateSkipped_ = false;
    }
    if (userInitiated) {
        dashboardWnd_.State().statusBanner = L"Checking for updates...";
        dashboardWnd_.RefreshState();
    }
    const bool includePrerelease = (config_.general.updateChannel == 1);
    const std::string skippedTag = config_.general.skippedUpdateTag;
    updateThread_ = std::thread([this, userInitiated, includePrerelease, skippedTag]() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        if (shuttingDown_ || updateCancel_.load()) {
            updateCheckRunning_.store(false);
            return;
        }
        ReleaseUpdateInfo res = UpdateChecker::CheckLatestGitHubRelease(BYTEON_VERSION_UTF8, includePrerelease);
        if (shuttingDown_ || updateCancel_.load()) {
            updateCheckRunning_.store(false);
            return;
        }

        auto postResult = [this]() {
            if (!shuttingDown_ && hostHwnd_ && IsWindow(hostHwnd_)) {
                PostMessageW(hostHwnd_, WM_BYTEON_UPDATE_RESULT, 0, 0);
            }
        };

        if (!res.success) {
            {
                std::lock_guard<std::mutex> lk(updateMutex_);
                updatePhase_ = UpdatePhase::Error;
                updateError_ = res.error.empty() ? L"Update check failed." : res.error;
            }
            updateCheckRunning_.store(false);
            postResult();
            return;
        }
        if (!res.available) {
            {
                std::lock_guard<std::mutex> lk(updateMutex_);
                updatePhase_ = UpdatePhase::UpToDate;
            }
            updateCheckRunning_.store(false);
            postResult();
            return;
        }
        if (!skippedTag.empty() && res.latestTag == skippedTag) {
            {
                std::lock_guard<std::mutex> lk(updateMutex_);
                updatePhase_ = UpdatePhase::UpToDate;
                updateVersion_ = Utf8ToWide(res.latestTag);
                updateSkipped_ = true;
            }
            updateCheckRunning_.store(false);
            postResult();
            return;
        }

        auto fail = [&](const std::wstring& why) {
            {
                std::lock_guard<std::mutex> lk(updateMutex_);
                updatePhase_ = updateCancel_.load() ? UpdatePhase::Idle : UpdatePhase::Error;
                updateError_ = why;
            }
            updateCheckRunning_.store(false);
            postResult();
        };
        const std::wstring tagW = Utf8ToWide(res.latestTag);
        const std::wstring fileName = UpdateChecker::SetupName(res.latestTag);
        if (res.assetUrl.empty() || res.sumsUrl.empty()) return fail(L"The new version is not complete yet. Try again later.");
        std::string sums;
        std::wstring sumsErr;
        if (!UpdateChecker::ReadUrl(res.sumsUrl, sums, sumsErr)) return fail(sumsErr);
        const std::string hash = UpdateChecker::SignedHash(sums, fileName);
        if (hash.empty()) return fail(L"The new version isn't signed by the ByteOn project, so it isn't installed.");
        const std::wstring localPath = (UpdateChecker::UpdateDownloadDir() / fileName).wstring();
        const bool installerCached = UpdateChecker::FileHash(localPath) == hash;

        if (!installerCached) {
            {
                std::lock_guard<std::mutex> lk(updateMutex_);
                updatePhase_ = UpdatePhase::Downloading;
                updateVersion_ = tagW;
                updateInstallerPath_ = localPath;
                updateDownloaded_ = 0;
                updateTotal_ = res.assetSize;
            }
            postResult();

            auto lastPost = std::chrono::steady_clock::now();
            auto onProgress = [this, &lastPost](uint64_t done, uint64_t total) {
                {
                    std::lock_guard<std::mutex> lk(updateMutex_);
                    updateDownloaded_ = done;
                    if (total > 0) updateTotal_ = total;
                }
                const auto now = std::chrono::steady_clock::now();
                if (now - lastPost >= std::chrono::milliseconds(200)) {
                    lastPost = now;
                    if (!shuttingDown_ && hostHwnd_ && IsWindow(hostHwnd_)) {
                        PostMessageW(hostHwnd_, WM_BYTEON_UPDATE_RESULT, 0, 0);
                    }
                }
            };

            std::wstring dlErr;
            const bool ok = UpdateChecker::DownloadAssetToFile(res.assetUrl, localPath, updateCancel_, onProgress, dlErr);
            if (shuttingDown_) {
                updateCheckRunning_.store(false);
                return;
            }
            if (!ok) return fail(dlErr.empty() ? L"Update download failed." : dlErr);
            if (UpdateChecker::FileHash(localPath) != hash) {
                std::error_code rmEc;
                std::filesystem::remove(localPath, rmEc);
                return fail(L"The download is damaged, so it isn't installed.");
            }
        }
        if (!WriteTextFileUtf8Atomic(UpdateChecker::UpdateDownloadDir() / L"SHA256SUMS.txt", sums)) {
            return fail(L"The update can't be saved on this PC.");
        }

        {
            std::lock_guard<std::mutex> lk(updateMutex_);
            updatePhase_ = UpdatePhase::Ready;
            updateVersion_ = tagW;
            updateNotes_ = res.notes;
            updateInstallerPath_ = localPath;
            if (updateTotal_ > 0) updateDownloaded_ = updateTotal_;
        }
        updateCheckRunning_.store(false);
        postResult();
    });
}

void AppController::HandleUpdateCheckResult() {
    UpdatePhase phase = UpdatePhase::Idle;
    std::wstring version, path, err;
    uint64_t done = 0, total = 0;
    bool userInit = false;
    bool skipped = false;
    {
        std::lock_guard<std::mutex> lk(updateMutex_);
        phase = updatePhase_;
        version = updateVersion_;
        path = updateInstallerPath_;
        err = updateError_;
        done = updateDownloaded_;
        total = updateTotal_;
        userInit = updateUserInitiated_;
        skipped = updateSkipped_;
    }

    auto& ds = dashboardWnd_.State();
    switch (phase) {
    case UpdatePhase::Downloading: {
        std::wstring msg = L"Downloading ByteOn " + version + L" in the background";
        if (total > 0) {
            msg += L" (" + std::to_wstring((done * 100) / total) + L"%)";
        } else if (done > 0) {
            msg += L" (" + FormatBytes(done, 1) + L")";
        }
        msg += L"...";
        ds.statusBanner = msg;
        dashboardWnd_.RefreshState();
        break;
    }
    case UpdatePhase::UpToDate:
        updates_.checked = static_cast<int64_t>(std::time(nullptr));
        updates_.Save();
        if (userInit) {
            ds.statusBanner = skipped
                ? (L"Version " + version + L" was skipped. Check again after the next release.")
                : (L"ByteOn is up to date (v" BYTEON_VERSION_WSTR L").");
            dashboardWnd_.RefreshState();
        }
        break;
    case UpdatePhase::Error:
        LOG_INFOW("Update", L"Update failed: " + err);
        if (userInit) {
            ds.statusBanner = err.empty() ? L"Update check failed." : err;
            dashboardWnd_.RefreshState();
        }
        break;
    case UpdatePhase::Ready:
        ds.statusBanner = L"ByteOn " + version + L" is ready to install.";
        dashboardWnd_.RefreshState();
        updates_.checked = static_cast<int64_t>(std::time(nullptr));
        updates_.ready = WideToUtf8(version[0] == L'v' ? version.substr(1) : version);
        {
            std::lock_guard<std::mutex> lk(updateMutex_);
            updates_.notes = updateNotes_;
        }
        updates_.Save();
        if (userInit) {
            PromptInstallReadyUpdate();
        } else {
            trayIcon_.ShowBalloonAlert(L"ByteOn update ready", L"ByteOn " + version + (updates_.automatic
                ? L" installs when ByteOn closes or starts again." : L" is ready. Click Check for Updates to install it."));
        }
        break;
    default:
        break;
    }
}

void AppController::PromptInstallReadyUpdate() {
    std::wstring version, path;
    {
        std::lock_guard<std::mutex> lk(updateMutex_);
        version = updateVersion_;
        path = updateInstallerPath_;
    }
    if (path.empty() || !UpdateChecker::IsInstallerReady(path, 0)) {
        {
            std::lock_guard<std::mutex> lk(updateMutex_);
            updatePhase_ = UpdatePhase::Idle;
            updateInstallerPath_.clear();
        }
        dashboardWnd_.State().statusBanner = L"The downloaded update is missing. Click Check for Updates again.";
        dashboardWnd_.RefreshState();
        return;
    }

    const HWND dashHwnd = dashboardWnd_.GetHwnd();
    const HWND owner = (dashHwnd && IsWindowVisible(dashHwnd)) ? dashHwnd : nullptr;
    std::wstring notes = Utf8ToWide(updates_.notes);
    if (notes.size() > 1500) notes = notes.substr(0, 1500) + L"...";
    const std::wstring prompt = L"ByteOn " + version +
        L" is ready to install.\n\n" + (notes.empty() ? std::wstring() : L"What's new:\n" + notes + L"\n\n") +
        L"Yes: install now. ByteOn will close, install the update and start again.\n"
        L"No: install later from Check for Updates.\n"
        L"Cancel: skip this version.";
    const int choice = MessageBoxW(owner, prompt.c_str(), L"ByteOn Update Ready", MB_YESNOCANCEL | MB_ICONINFORMATION);
    if (choice == IDYES) {
        InstallReadyUpdate();
    } else if (choice == IDCANCEL) {
        config_.general.skippedUpdateTag = WideToUtf8(version);
        draftConfig_.general.skippedUpdateTag = config_.general.skippedUpdateTag;
        config_.SaveToFile(configPath_);
        ForgetUpdate();
        {
            std::lock_guard<std::mutex> lk(updateMutex_);
            updatePhase_ = UpdatePhase::Idle;
            updateInstallerPath_.clear();
        }
        dashboardWnd_.State().statusBanner = L"Version " + version + L" skipped. Check again after the next release.";
        dashboardWnd_.RefreshState();
    } else {
        dashboardWnd_.State().statusBanner = L"ByteOn " + version +
            L" is ready to install. Click Check for Updates to install it.";
        dashboardWnd_.RefreshState();
    }
}

void AppController::InstallReadyUpdate() {
    std::wstring path;
    {
        std::lock_guard<std::mutex> lk(updateMutex_);
        path = updateInstallerPath_;
    }
    if (path.empty() || !UpdateChecker::IsInstallerReady(path, 0)) {
        dashboardWnd_.State().statusBanner = L"The downloaded update is missing. Click Check for Updates again.";
        dashboardWnd_.RefreshState();
        return;
    }
    config_.SaveToFile(configPath_);
    if (!LaunchInstaller(L"/NOMINIMIZED")) {
        dashboardWnd_.State().statusBanner = L"The update can't be installed here. Download it from GitHub instead.";
        dashboardWnd_.RefreshState();
        return;
    }
    PostQuitMessage(0);
}

void AppController::RunBackgroundTask(std::function<void()> task) {
    if (shuttingDown_) return;
    if (bgThread_.joinable()) bgThread_.join();
    bgThread_ = std::thread([this, task = std::move(task)]() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        task();
    });
}

void AppController::PostToast(const std::wstring& title, const std::wstring& body) {
    if (shuttingDown_) return;
    {
        std::lock_guard<std::mutex> lk(alertMutex_);
        pendingToastTitle_ = title;
        pendingToastBody_ = body;
    }
    if (hostHwnd_ && IsWindow(hostHwnd_)) {
        PostMessageW(hostHwnd_, WM_BYTEON_TOAST, 0, 0);
    }
}

void AppController::RunFreeRam() {
    RunBackgroundTask([this]() {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        uint32_t trimmed = 0, total = 0;
        if (snap != INVALID_HANDLE_VALUE) {
            PROCESSENTRY32W pe{};
            pe.dwSize = sizeof(pe);
            if (Process32FirstW(snap, &pe)) {
                do {
                    ++total;
                    HANDLE hp = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_SET_QUOTA, FALSE, pe.th32ProcessID);
                    if (hp) {
                        if (SetProcessWorkingSetSize(hp, static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1)) != FALSE) {
                            ++trimmed;
                        }
                        CloseHandle(hp);
                    }
                } while (Process32NextW(snap, &pe));
            }
            CloseHandle(snap);
        }
        PostToast(L"ByteOn Free RAM", L"Trimmed the working set of " + std::to_wstring(trimmed) +
            L" of " + std::to_wstring(total) + L" processes.");
    });
}

void AppController::EmptyTempNow() {
    RunBackgroundTask([this]() {
        auto items = ScanTempLeftovers(7, 2000);
        uint32_t removed = 0;
        const uint64_t freed = DeleteTempLeftovers(items, removed);
        PostToast(L"ByteOn Temp Cleanup", L"Moved " + std::to_wstring(removed) +
            L" Temp items older than 7 days to the Recycle Bin (" + FormatBytes(freed, 1) + L").");
    });
}

void AppController::ExportAllSettings() {
    wchar_t fileBuf[MAX_PATH] = L"byteon_all_settings.json";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = dashboardWnd_.GetHwnd();
    ofn.lpstrFilter = L"JSON Files (*.json)\0*.json\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"json";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return;

    JsonValue root = JsonValue::MakeObject();
    root.Set("format", "byteon-all-settings-1");
    root.Set("config", config_.ToJson());
    JsonValue profiles = JsonValue::MakeArray();
    for (const auto& p : profileManager_.GetAllProfiles()) {
        if (!p.builtin) profiles.Push(p.ToJson());
    }
    root.Set("profiles", std::move(profiles));
    JsonValue themes = JsonValue::MakeArray();
    for (const auto& t : themeEngine_.GetAllThemes()) {
        if (!t.builtin) themes.Push(t.ToJson());
    }
    root.Set("themes", std::move(themes));

    const bool ok = WriteTextFileUtf8Atomic(fileBuf, root.Dump(2));
    dashboardWnd_.State().statusBanner = ok ? L"All settings exported." : L"Could not write the settings file.";
    dashboardWnd_.RefreshState();
}

void AppController::ImportAllSettings() {
    wchar_t fileBuf[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = dashboardWnd_.GetHwnd();
    ofn.lpstrFilter = L"JSON Files (*.json)\0*.json\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"json";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn)) return;

    auto txt = ReadTextFileUtf8(fileBuf);
    auto parsed = txt ? JsonValue::Parse(*txt) : std::nullopt;
    if (!parsed || !parsed->IsObject()) {
        dashboardWnd_.State().statusBanner = L"Invalid settings file.";
        dashboardWnd_.RefreshState();
        return;
    }

    int importedProfiles = 0;
    int importedThemes = 0;
    if (parsed->Has("themes") && parsed->Get("themes").IsArray()) {
        for (const auto& tj : parsed->Get("themes").AsArray()) {
            ThemeDefinition th = ThemeDefinition::FromJson(tj, true);
            if (!th.id.empty() && themeEngine_.SaveCustomTheme(th)) ++importedThemes;
        }
    }
    if (parsed->Has("profiles") && parsed->Get("profiles").IsArray()) {
        for (const auto& pj : parsed->Get("profiles").AsArray()) {
            auto pe = ProfileEntry::FromJson(pj, true);
            if (pe) {
                profileManager_.CreateProfileFromCurrent(pe->name, pe->config);
                ++importedProfiles;
            }
        }
    }
    if (parsed->Has("config") && parsed->Get("config").IsObject()) {
        config_ = AppConfig::FromJson(parsed->Get("config"));
        config_.general.firstLaunchCompleted = true;
        draftConfig_ = config_;
        dashboardWnd_.State().hasPendingSettings = false;
        dashboardWnd_.State().hasDraftTheme = false;
        OnConfigChanged(true);
    }
    dashboardWnd_.State().statusBanner = L"Imported settings, " + std::to_wstring(importedProfiles) +
        L" profiles and " + std::to_wstring(importedThemes) + L" themes.";
    dashboardWnd_.RefreshState();
}

} // namespace byteon
