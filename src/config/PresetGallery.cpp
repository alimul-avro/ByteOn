#include "PresetGallery.h"

namespace byteon {

const std::vector<VisualPreset>& PresetGallery::GetPresets() {
    static const std::vector<VisualPreset> presets = {
        {
            "minimal_blue",
            "Minimal Blue",
            "Clean white background, electric blue accent, Segoe UI, subtle hover",
            "pure_white",
            TaskbarLayoutType::Compact,
            L"Segoe UI",
            HoverEffectType::SubtleBackground,
            true,
            false,
            1000
        },
        {
            "midnight",
            "Midnight",
            "Deep navy graphite, crisp blue highlights, compact tabular typography",
            "midnight",
            TaskbarLayoutType::Standard,
            L"Segoe UI Variable Text",
            HoverEffectType::RoundedBackground,
            true,
            true,
            1000
        },
        {
            "cyber",
            "Cyber",
            "Dark interface, vibrant cyan telemetry accents, soft glow hover & graphs",
            "cyber_cyan",
            TaskbarLayoutType::IconValueGraph,
            L"Cascadia Code",
            HoverEffectType::SoftGlow,
            true,
            true,
            750
        },
        {
            "professional",
            "Professional",
            "Balanced neutral slate, restrained colors, minimal animations",
            "professional",
            TaskbarLayoutType::Standard,
            L"Segoe UI Variable Text",
            HoverEffectType::BorderHighlight,
            false,
            false,
            1000
        },
        {
            "amoled",
            "AMOLED",
            "True black surface, maximum contrast text, sharp cyan underline",
            "amoled_black",
            TaskbarLayoutType::Compact,
            L"Segoe UI",
            HoverEffectType::AccentUnderline,
            true,
            true,
            1000
        },
        {
            "frost",
            "Frost",
            "Soft light translucent surfaces, muted sky-blue indicators",
            "frost",
            TaskbarLayoutType::Standard,
            L"Segoe UI Variable Text",
            HoverEffectType::RoundedBackground,
            true,
            false,
            1000
        },
        {
            "terminal",
            "Terminal",
            "Monospaced Cascadia typography with classic phosphor green telemetry",
            "retro_terminal",
            TaskbarLayoutType::TextOnly,
            L"Consolas",
            HoverEffectType::BorderHighlight,
            false,
            true,
            1000
        },
        {
            "battery_saver",
            "Battery Saver",
            "Reduced animations, 2s refresh interval, compact power-conscious layout",
            "battery_saver",
            TaskbarLayoutType::Minimal,
            L"Segoe UI",
            HoverEffectType::MinimalHover,
            false,
            false,
            2000
        }
    };
    return presets;
}

bool PresetGallery::ApplyPreset(const std::string& presetId, AppConfig& cfg) {
    for (const auto& p : GetPresets()) {
        if (p.id == presetId) {
            cfg.theme.appearanceMode = ThemeAppearanceMode::Manual;
            cfg.theme.activeThemeId = p.themeId;
            cfg.taskbar.layout = p.layout;
            cfg.taskbar.showMiniGraph = p.showMiniGraph;
            if (p.id == "cyber") {
                cfg.taskbar.surfaceStyle = TaskbarSurfaceStyle::FrostedPill;
                cfg.taskbar.colorMode = TaskbarColorMode::MetricColored;
                cfg.taskbar.graphStyle = TaskbarGraphStyle::MiniBars;
            } else if (p.id == "amoled" || p.id == "terminal") {
                cfg.taskbar.surfaceStyle = TaskbarSurfaceStyle::SolidCard;
                cfg.taskbar.colorMode = (p.id == "terminal") ? TaskbarColorMode::ThemeForeground : TaskbarColorMode::MetricColored;
                cfg.taskbar.graphStyle = (p.id == "terminal") ? TaskbarGraphStyle::MiniBars : TaskbarGraphStyle::SparklineArea;
            } else if (p.id == "frost") {
                cfg.taskbar.surfaceStyle = TaskbarSurfaceStyle::FrostedPill;
                cfg.taskbar.colorMode = TaskbarColorMode::ThemeForeground;
                cfg.taskbar.graphStyle = TaskbarGraphStyle::InlineMeter;
            } else if (p.id == "battery_saver" || p.id == "minimal_blue") {
                cfg.taskbar.surfaceStyle = TaskbarSurfaceStyle::SeamlessBlend;
                cfg.taskbar.colorMode = (p.id == "battery_saver") ? TaskbarColorMode::ThresholdHeatmap : TaskbarColorMode::MetricColored;
                cfg.taskbar.graphStyle = TaskbarGraphStyle::None;
            } else {
                cfg.taskbar.surfaceStyle = TaskbarSurfaceStyle::SeamlessBlend;
                cfg.taskbar.colorMode = TaskbarColorMode::MetricColored;
                cfg.taskbar.graphStyle = TaskbarGraphStyle::InlineMeter;
            }
            cfg.taskbar.showIcons = (p.layout != TaskbarLayoutType::TextOnly);
            cfg.taskbar.showLabels = (p.layout != TaskbarLayoutType::IconOnly && p.layout != TaskbarLayoutType::IconPercent);
            cfg.typography.global.family = p.fontFamily;
            cfg.hover.globalHover = p.hoverEffect;
            cfg.animations.enabled = p.animationsEnabled;
            cfg.monitoring.refreshIntervalMs = p.refreshMs;
            return true;
        }
    }
    return false;
}

} // namespace byteon
