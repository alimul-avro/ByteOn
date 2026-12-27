#include "ConfigModel.h"
#include "../core/WinUtils.h"
#include <algorithm>

namespace byteon {

JsonValue TaskbarModuleConfig::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("kind", MetricKindId(kind));
    v.Set("enabled", enabled);
    v.Set("customWidthPx", customWidthPx);
    v.Set("showPrimary", showPrimary);
    v.Set("showSecondary", showSecondary);
    v.Set("showTertiary", showTertiary);
    return v;
}

TaskbarModuleConfig TaskbarModuleConfig::FromJson(const JsonValue& v) {
    TaskbarModuleConfig m;
    if (!v.IsObject()) return m;
    m.kind = MetricKindFromId(v.Get("kind").AsString("cpu"));
    m.enabled = v.Get("enabled").AsBool(true);
    m.customWidthPx = std::clamp(v.Get("customWidthPx").AsInt(0), 0, 400);
    m.showPrimary = v.Get("showPrimary").AsBool(true);
    m.showSecondary = v.Get("showSecondary").AsBool(true);
    m.showTertiary = v.Get("showTertiary").AsBool(false);
    return m;
}

TaskbarConfig::TaskbarConfig() {
    modules = {
        {MetricKind::Cpu, true, 0, true, false, false},
        {MetricKind::Ram, true, 0, true, true, false},
        {MetricKind::Gpu, true, 0, true, false, false},
        {MetricKind::Network, true, 0, true, true, false},
        {MetricKind::Battery, true, 0, true, true, false},
        {MetricKind::Storage, false, 0, true, true, false},
        {MetricKind::Power, true, 0, true, false, false},
    };
}

JsonValue TaskbarConfig::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("enabled", enabled);
    v.Set("integrationMode", static_cast<int>(integrationMode));
    v.Set("position", static_cast<int>(position));
    v.Set("layout", static_cast<int>(layout));
    JsonValue mods = JsonValue::MakeArray();
    for (const auto& m : modules) mods.Push(m.ToJson());
    v.Set("modules", std::move(mods));
    v.Set("spacingPx", spacingPx);
    v.Set("paddingPx", paddingPx);
    v.Set("heightOverridePx", heightOverridePx);
    v.Set("showIcons", showIcons);
    v.Set("showLabels", showLabels);
    v.Set("showMiniGraph", showMiniGraph);
    v.Set("separator", static_cast<int>(separator));
    v.Set("alignment", static_cast<int>(alignment));
    v.Set("surfaceStyle", static_cast<int>(surfaceStyle));
    v.Set("colorMode", static_cast<int>(colorMode));
    v.Set("graphStyle", static_cast<int>(graphStyle));
    v.Set("targetMonitorIndex", targetMonitorIndex);
    v.Set("offsetXPx", offsetXPx);
    v.Set("offsetYPx", offsetYPx);
    v.Set("hideInFullscreen", hideInFullscreen);
    return v;
}

