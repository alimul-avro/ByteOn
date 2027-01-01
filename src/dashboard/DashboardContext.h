#pragma once

#include "../analyzer/AnalyzerState.h"
#include "../config/ConfigModel.h"
#include "../config/ProfileManager.h"
#include "../monitoring/ProcessMonitor.h"
#include "../monitoring/Snapshot.h"
#include "../theme/ThemeEngine.h"
#include "../typography/TypographyTypes.h"
#include "UiToolkit.h"

#include <d2d1_1.h>
#include <functional>
#include <memory>
#include <string>
#include <unordered_set>

namespace byteon {

enum class DashboardPage : uint8_t {
    Overview = 0,
    Cpu,
    Memory,
    Gpu,
    Network,
    Storage,
    Battery,
    Processes,
    Power,
    Taskbar,
    Floating,
    Themes,
    Settings,
    About,
    Analyzer,
    Count
};

enum class SettingsSubTab : uint8_t {
    General = 0,
    Fonts = 1,
    Hover = 2,
    Animations = 3,
    Graphs = 4,
    Monitoring = 5,
    Advanced = 6
};

enum class ProcessesSubTab : uint8_t {
    Running = 0,
    Startup = 1,
    Services = 2
};

struct DashboardState {
    HWND hwnd = nullptr;
    DashboardPage activePage = DashboardPage::Overview;
    SettingsSubTab settingsTab = SettingsSubTab::General;
    ThemeCategory themeFilterCat = ThemeCategory::Dark;
    size_t selectedGpuIdx = 0;
    FontTarget selectedFontTarget = FontTarget::Global;
    int selectedModuleIdx = 0;
    std::string editingThemeId;
    ThemeDefinition draftTheme;
    bool hasDraftTheme = false;
    std::wstring statusBanner;

    ProcessSortBy processSortBy = ProcessSortBy::Cpu;
    bool processSortDesc = true;
    int processFilterMode = 0; // 0 = All, 1 = Active CPU (>0.1%), 2 = High Memory (>100 MB)
    ProcessesSubTab processesTab = ProcessesSubTab::Running;
    bool processGroupByApp = true;
    bool processTreeMode = false;
    std::vector<std::wstring> alertHistory;
    std::wstring processSearchQuery;
    std::wstring selectedProcessGroupKey;
    std::unordered_set<std::wstring> expandedProcessGroups;
    uint32_t selectedProcessPid = 0;
    int serviceFilterMode = 0; // 0 = All, 1 = Running Only
    bool previewLightTaskbar = false;
    bool hasPendingSettings = false;
    bool isRecordingBenchmark = false;
    size_t recordedBenchmarkSamples = 0;

    AppConfig* config = nullptr;
    ThemeEngine* themeEngine = nullptr;
    ProfileManager* profileManager = nullptr;
    ThemeDefinition activeTheme;
    AnalyzerState analyzer;
    std::shared_ptr<const SystemSnapshot> snapshot;

    std::function<void()> onConfigChanged;
    std::function<void()> onApplySettings;
    std::function<void()> onDiscardSettings;
    std::function<void()> onRestoreDefaultSettings;
    std::function<void(const std::string&)> onApplyProfile;
    std::function<void(const std::string&)> onApplyPreset;
    std::function<void()> onResetDefaults;
    std::function<void()> onExportDiagnostics;
    std::function<void()> onRequestProcessRefresh;
    std::function<void()> onCheckUpdates;
    std::function<void(bool)> onSetInternet;
    std::function<void(bool)> onSetAutoUpdate;
    bool internetOn = false;
    bool autoUpdateOn = false;
    std::function<void()> onExportAllSettings;
    std::function<void()> onExportAlertHistory;
    std::function<void()> onImportAllSettings;
    std::function<void()> onToggleBenchmarkRecord;
};

} // namespace byteon
