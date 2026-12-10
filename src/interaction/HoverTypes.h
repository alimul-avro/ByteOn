#pragma once

#include "../core/Json.h"
#include "../core/Types.h"
#include "../theme/ThemeTypes.h"
#include <array>
#include <cstdint>
#include <string>

namespace byteon {

enum class HoverEffectType : uint8_t {
    SubtleBackground = 0,
    AccentUnderline = 1,
    BorderHighlight = 2,
    SoftGlow = 3,
    TextColorTransition = 4,
    IconColorTransition = 5,
    OpacityTransition = 6,
    RoundedBackground = 7,
    MinimalHover = 8,
    None = 9
};

inline const char* HoverEffectName(HoverEffectType t) {
    switch (t) {
    case HoverEffectType::SubtleBackground: return "Subtle Background";
    case HoverEffectType::AccentUnderline: return "Accent Underline";
    case HoverEffectType::BorderHighlight: return "Border Highlight";
    case HoverEffectType::SoftGlow: return "Soft Glow";
    case HoverEffectType::TextColorTransition: return "Text Color Transition";
    case HoverEffectType::IconColorTransition: return "Icon Color Transition";
    case HoverEffectType::OpacityTransition: return "Opacity Transition";
    case HoverEffectType::RoundedBackground: return "Rounded Background";
    case HoverEffectType::MinimalHover: return "Minimal Hover";
    case HoverEffectType::None: return "None";
    default: return "Rounded Background";
    }
}

enum class ModuleClickAction : uint8_t {
    OpenDetails = 0,
    ToggleFloating = 1,
    OpenSettings = 2,
    OpenTaskManager = 3,
    SwitchNextProfile = 4,
    None = 5
};

struct AnimationConfig {
    bool enabled = true;
    int hoverDurationMs = 140;
    int tooltipFadeInMs = 150;
    int tooltipFadeOutMs = 120;
    int themeTransitionMs = 200;
    bool graphAnimation = true;
    bool valueTransition = true;
    bool panelTransition = true;
    bool respectReducedMotion = true;

    JsonValue ToJson() const;
    static AnimationConfig FromJson(const JsonValue& v);
};

struct TooltipConfig {
    bool enabled = true;
    bool followTheme = true;
    ColorRGBA customBg{15, 23, 42, 245};
    ColorRGBA customText{248, 250, 252, 255};
    float opacity = 0.96f;
    int delayMs = 280;
    int maxWidthPx = 320;
    float fontScale = 1.0f;
    bool anchorAboveTaskbar = true;

    JsonValue ToJson() const;
    static TooltipConfig FromJson(const JsonValue& v);
};

struct HoverInteractionConfig {
    HoverEffectType globalHover = HoverEffectType::RoundedBackground;
    bool overrideHoverColor = false;
    ColorRGBA customHoverColor{56, 189, 248, 255};
    std::array<bool, static_cast<size_t>(MetricKind::Count)> perModuleCustomHover{};
    std::array<HoverEffectType, static_cast<size_t>(MetricKind::Count)> perModuleHover{
        HoverEffectType::RoundedBackground,
        HoverEffectType::RoundedBackground,
        HoverEffectType::RoundedBackground,
        HoverEffectType::RoundedBackground,
        HoverEffectType::RoundedBackground,
        HoverEffectType::RoundedBackground,
        HoverEffectType::RoundedBackground
    };
    ModuleClickAction singleClick = ModuleClickAction::OpenDetails;
    ModuleClickAction doubleClick = ModuleClickAction::ToggleFloating;
    ModuleClickAction middleClick = ModuleClickAction::OpenTaskManager;

    HoverEffectType ResolveFor(MetricKind k) const {
        size_t idx = static_cast<size_t>(k);
        if (idx < perModuleCustomHover.size() && perModuleCustomHover[idx]) {
            return perModuleHover[idx];
        }
        return globalHover;
    }

    JsonValue ToJson() const;
    static HoverInteractionConfig FromJson(const JsonValue& v);
};

} // namespace byteon