TaskbarConfig TaskbarConfig::FromJson(const JsonValue& v) {
    TaskbarConfig tc;
    if (!v.IsObject()) return tc;
    if (v.Has("enabled")) tc.enabled = v.Get("enabled").AsBool(true);
    if (v.Has("integrationMode")) tc.integrationMode = static_cast<TaskbarIntegrationMode>(std::clamp(v.Get("integrationMode").AsInt(0), 0, 2));
    if (v.Has("position")) tc.position = static_cast<TaskbarPosition>(std::clamp(v.Get("position").AsInt(0), 0, 2));
    if (v.Has("layout")) tc.layout = static_cast<TaskbarLayoutType>(std::clamp(v.Get("layout").AsInt(2), 0, 10));

    if (v.Get("modules").IsArray() && !v.Get("modules").AsArray().empty()) {
        tc.modules.clear();
        std::array<bool, static_cast<size_t>(MetricKind::Count)> seen{};
        for (const auto& item : v.Get("modules").AsArray()) {
            auto mod = TaskbarModuleConfig::FromJson(item);
            size_t idx = static_cast<size_t>(mod.kind);
            if (idx < seen.size() && !seen[idx]) {
                seen[idx] = true;
                tc.modules.push_back(mod);
            }
        }
        // Ensure any missing metric kinds are appended
        for (size_t i = 0; i < seen.size(); ++i) {
            if (!seen[i]) {
                TaskbarModuleConfig extra;
                extra.kind = static_cast<MetricKind>(i);
                extra.enabled = (i != static_cast<size_t>(MetricKind::Storage));
                extra.showSecondary = (i != static_cast<size_t>(MetricKind::Power) &&
                                       i != static_cast<size_t>(MetricKind::Cpu) &&
                                       i != static_cast<size_t>(MetricKind::Gpu));
                tc.modules.push_back(extra);
            }
        }
    }

    if (v.Has("spacingPx")) tc.spacingPx = std::clamp(v.Get("spacingPx").AsInt(8), 0, 40);
    if (v.Has("paddingPx")) tc.paddingPx = std::clamp(v.Get("paddingPx").AsInt(8), 2, 32);
    if (v.Has("heightOverridePx")) tc.heightOverridePx = std::clamp(v.Get("heightOverridePx").AsInt(0), 0, 80);
    if (v.Has("showIcons")) tc.showIcons = v.Get("showIcons").AsBool(true);
    if (v.Has("showLabels")) tc.showLabels = v.Get("showLabels").AsBool(true);
    if (v.Has("showMiniGraph")) tc.showMiniGraph = v.Get("showMiniGraph").AsBool(false);
    if (v.Has("separator")) tc.separator = static_cast<TaskbarSeparatorStyle>(std::clamp(v.Get("separator").AsInt(3), 0, 3));
    if (v.Has("alignment")) tc.alignment = static_cast<TaskbarAlignment>(std::clamp(v.Get("alignment").AsInt(1), 0, 2));
    if (v.Has("surfaceStyle")) tc.surfaceStyle = static_cast<TaskbarSurfaceStyle>(std::clamp(v.Get("surfaceStyle").AsInt(0), 0, 3));
    if (v.Has("colorMode")) tc.colorMode = static_cast<TaskbarColorMode>(std::clamp(v.Get("colorMode").AsInt(0), 0, 3));
    if (v.Has("graphStyle")) tc.graphStyle = static_cast<TaskbarGraphStyle>(std::clamp(v.Get("graphStyle").AsInt(6), 0, 6));
    if (v.Has("targetMonitorIndex")) tc.targetMonitorIndex = std::clamp(v.Get("targetMonitorIndex").AsInt(0), 0, 15);
    if (v.Has("offsetXPx")) tc.offsetXPx = std::clamp(v.Get("offsetXPx").AsInt(0), -400, 400);
    if (v.Has("offsetYPx")) tc.offsetYPx = std::clamp(v.Get("offsetYPx").AsInt(0), -60, 60);
    if (v.Has("hideInFullscreen")) tc.hideInFullscreen = v.Get("hideInFullscreen").AsBool(true);
    return tc;
}

JsonValue FloatingConfig::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("enabled", enabled);
    v.Set("alwaysOnTop", alwaysOnTop);
    v.Set("syncWithTaskbar", syncWithTaskbar);
    v.Set("themeId", themeId);
    v.Set("opacity", static_cast<double>(opacity));
    v.Set("compactMode", compactMode);
    v.Set("showGraphs", showGraphs);
    v.Set("showIcons", showIcons);
    v.Set("showLabels", showLabels);
    v.Set("layout", static_cast<int>(layout));
    v.Set("posX", posX);
    v.Set("posY", posY);
    v.Set("widthPx", widthPx);
    v.Set("heightPx", heightPx);
    v.Set("rememberPosition", rememberPosition);
    v.Set("clickThrough", clickThrough);
    JsonValue mods = JsonValue::MakeArray();
    for (bool b : moduleEnabled) mods.Push(b);
    v.Set("moduleEnabled", std::move(mods));
    return v;
}

