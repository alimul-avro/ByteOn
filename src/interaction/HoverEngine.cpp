#include "HoverEngine.h"
#include "../core/WinUtils.h"
#include "../graphics/D2DContext.h"
#include <wrl/client.h>
#include <algorithm>

namespace byteon {

JsonValue AnimationConfig::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("enabled", enabled);
    v.Set("hoverDurationMs", hoverDurationMs);
    v.Set("tooltipFadeInMs", tooltipFadeInMs);
    v.Set("tooltipFadeOutMs", tooltipFadeOutMs);
    v.Set("themeTransitionMs", themeTransitionMs);
    v.Set("graphAnimation", graphAnimation);
    v.Set("valueTransition", valueTransition);
    v.Set("panelTransition", panelTransition);
    v.Set("respectReducedMotion", respectReducedMotion);
    return v;
}

AnimationConfig AnimationConfig::FromJson(const JsonValue& v) {
    AnimationConfig a;
    if (!v.IsObject()) return a;
    if (v.Has("enabled")) a.enabled = v.Get("enabled").AsBool(true);
    if (v.Has("hoverDurationMs")) a.hoverDurationMs = std::clamp(v.Get("hoverDurationMs").AsInt(140), 0, 1000);
    if (v.Has("tooltipFadeInMs")) a.tooltipFadeInMs = std::clamp(v.Get("tooltipFadeInMs").AsInt(150), 0, 1000);
    if (v.Has("tooltipFadeOutMs")) a.tooltipFadeOutMs = std::clamp(v.Get("tooltipFadeOutMs").AsInt(120), 0, 1000);
    if (v.Has("themeTransitionMs")) a.themeTransitionMs = std::clamp(v.Get("themeTransitionMs").AsInt(200), 0, 1000);
    if (v.Has("graphAnimation")) a.graphAnimation = v.Get("graphAnimation").AsBool(true);
    if (v.Has("valueTransition")) a.valueTransition = v.Get("valueTransition").AsBool(true);
    if (v.Has("panelTransition")) a.panelTransition = v.Get("panelTransition").AsBool(true);
    if (v.Has("respectReducedMotion")) a.respectReducedMotion = v.Get("respectReducedMotion").AsBool(true);
    return a;
}

JsonValue TooltipConfig::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("enabled", enabled);
    v.Set("followTheme", followTheme);
    v.Set("customBg", customBg.ToHex(true));
    v.Set("customText", customText.ToHex(true));
    v.Set("opacity", static_cast<double>(opacity));
    v.Set("delayMs", delayMs);
    v.Set("maxWidthPx", maxWidthPx);
    v.Set("fontScale", static_cast<double>(fontScale));
    v.Set("anchorAboveTaskbar", anchorAboveTaskbar);
    return v;
}

TooltipConfig TooltipConfig::FromJson(const JsonValue& v) {
    TooltipConfig t;
    if (!v.IsObject()) return t;
    if (v.Has("enabled")) t.enabled = v.Get("enabled").AsBool(true);
    if (v.Has("followTheme")) t.followTheme = v.Get("followTheme").AsBool(true);
    if (v.Has("customBg")) t.customBg = ColorRGBA::FromHex(v.Get("customBg").AsString(), t.customBg);
    if (v.Has("customText")) t.customText = ColorRGBA::FromHex(v.Get("customText").AsString(), t.customText);
    if (v.Has("opacity")) t.opacity = std::clamp(static_cast<float>(v.Get("opacity").AsDouble(0.96)), 0.30f, 1.0f);
    if (v.Has("delayMs")) t.delayMs = std::clamp(v.Get("delayMs").AsInt(280), 0, 2000);
    if (v.Has("maxWidthPx")) t.maxWidthPx = std::clamp(v.Get("maxWidthPx").AsInt(320), 220, 600);
    if (v.Has("fontScale")) t.fontScale = std::clamp(static_cast<float>(v.Get("fontScale").AsDouble(1.0)), 0.75f, 1.50f);
    if (v.Has("anchorAboveTaskbar")) t.anchorAboveTaskbar = v.Get("anchorAboveTaskbar").AsBool(true);
    return t;
}

