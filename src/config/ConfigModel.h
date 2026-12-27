#pragma once

#include "../core/Json.h"
#include "../core/Types.h"
#include "../graphics/GraphRenderer.h"
#include "../interaction/HoverTypes.h"
#include "../monitoring/MonitoringEngine.h"
#include "../theme/ThemeTypes.h"
#include "../typography/TypographyTypes.h"

#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace byteon {

enum class TaskbarLayoutType : uint8_t {
    Minimal = 0,
    Compact = 1,
    Standard = 2,
    Detailed = 3,
    Horizontal = 4,
    Vertical = 5,
    IconOnly = 6,
    TextOnly = 7,
    IconPercent = 8,
    IconValueGraph = 9,
    Custom = 10
};

inline const char* TaskbarLayoutName(TaskbarLayoutType l) {
    switch (l) {
    case TaskbarLayoutType::Minimal: return "Minimal";
    case TaskbarLayoutType::Compact: return "Compact";
    case TaskbarLayoutType::Standard: return "Standard";
    case TaskbarLayoutType::Detailed: return "Detailed";
    case TaskbarLayoutType::Horizontal: return "Horizontal";
    case TaskbarLayoutType::Vertical: return "Vertical (2-Row)";
    case TaskbarLayoutType::IconOnly: return "Icon Only";
    case TaskbarLayoutType::TextOnly: return "Text Only";
    case TaskbarLayoutType::IconPercent: return "Icon + Percentage";
    case TaskbarLayoutType::IconValueGraph: return "Icon + Value + Graph";
    case TaskbarLayoutType::Custom: return "Custom";
    default: return "Standard";
    }
}

enum class TaskbarSeparatorStyle : uint8_t {
    None = 0,
    Pipe = 1,
    Dot = 2,
    Space = 3
};

enum class TaskbarIntegrationMode : uint8_t {
    Auto = 0,
    DockedOverlay = 1,
    EmbeddedChild = 2
};

enum class TaskbarPosition : uint8_t {
    AutoRight = 0,
    Left = 1,
    Right = 2
};

enum class TaskbarAlignment : uint8_t {
    Left = 0,
    Center = 1,
    Right = 2
};

enum class TaskbarSurfaceStyle : uint8_t {
    SeamlessBlend = 0, // TrafficMonitor-style transparent blend over Win10/11 taskbar
    FrostedPill = 1,   // Translucent glass pill with subtle hairline border
    SolidCard = 2,     // Theme surface background card
    AccentBar = 3      // Transparent blend + colored bottom underline indicator
};

enum class TaskbarColorMode : uint8_t {
    MetricColored = 0,    // Distinct bright color per metric + green/orange Down/Up
    ThemeForeground = 1,  // Active theme foreground & secondary ink
    AdaptiveTaskbar = 2,  // High-contrast Windows ink adapting to dark/light backdrop
    ThresholdHeatmap = 3  // Dynamic green -> amber -> red usage coloring
};

enum class TaskbarGraphStyle : uint8_t {
    None = 0,
    SparklineArea = 1,  // Smooth/sharp area graph beside metric
    SparklineLine = 2,  // Crisp line graph beside metric
    MiniBars = 3,       // 8-bar equalizer histogram beside metric
    InlineMeter = 4,    // Compact horizontal utilization bar inside item (0px extra width)
    BackdropGraph = 5,  // Subtle translucent live area fill behind item text (0px extra width)
    BackdropBars = 6    // Translucent low/high bar histogram in number background (0px extra width)
};

struct TaskbarModuleConfig {
    MetricKind kind = MetricKind::Cpu;
    bool enabled = true;
    int customWidthPx = 0; // 0 = auto

    // Sub-metric toggles (each module reads the relevant flags)
    bool showPrimary = true;   // e.g. CPU%, RAM%, GPU%, Net Down, Bat%, Disk Active%
    bool showSecondary = true; // e.g. RAM Used GB, Net Up, Bat Charging, Disk R/W
    bool showTertiary = false; // e.g. CPU/GPU Temp, CPU Freq, GPU VRAM, Bat Remaining

    JsonValue ToJson() const;
    static TaskbarModuleConfig FromJson(const JsonValue& v);
};

struct TaskbarConfig {
    bool enabled = true;
    TaskbarIntegrationMode integrationMode = TaskbarIntegrationMode::Auto;
    TaskbarPosition position = TaskbarPosition::AutoRight;
    TaskbarLayoutType layout = TaskbarLayoutType::Standard;
    std::vector<TaskbarModuleConfig> modules;