FloatingConfig FloatingConfig::FromJson(const JsonValue& v) {
    FloatingConfig f;
    if (!v.IsObject()) return f;
    if (v.Has("enabled")) f.enabled = v.Get("enabled").AsBool(false);
    if (v.Has("alwaysOnTop")) f.alwaysOnTop = v.Get("alwaysOnTop").AsBool(true);
    if (v.Has("syncWithTaskbar")) f.syncWithTaskbar = v.Get("syncWithTaskbar").AsBool(true);
    if (v.Has("themeId")) f.themeId = v.Get("themeId").AsString("midnight");
    if (v.Has("opacity")) f.opacity = std::clamp(static_cast<float>(v.Get("opacity").AsDouble(0.92)), 0.25f, 1.0f);
    if (v.Has("compactMode")) f.compactMode = v.Get("compactMode").AsBool(false);
    if (v.Has("showGraphs")) f.showGraphs = v.Get("showGraphs").AsBool(true);
    if (v.Has("showIcons")) f.showIcons = v.Get("showIcons").AsBool(true);
    if (v.Has("showLabels")) f.showLabels = v.Get("showLabels").AsBool(true);
    if (v.Has("layout")) f.layout = static_cast<TaskbarLayoutType>(std::clamp(v.Get("layout").AsInt(2), 0, 10));
    if (v.Has("posX")) f.posX = v.Get("posX").AsInt(48);
    if (v.Has("posY")) f.posY = v.Get("posY").AsInt(48);
    if (v.Has("widthPx")) f.widthPx = std::clamp(v.Get("widthPx").AsInt(300), 180, 900);
    if (v.Has("heightPx")) f.heightPx = std::clamp(v.Get("heightPx").AsInt(210), 90, 700);
    if (v.Has("rememberPosition")) f.rememberPosition = v.Get("rememberPosition").AsBool(true);
    if (v.Has("clickThrough")) f.clickThrough = v.Get("clickThrough").AsBool(false);
    const auto& mods = v.Get("moduleEnabled");
    if (mods.IsArray()) {
        for (size_t i = 0; i < std::min(f.moduleEnabled.size(), mods.AsArray().size()); ++i) {
            f.moduleEnabled[i] = mods.AsArray()[i].AsBool(true);
        }
    }
    return f;
}

JsonValue GeneralConfig::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("startWithWindows", startWithWindows);
    v.Set("startMinimized", startMinimized);
    v.Set("minimizeToTray", minimizeToTray);
    v.Set("checkUpdates", checkUpdates);
    v.Set("updateChannel", updateChannel);
    v.Set("skippedUpdateTag", skippedUpdateTag);
    v.Set("rememberLastPage", rememberLastPage);
    v.Set("lastPage", lastPage);
    v.Set("cleanTempOnStart", cleanTempOnStart);
    v.Set("keepAwake", keepAwake);
    v.Set("dailySummary", dailySummary);
    v.Set("dailySummaryHour", dailySummaryHour);
    v.Set("language", language);
    v.Set("firstLaunchCompleted", firstLaunchCompleted);
    v.Set("sidebarCollapsed", sidebarCollapsed);
    v.Set("globalHotkeys", globalHotkeys);
    return v;
}