JsonValue HoverInteractionConfig::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("globalHover", static_cast<int>(globalHover));
    v.Set("overrideHoverColor", overrideHoverColor);
    v.Set("customHoverColor", customHoverColor.ToHex(true));
    JsonValue customFlags = JsonValue::MakeArray();
    JsonValue styles = JsonValue::MakeArray();
    for (size_t i = 0; i < perModuleHover.size(); ++i) {
        customFlags.Push(perModuleCustomHover[i]);
        styles.Push(static_cast<int>(perModuleHover[i]));
    }
    v.Set("perModuleCustomHover", std::move(customFlags));
    v.Set("perModuleHover", std::move(styles));
    v.Set("singleClick", static_cast<int>(singleClick));
    v.Set("doubleClick", static_cast<int>(doubleClick));
    v.Set("middleClick", static_cast<int>(middleClick));
    return v;
}

HoverInteractionConfig HoverInteractionConfig::FromJson(const JsonValue& v) {
    HoverInteractionConfig c;
    if (!v.IsObject()) return c;
    if (v.Has("globalHover")) c.globalHover = static_cast<HoverEffectType>(std::clamp(v.Get("globalHover").AsInt(7), 0, 9));
    if (v.Has("overrideHoverColor")) c.overrideHoverColor = v.Get("overrideHoverColor").AsBool(false);
    if (v.Has("customHoverColor")) c.customHoverColor = ColorRGBA::FromHex(v.Get("customHoverColor").AsString(), c.customHoverColor);
    const auto& fl = v.Get("perModuleCustomHover");
    const auto& st = v.Get("perModuleHover");
    if (fl.IsArray()) {
        for (size_t i = 0; i < std::min(c.perModuleCustomHover.size(), fl.AsArray().size()); ++i) {
            c.perModuleCustomHover[i] = fl.AsArray()[i].AsBool(false);
        }
    }
    if (st.IsArray()) {
        for (size_t i = 0; i < std::min(c.perModuleHover.size(), st.AsArray().size()); ++i) {
            c.perModuleHover[i] = static_cast<HoverEffectType>(std::clamp(st.AsArray()[i].AsInt(7), 0, 9));
        }
    }
    if (v.Has("singleClick")) c.singleClick = static_cast<ModuleClickAction>(std::clamp(v.Get("singleClick").AsInt(0), 0, 5));
    if (v.Has("doubleClick")) c.doubleClick = static_cast<ModuleClickAction>(std::clamp(v.Get("doubleClick").AsInt(1), 0, 5));
    if (v.Has("middleClick")) c.middleClick = static_cast<ModuleClickAction>(std::clamp(v.Get("middleClick").AsInt(3), 0, 5));
    return c;
}

void HoverEngine::SetHovered(std::optional<MetricKind> metric) {
    hovered_ = metric;
}

bool HoverEngine::Step(float dtSeconds, const AnimationConfig& animCfg) {
    const bool animOn = animCfg.enabled && animCfg.hoverDurationMs > 0 &&
                        !(animCfg.respectReducedMotion && IsReducedMotionPreferred());
    const float rate = animOn ? (1000.0f / static_cast<float>(animCfg.hoverDurationMs)) : 1000.0f;

    bool activeAnim = false;
    for (size_t i = 0; i < progress_.size(); ++i) {
        const float target = (hovered_ && static_cast<size_t>(*hovered_) == i) ? 1.0f : 0.0f;
        float& p = progress_[i];
        if (!animOn) {
            p = target;
            continue;
        }
        if (p < target) {
            p = std::min(target, p + dtSeconds * rate);
            if (p < target) activeAnim = true;
        } else if (p > target) {
            p = std::max(target, p - dtSeconds * rate);
            if (p > target) activeAnim = true;
        }
    }
    return activeAnim;
}

float HoverEngine::ProgressFor(MetricKind k) const {
    size_t idx = static_cast<size_t>(k);
    return (idx < progress_.size()) ? progress_[idx] : 0.0f;
}

