#include "ThemeTypes.h"

#include <algorithm>
#include <cstdio>

namespace byteon {

namespace {
int HexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
} // namespace

ColorRGBA ColorRGBA::FromHex(const std::string& hex, ColorRGBA fallback) {
    std::string s = hex;
    if (!s.empty() && s[0] == '#') s.erase(s.begin());
    if (s.size() != 6 && s.size() != 8) return fallback;
    int vals[8]{};
    for (size_t i = 0; i < s.size(); ++i) {
        vals[i] = HexVal(s[i]);
        if (vals[i] < 0) return fallback;
    }
    uint8_t r = static_cast<uint8_t>((vals[0] << 4) | vals[1]);
    uint8_t g = static_cast<uint8_t>((vals[2] << 4) | vals[3]);
    uint8_t b = static_cast<uint8_t>((vals[4] << 4) | vals[5]);
    uint8_t a = (s.size() == 8) ? static_cast<uint8_t>((vals[6] << 4) | vals[7]) : 255;
    return ColorRGBA(r, g, b, a);
}

std::string ColorRGBA::ToHex(bool includeAlpha) const {
    char buf[12];
    if (includeAlpha || a != 255) {
        std::snprintf(buf, sizeof(buf), "#%02X%02X%02X%02X", r, g, b, a);
    } else {
        std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", r, g, b);
    }
    return buf;
}

ColorRGBA ColorRGBA::Lerp(ColorRGBA c1, ColorRGBA c2, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto mix = [t](uint8_t u1, uint8_t u2) -> uint8_t {
        return static_cast<uint8_t>(u1 + (static_cast<float>(u2) - static_cast<float>(u1)) * t + 0.5f);
    };
    return ColorRGBA(mix(c1.r, c2.r), mix(c1.g, c2.g), mix(c1.b, c2.b), mix(c1.a, c2.a));
}

ColorRGBA ColorRGBA::WithOpacity(float opacity) const {
    opacity = std::clamp(opacity, 0.0f, 1.0f);
    return ColorRGBA(r, g, b, static_cast<uint8_t>(static_cast<float>(a) * opacity + 0.5f));
}

JsonValue ThemeDefinition::ToJson() const {
    JsonValue root = JsonValue::MakeObject();
    root.Set("id", id);
    root.Set("name", name);
    root.Set("category", ThemeCategoryName(category));
    root.Set("builtin", builtin);

    JsonValue p = JsonValue::MakeObject();
    p.Set("background", palette.background.ToHex(true));
    p.Set("surface", palette.surface.ToHex(true));
    p.Set("surfaceAlt", palette.surfaceAlt.ToHex(true));
    p.Set("foreground", palette.foreground.ToHex(true));
    p.Set("secondaryText", palette.secondaryText.ToHex(true));
    p.Set("accent", palette.accent.ToHex(true));
    p.Set("accentHover", palette.accentHover.ToHex(true));
    p.Set("border", palette.border.ToHex(true));
    p.Set("hover", palette.hover.ToHex(true));
    p.Set("active", palette.active.ToHex(true));
    p.Set("tooltipBg", palette.tooltipBg.ToHex(true));
    p.Set("tooltipBorder", palette.tooltipBorder.ToHex(true));
    p.Set("selection", palette.selection.ToHex(true));
    p.Set("statusGood", palette.statusGood.ToHex(true));
    p.Set("statusWarn", palette.statusWarn.ToHex(true));
    p.Set("statusCritical", palette.statusCritical.ToHex(true));
    p.Set("cpuGraph", palette.cpuGraph.ToHex(true));
    p.Set("ramGraph", palette.ramGraph.ToHex(true));
    p.Set("gpuGraph", palette.gpuGraph.ToHex(true));
    p.Set("netDownGraph", palette.netDownGraph.ToHex(true));
    p.Set("netUpGraph", palette.netUpGraph.ToHex(true));
    p.Set("batteryGraph", palette.batteryGraph.ToHex(true));
    p.Set("storageGraph", palette.storageGraph.ToHex(true));
    root.Set("palette", std::move(p));

    JsonValue st = JsonValue::MakeObject();
    st.Set("cornerRadius", static_cast<double>(style.cornerRadius));
    st.Set("borderThickness", static_cast<double>(style.borderThickness));
    st.Set("shadowIntensity", static_cast<double>(style.shadowIntensity));
    st.Set("backgroundOpacity", static_cast<double>(style.backgroundOpacity));
    st.Set("isDark", style.isDark);
    root.Set("style", std::move(st));
    return root;
}

ThemeDefinition ThemeDefinition::FromJson(const JsonValue& v, bool forceCustom) {
    ThemeDefinition t;
    t.id = v.Get("id").AsString("custom_theme");
    t.name = v.Get("name").AsString("Custom Theme");
    std::string cat = v.Get("category").AsString("Custom");
    if (cat == "Light") t.category = ThemeCategory::Light;
    else if (cat == "Dark") t.category = ThemeCategory::Dark;
    else if (cat == "Colorful") t.category = ThemeCategory::Colorful;
    else if (cat == "Special") t.category = ThemeCategory::Special;
    else t.category = ThemeCategory::Custom;

    t.builtin = forceCustom ? false : v.Get("builtin").AsBool(false);
    if (forceCustom) t.category = ThemeCategory::Custom;

    const auto& p = v.Get("palette");
    if (p.IsObject()) {
        auto rd = [&](const char* k, ColorRGBA& dst) {
            if (p.Has(k)) dst = ColorRGBA::FromHex(p.Get(k).AsString(), dst);
        };
        rd("background", t.palette.background);
        rd("surface", t.palette.surface);
        rd("surfaceAlt", t.palette.surfaceAlt);
        rd("foreground", t.palette.foreground);
        rd("secondaryText", t.palette.secondaryText);
        rd("accent", t.palette.accent);
        rd("accentHover", t.palette.accentHover);
        rd("border", t.palette.border);
        rd("hover", t.palette.hover);
        rd("active", t.palette.active);
        rd("tooltipBg", t.palette.tooltipBg);
        rd("tooltipBorder", t.palette.tooltipBorder);
        rd("selection", t.palette.selection);
        rd("statusGood", t.palette.statusGood);
        rd("statusWarn", t.palette.statusWarn);
        rd("statusCritical", t.palette.statusCritical);
        rd("cpuGraph", t.palette.cpuGraph);
        rd("ramGraph", t.palette.ramGraph);
        rd("gpuGraph", t.palette.gpuGraph);
        rd("netDownGraph", t.palette.netDownGraph);
        rd("netUpGraph", t.palette.netUpGraph);
        rd("batteryGraph", t.palette.batteryGraph);
        rd("storageGraph", t.palette.storageGraph);
    }

    const auto& st = v.Get("style");
    if (st.IsObject()) {
        if (st.Has("cornerRadius")) t.style.cornerRadius = std::clamp(static_cast<float>(st.Get("cornerRadius").AsDouble(8.0)), 0.0f, 24.0f);
        if (st.Has("borderThickness")) t.style.borderThickness = std::clamp(static_cast<float>(st.Get("borderThickness").AsDouble(1.0)), 0.0f, 4.0f);
        if (st.Has("shadowIntensity")) t.style.shadowIntensity = std::clamp(static_cast<float>(st.Get("shadowIntensity").AsDouble(0.35)), 0.0f, 1.0f);
        if (st.Has("backgroundOpacity")) t.style.backgroundOpacity = std::clamp(static_cast<float>(st.Get("backgroundOpacity").AsDouble(0.92)), 0.10f, 1.0f);
        if (st.Has("isDark")) t.style.isDark = st.Get("isDark").AsBool(true);
    }
    return t;
}

} // namespace byteon