GeneralConfig GeneralConfig::FromJson(const JsonValue& v) {
    GeneralConfig g;
    if (!v.IsObject()) return g;
    if (v.Has("startWithWindows")) g.startWithWindows = v.Get("startWithWindows").AsBool(false);
    if (v.Has("startMinimized")) g.startMinimized = v.Get("startMinimized").AsBool(false);
    if (v.Has("minimizeToTray")) g.minimizeToTray = v.Get("minimizeToTray").AsBool(true);
    if (v.Has("checkUpdates")) g.checkUpdates = v.Get("checkUpdates").AsBool(false);
    if (v.Has("updateChannel")) g.updateChannel = std::clamp(v.Get("updateChannel").AsInt(0), 0, 1);
    if (v.Has("skippedUpdateTag")) g.skippedUpdateTag = v.Get("skippedUpdateTag").AsString("");
    if (v.Has("rememberLastPage")) g.rememberLastPage = v.Get("rememberLastPage").AsBool(false);
    if (v.Has("lastPage")) g.lastPage = std::clamp(v.Get("lastPage").AsInt(0), 0, 14);
    if (v.Has("cleanTempOnStart")) g.cleanTempOnStart = v.Get("cleanTempOnStart").AsBool(false);
    if (v.Has("keepAwake")) g.keepAwake = v.Get("keepAwake").AsBool(false);
    if (v.Has("dailySummary")) g.dailySummary = v.Get("dailySummary").AsBool(false);
    if (v.Has("dailySummaryHour")) g.dailySummaryHour = std::clamp(v.Get("dailySummaryHour").AsInt(20), 0, 23);
    if (v.Has("language")) g.language = v.Get("language").AsString("en-US");
    if (v.Has("firstLaunchCompleted")) g.firstLaunchCompleted = v.Get("firstLaunchCompleted").AsBool(false);
    if (v.Has("sidebarCollapsed")) g.sidebarCollapsed = v.Get("sidebarCollapsed").AsBool(false);
    if (v.Has("globalHotkeys")) g.globalHotkeys = v.Get("globalHotkeys").AsBool(true);
    return g;
}

JsonValue ThemeConfig::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("appearanceMode", static_cast<int>(appearanceMode));
    v.Set("activeThemeId", activeThemeId);
    v.Set("lightThemeId", lightThemeId);
    v.Set("darkThemeId", darkThemeId);
    v.Set("scheduleLightHour", scheduleLightHour);
    v.Set("scheduleDarkHour", scheduleDarkHour);
    return v;
}

ThemeConfig ThemeConfig::FromJson(const JsonValue& v) {
    ThemeConfig t;
    if (!v.IsObject()) return t;
    if (v.Has("appearanceMode")) t.appearanceMode = static_cast<ThemeAppearanceMode>(std::clamp(v.Get("appearanceMode").AsInt(0), 0, 2));
    if (v.Has("activeThemeId")) t.activeThemeId = v.Get("activeThemeId").AsString("midnight");
    if (v.Has("lightThemeId")) t.lightThemeId = v.Get("lightThemeId").AsString("pure_white");
    if (v.Has("darkThemeId")) t.darkThemeId = v.Get("darkThemeId").AsString("midnight");
    if (v.Has("scheduleLightHour")) t.scheduleLightHour = std::clamp(v.Get("scheduleLightHour").AsInt(7), 0, 23);
    if (v.Has("scheduleDarkHour")) t.scheduleDarkHour = std::clamp(v.Get("scheduleDarkHour").AsInt(19), 0, 23);
    return t;
}

JsonValue AlertConfig::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("enabled", enabled);
    v.Set("cpuThresholdPct", cpuThresholdPct);
    v.Set("ramThresholdPct", ramThresholdPct);
    v.Set("tempThresholdC", tempThresholdC);
    v.Set("batteryLowPct", batteryLowPct);
    v.Set("sustainSeconds", sustainSeconds);
    v.Set("trayNotifications", trayNotifications);
    v.Set("taskbarFlash", taskbarFlash);
    v.Set("quietHours", quietHours);
    v.Set("quietStartHour", quietStartHour);
    v.Set("quietEndHour", quietEndHour);
    v.Set("alertCpu", alertCpu);
    v.Set("alertRam", alertRam);
    v.Set("alertTemp", alertTemp);
    v.Set("alertBattery", alertBattery);
    v.Set("alertDisk", alertDisk);
    v.Set("diskLowPct", diskLowPct);
    v.Set("soundAlerts", soundAlerts);
    return v;
}