    int spacingPx = 8;
    int paddingPx = 8;
    int heightOverridePx = 0; // 0 = match taskbar height
    bool showIcons = true;
    bool showLabels = true;
    bool showMiniGraph = false;
    TaskbarSeparatorStyle separator = TaskbarSeparatorStyle::Space;
    TaskbarAlignment alignment = TaskbarAlignment::Center;
    TaskbarSurfaceStyle surfaceStyle = TaskbarSurfaceStyle::SeamlessBlend;
    TaskbarColorMode colorMode = TaskbarColorMode::MetricColored;
    TaskbarGraphStyle graphStyle = TaskbarGraphStyle::BackdropBars;
    int targetMonitorIndex = 0; // 0 = Primary Windows taskbar monitor, 1..N = Secondary monitors
    int offsetXPx = 0;
    int offsetYPx = 0;
    bool hideInFullscreen = true;

    TaskbarConfig();
    JsonValue ToJson() const;
    static TaskbarConfig FromJson(const JsonValue& v);
};

struct FloatingConfig {
    bool enabled = false;
    bool alwaysOnTop = true;
    bool syncWithTaskbar = true;
    std::string themeId = "midnight";
    float opacity = 0.92f;
    bool compactMode = false;
    bool showGraphs = true;
    bool showIcons = true;
    bool showLabels = true;
    TaskbarLayoutType layout = TaskbarLayoutType::Standard;
    int posX = 48;
    int posY = 48;
    int widthPx = 300;
    int heightPx = 210;
    bool rememberPosition = true;
    bool clickThrough = false; // Gaming HUD pass-through (WS_EX_TRANSPARENT)
    std::array<bool, static_cast<size_t>(MetricKind::Count)> moduleEnabled{true, true, true, true, true, false, true};

    JsonValue ToJson() const;
    static FloatingConfig FromJson(const JsonValue& v);
};

struct GeneralConfig {
    bool startWithWindows = false;
    bool startMinimized = false;
    bool minimizeToTray = true;
    bool checkUpdates = true;
    int updateChannel = 0; // 0 = Stable, 1 = Beta
    std::string skippedUpdateTag;
    bool rememberLastPage = false;
    int lastPage = 0;
    bool cleanTempOnStart = false;
    bool keepAwake = false;
    bool dailySummary = false;
    int dailySummaryHour = 20;
    std::string language = "en-US";
    bool firstLaunchCompleted = false;
    bool sidebarCollapsed = false;
    bool globalHotkeys = true;

    JsonValue ToJson() const;
    static GeneralConfig FromJson(const JsonValue& v);
};

struct ThemeConfig {
    ThemeAppearanceMode appearanceMode = ThemeAppearanceMode::Manual;
    std::string activeThemeId = "midnight";
    std::string lightThemeId = "pure_white";
    std::string darkThemeId = "midnight";
    int scheduleLightHour = 7;
    int scheduleDarkHour = 19;

    JsonValue ToJson() const;
    static ThemeConfig FromJson(const JsonValue& v);
};

struct AlertConfig {
    bool enabled = false;
    int cpuThresholdPct = 90;
    int ramThresholdPct = 90;
    int tempThresholdC = 85;
    int batteryLowPct = 20;
    int sustainSeconds = 5;
    bool trayNotifications = true;
    bool taskbarFlash = true;
    bool quietHours = false;
    int quietStartHour = 23;
    int quietEndHour = 7;
    bool alertCpu = true;
    bool alertRam = true;
    bool alertTemp = true;
    bool alertBattery = true;
    bool alertDisk = true;
    int diskLowPct = 10;
    bool soundAlerts = true;

    JsonValue ToJson() const;
    static AlertConfig FromJson(const JsonValue& v);
};

// Returns true when the local hour is inside the quiet range (supports ranges across midnight).
bool IsQuietHour(int hour, int startHour, int endHour);

struct AdvancedConfig {
    int logLevel = 1; // Info
    int historyRetentionDays = 30;

    JsonValue ToJson() const;
    static AdvancedConfig FromJson(const JsonValue& v);
};

struct AppConfig {
    std::string activeProfileId = "standard";
    GeneralConfig general;
    TaskbarConfig taskbar;
    ThemeConfig theme;
    TypographyConfig typography;
    HoverInteractionConfig hover;
    TooltipConfig tooltip;
    AnimationConfig animations;
    GraphRenderConfig graphs;
    FloatingConfig floating;
    MonitoringSettings monitoring;
    AlertConfig alerts;
    AdvancedConfig advanced;

    static AppConfig MakeDefault();
    JsonValue ToJson() const;
    static AppConfig FromJson(const JsonValue& v);

    bool SaveToFile(const std::filesystem::path& path) const;
    static AppConfig LoadFromFile(const std::filesystem::path& path);
};

} // namespace byteon
