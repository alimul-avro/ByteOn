#pragma once

#include "HoverTypes.h"
#include <d2d1_1.h>
#include <array>
#include <optional>

namespace byteon {

class HoverEngine {
public:
    void SetHovered(std::optional<MetricKind> metric);
    std::optional<MetricKind> GetHovered() const { return hovered_; }

    // Returns true if any hover progress is still animating.
    bool Step(float dtSeconds, const AnimationConfig& animCfg);

    float ProgressFor(MetricKind k) const;

    void DrawHoverBackground(
        ID2D1RenderTarget* rt,
        const D2D1_RECT_F& rect,
        MetricKind metric,
        HoverEffectType effect,
        float progress,
        const ThemeDefinition& theme,
        const HoverInteractionConfig& cfg) const;

    ColorRGBA ModulateTextColor(
        ColorRGBA base,
        HoverEffectType effect,
        float progress,
        const ThemeDefinition& theme,
        const HoverInteractionConfig& cfg) const;

    ColorRGBA ModulateIconColor(
        ColorRGBA base,
        HoverEffectType effect,
        float progress,
        const ThemeDefinition& theme,
        const HoverInteractionConfig& cfg) const;

    float ModulateItemOpacity(HoverEffectType effect, float progress) const;

private:
    std::optional<MetricKind> hovered_;
    std::array<float, static_cast<size_t>(MetricKind::Count)> progress_{};
};

} // namespace byteon