AlertConfig AlertConfig::FromJson(const JsonValue& v) {
    AlertConfig a;
    if (!v.IsObject()) return a;
    if (v.Has("enabled")) a.enabled = v.Get("enabled").AsBool(false);
    if (v.Has("cpuThresholdPct")) a.cpuThresholdPct = std::clamp(v.Get("cpuThresholdPct").AsInt(90), 50, 99);
    if (v.Has("ramThresholdPct")) a.ramThresholdPct = std::clamp(v.Get("ramThresholdPct").AsInt(90), 50, 99);
    if (v.Has("tempThresholdC")) a.tempThresholdC = std::clamp(v.Get("tempThresholdC").AsInt(85), 55, 105);
    if (v.Has("batteryLowPct")) a.batteryLowPct = std::clamp(v.Get("batteryLowPct").AsInt(20), 5, 50);
    if (v.Has("sustainSeconds")) a.sustainSeconds = std::clamp(v.Get("sustainSeconds").AsInt(5), 1, 60);
    if (v.Has("trayNotifications")) a.trayNotifications = v.Get("trayNotifications").AsBool(true);
    if (v.Has("taskbarFlash")) a.taskbarFlash = v.Get("taskbarFlash").AsBool(true);
    if (v.Has("quietHours")) a.quietHours = v.Get("quietHours").AsBool(false);
    if (v.Has("quietStartHour")) a.quietStartHour = std::clamp(v.Get("quietStartHour").AsInt(23), 0, 23);
    if (v.Has("quietEndHour")) a.quietEndHour = std::clamp(v.Get("quietEndHour").AsInt(7), 0, 23);
    if (v.Has("alertCpu")) a.alertCpu = v.Get("alertCpu").AsBool(true);
    if (v.Has("alertRam")) a.alertRam = v.Get("alertRam").AsBool(true);
    if (v.Has("alertTemp")) a.alertTemp = v.Get("alertTemp").AsBool(true);
    if (v.Has("alertBattery")) a.alertBattery = v.Get("alertBattery").AsBool(true);
    if (v.Has("alertDisk")) a.alertDisk = v.Get("alertDisk").AsBool(true);
    if (v.Has("diskLowPct")) a.diskLowPct = std::clamp(v.Get("diskLowPct").AsInt(10), 1, 50);
    if (v.Has("soundAlerts")) a.soundAlerts = v.Get("soundAlerts").AsBool(true);
    return a;
}

bool IsQuietHour(int hour, int startHour, int endHour) {
    if (hour < 0 || hour > 23) return false;
    const int start = std::clamp(startHour, 0, 23);
    const int end = std::clamp(endHour, 0, 23);
    if (start == end) return false;
    if (start < end) return hour >= start && hour < end;
    return hour >= start || hour < end;
}

JsonValue AdvancedConfig::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("logLevel", logLevel);
    v.Set("historyRetentionDays", historyRetentionDays);
    return v;
}

AdvancedConfig AdvancedConfig::FromJson(const JsonValue& v) {
    AdvancedConfig a;
    if (!v.IsObject()) return a;
    if (v.Has("logLevel")) a.logLevel = std::clamp(v.Get("logLevel").AsInt(1), 0, 3);
    if (v.Has("historyRetentionDays")) a.historyRetentionDays = std::clamp(v.Get("historyRetentionDays").AsInt(30), 1, 365);
    return a;
}

AppConfig AppConfig::MakeDefault() {
    return AppConfig{};
}

JsonValue AppConfig::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("activeProfileId", activeProfileId);
    v.Set("general", general.ToJson());
    v.Set("taskbar", taskbar.ToJson());
    v.Set("theme", theme.ToJson());
    v.Set("typography", typography.ToJson());
    v.Set("hover", hover.ToJson());
    v.Set("tooltip", tooltip.ToJson());
    v.Set("animations", animations.ToJson());
    v.Set("graphs", graphs.ToJson());
    v.Set("floating", floating.ToJson());

    JsonValue mon = JsonValue::MakeObject();
    mon.Set("refreshIntervalMs", monitoring.refreshIntervalMs);
    mon.Set("lowEndMode", monitoring.lowEndMode);
    mon.Set("enableCpu", monitoring.enableCpu);
    mon.Set("enableRam", monitoring.enableRam);
    mon.Set("enableGpu", monitoring.enableGpu);
    mon.Set("enableNetwork", monitoring.enableNetwork);
    mon.Set("enableStorage", monitoring.enableStorage);
    mon.Set("enableBattery", monitoring.enableBattery);
    mon.Set("enableProcesses", monitoring.enableProcesses);
    mon.Set("enablePower", monitoring.enablePower);
    mon.Set("selectedNetworkAdapterId", monitoring.selectedNetworkAdapterId);
    v.Set("monitoring", std::move(mon));

    v.Set("alerts", alerts.ToJson());
    v.Set("advanced", advanced.ToJson());
    return v;
}