void HoverEngine::DrawHoverBackground(
    ID2D1RenderTarget* rt,
    const D2D1_RECT_F& rect,
    MetricKind /*metric*/,
    HoverEffectType effect,
    float progress,
    const ThemeDefinition& theme,
    const HoverInteractionConfig& cfg) const {
    if (!rt || progress <= 0.01f || effect == HoverEffectType::None) return;

    ColorRGBA hoverCol = cfg.overrideHoverColor ? cfg.customHoverColor : theme.palette.hover;
    ColorRGBA accentCol = cfg.overrideHoverColor ? cfg.customHoverColor : theme.palette.accent;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;

    switch (effect) {
    case HoverEffectType::SubtleBackground: {
        rt->CreateSolidColorBrush(ToD2D(hoverCol.WithOpacity(0.55f * progress)), &br);
        rt->FillRoundedRectangle(D2D1::RoundedRect(rect, 4.0f, 4.0f), br.Get());
        break;
    }
    case HoverEffectType::RoundedBackground: {
        const float r = std::max(4.0f, theme.style.cornerRadius);
        rt->CreateSolidColorBrush(ToD2D(hoverCol.WithOpacity(0.88f * progress)), &br);
        rt->FillRoundedRectangle(D2D1::RoundedRect(rect, r, r), br.Get());
        rt->CreateSolidColorBrush(ToD2D(theme.palette.border.WithOpacity(0.55f * progress)), &br);
        rt->DrawRoundedRectangle(D2D1::RoundedRect(rect, r, r), br.Get(), 1.0f);
        break;
    }
    case HoverEffectType::AccentUnderline: {
        rt->CreateSolidColorBrush(ToD2D(hoverCol.WithOpacity(0.35f * progress)), &br);
        rt->FillRoundedRectangle(D2D1::RoundedRect(rect, 4.0f, 4.0f), br.Get());
        const float w = rect.right - rect.left;
        const float cx = (rect.left + rect.right) * 0.5f;
        const float half = (w * 0.42f) * progress;
        rt->CreateSolidColorBrush(ToD2D(accentCol.WithOpacity(progress)), &br);
        rt->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(cx - half, rect.bottom - 2.5f, cx + half, rect.bottom - 0.5f), 1.0f, 1.0f),
            br.Get());
        break;
    }
    case HoverEffectType::BorderHighlight: {
        const float r = std::max(4.0f, theme.style.cornerRadius);
        rt->CreateSolidColorBrush(ToD2D(accentCol.WithOpacity(0.9f * progress)), &br);
        rt->DrawRoundedRectangle(D2D1::RoundedRect(rect, r, r), br.Get(), 1.5f);
        break;
    }
    case HoverEffectType::SoftGlow: {
        const float r = std::max(5.0f, theme.style.cornerRadius);
        rt->CreateSolidColorBrush(ToD2D(accentCol.WithOpacity(0.18f * progress)), &br);
        D2D1_RECT_F outer = D2D1::RectF(rect.left - 2.0f, rect.top - 2.0f, rect.right + 2.0f, rect.bottom + 2.0f);
        rt->FillRoundedRectangle(D2D1::RoundedRect(outer, r + 2.0f, r + 2.0f), br.Get());
        rt->CreateSolidColorBrush(ToD2D(accentCol.WithOpacity(0.28f * progress)), &br);
        rt->FillRoundedRectangle(D2D1::RoundedRect(rect, r, r), br.Get());
        rt->CreateSolidColorBrush(ToD2D(accentCol.WithOpacity(0.65f * progress)), &br);
        rt->DrawRoundedRectangle(D2D1::RoundedRect(rect, r, r), br.Get(), 1.0f);
        break;
    }
    case HoverEffectType::MinimalHover: {
        rt->CreateSolidColorBrush(ToD2D(hoverCol.WithOpacity(0.28f * progress)), &br);
        rt->FillRoundedRectangle(D2D1::RoundedRect(rect, 3.0f, 3.0f), br.Get());
        break;
    }
    default:
        break;
    }
}

ColorRGBA HoverEngine::ModulateTextColor(
    ColorRGBA base,
    HoverEffectType effect,
    float progress,
    const ThemeDefinition& theme,
    const HoverInteractionConfig& cfg) const {
    if (effect != HoverEffectType::TextColorTransition || progress <= 0.01f) return base;
    ColorRGBA target = cfg.overrideHoverColor ? cfg.customHoverColor : theme.palette.accentHover;
    return ColorRGBA::Lerp(base, target, progress);
}

ColorRGBA HoverEngine::ModulateIconColor(
    ColorRGBA base,
    HoverEffectType effect,
    float progress,
    const ThemeDefinition& theme,
    const HoverInteractionConfig& cfg) const {
    if (effect != HoverEffectType::IconColorTransition || progress <= 0.01f) return base;
    ColorRGBA target = cfg.overrideHoverColor ? cfg.customHoverColor : theme.palette.accent;
    return ColorRGBA::Lerp(base, target, progress);
}

float HoverEngine::ModulateItemOpacity(HoverEffectType effect, float progress) const {
    if (effect == HoverEffectType::OpacityTransition) {
        return 0.78f + 0.22f * progress;
    }
    return 1.0f;
}

} // namespace byteon
