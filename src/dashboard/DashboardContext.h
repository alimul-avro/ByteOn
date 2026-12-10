#pragma once

#include "../config/ConfigModel.h"
#include "../config/ProfileManager.h"
#include "../monitoring/Snapshot.h"
#include "../theme/ThemeEngine.h"
#include "../typography/TypographyTypes.h"
#include "UiToolkit.h"

#include <d2d1_1.h>
#include <functional>
#include <memory>
#include <string>

namespace byteon {

enum class DashboardPage : uint8_t {
    Overview = 0,
    Cpu,
    Memory,
    Gpu,
    Network,
    Storage,
    Battery,
    Taskbar,
    Floating,
    Themes,
    Settings,
    About,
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

    AppConfig* config = nullptr;
    ThemeEngine* themeEngine = nullptr;
    ProfileManager* profileManager = nullptr;
    ThemeDefinition activeTheme;
    std::shared_ptr<const SystemSnapshot> snapshot;

    std::function<void()> onConfigChanged;
    std::function<void(const std::string&)> onApplyProfile;
    std::function<void(const std::string&)> onApplyPreset;
    std::function<void()> onResetDefaults;
    std::function<void()> onExportDiagnostics;
};

} // namespace byteon