AppConfig AppConfig::FromJson(const JsonValue& v) {
    AppConfig c;
    if (!v.IsObject()) return c;
    if (v.Has("activeProfileId")) c.activeProfileId = v.Get("activeProfileId").AsString("standard");
    if (v.Has("general")) c.general = GeneralConfig::FromJson(v.Get("general"));
    if (v.Has("taskbar")) c.taskbar = TaskbarConfig::FromJson(v.Get("taskbar"));
    if (v.Has("theme")) c.theme = ThemeConfig::FromJson(v.Get("theme"));
    if (v.Has("typography")) c.typography = TypographyConfig::FromJson(v.Get("typography"));
    if (v.Has("hover")) c.hover = HoverInteractionConfig::FromJson(v.Get("hover"));
    if (v.Has("tooltip")) c.tooltip = TooltipConfig::FromJson(v.Get("tooltip"));
    if (v.Has("animations")) c.animations = AnimationConfig::FromJson(v.Get("animations"));
    if (v.Has("graphs")) c.graphs = GraphRenderConfig::FromJson(v.Get("graphs"));
    if (v.Has("floating")) c.floating = FloatingConfig::FromJson(v.Get("floating"));

    const auto& mon = v.Get("monitoring");
    if (mon.IsObject()) {
        if (mon.Has("refreshIntervalMs")) c.monitoring.refreshIntervalMs = std::clamp(mon.Get("refreshIntervalMs").AsInt(1000), 250, 10000);
        if (mon.Has("lowEndMode")) c.monitoring.lowEndMode = mon.Get("lowEndMode").AsBool(false);
        if (mon.Has("enableCpu")) c.monitoring.enableCpu = mon.Get("enableCpu").AsBool(true);
        if (mon.Has("enableRam")) c.monitoring.enableRam = mon.Get("enableRam").AsBool(true);
        if (mon.Has("enableGpu")) c.monitoring.enableGpu = mon.Get("enableGpu").AsBool(true);
        if (mon.Has("enableNetwork")) c.monitoring.enableNetwork = mon.Get("enableNetwork").AsBool(true);
        if (mon.Has("enableStorage")) c.monitoring.enableStorage = mon.Get("enableStorage").AsBool(true);
        if (mon.Has("enableBattery")) c.monitoring.enableBattery = mon.Get("enableBattery").AsBool(true);
        if (mon.Has("enableProcesses")) c.monitoring.enableProcesses = mon.Get("enableProcesses").AsBool(true);
        if (mon.Has("enablePower")) c.monitoring.enablePower = mon.Get("enablePower").AsBool(true);
        if (mon.Has("selectedNetworkAdapterId")) c.monitoring.selectedNetworkAdapterId = mon.Get("selectedNetworkAdapterId").AsString("auto");
    }

    if (v.Has("alerts")) c.alerts = AlertConfig::FromJson(v.Get("alerts"));
    if (v.Has("advanced")) c.advanced = AdvancedConfig::FromJson(v.Get("advanced"));
    return c;
}

bool AppConfig::SaveToFile(const std::filesystem::path& path) const {
    return WriteTextFileUtf8Atomic(path, ToJson().Dump(2));
}

AppConfig AppConfig::LoadFromFile(const std::filesystem::path& path) {
    auto txt = ReadTextFileUtf8(path);
    if (!txt) return AppConfig::MakeDefault();
    auto parsed = JsonValue::Parse(*txt);
    if (!parsed) return AppConfig::MakeDefault();
    return AppConfig::FromJson(*parsed);
}

} // namespace byteon
