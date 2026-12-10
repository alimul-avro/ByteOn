#pragma once

#include "../core/Json.h"
#include <cstdint>
#include <string>
#include <vector>

namespace byteon {

struct ColorRGBA {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;

    constexpr ColorRGBA() = default;
    constexpr ColorRGBA(uint8_t r_, uint8_t g_, uint8_t b_, uint8_t a_ = 255)
        : r(r_), g(g_), b(b_), a(a_) {}

    static ColorRGBA FromHex(const std::string& hex, ColorRGBA fallback = ColorRGBA(255, 255, 255, 255));
    std::string ToHex(bool includeAlpha = false) const;

    static ColorRGBA Lerp(ColorRGBA c1, ColorRGBA c2, float t);
    ColorRGBA WithAlpha(uint8_t alpha) const { return ColorRGBA(r, g, b, alpha); }
    ColorRGBA WithOpacity(float opacity) const;

    bool operator==(const ColorRGBA& o) const {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }
};

enum class ThemeCategory : uint8_t {
    Light = 0,
    Dark = 1,
    Colorful = 2,
    Special = 3,
    Custom = 4
};

inline const char* ThemeCategoryName(ThemeCategory c) {
    switch (c) {
    case ThemeCategory::Light: return "Light";
    case ThemeCategory::Dark: return "Dark";
    case ThemeCategory::Colorful: return "Colorful";
    case ThemeCategory::Special: return "Special";
    case ThemeCategory::Custom: return "Custom";
    default: return "Custom";
    }
}

struct ThemePalette {
    ColorRGBA background{15, 23, 42, 255};
    ColorRGBA surface{24, 33, 56, 255};
    ColorRGBA surfaceAlt{30, 41, 59, 255};
    ColorRGBA foreground{248, 250, 252, 255};
    ColorRGBA secondaryText{148, 163, 184, 255};
    ColorRGBA accent{37, 99, 235, 255};
    ColorRGBA accentHover{59, 130, 246, 255};
    ColorRGBA border{51, 65, 85, 255};
    ColorRGBA hover{38, 51, 74, 255};
    ColorRGBA active{46, 65, 96, 255};
    ColorRGBA tooltipBg{15, 23, 42, 245};
    ColorRGBA tooltipBorder{56, 189, 248, 180};
    ColorRGBA selection{37, 99, 235, 80};
    ColorRGBA statusGood{34, 197, 94, 255};
    ColorRGBA statusWarn{245, 158, 11, 255};
    ColorRGBA statusCritical{239, 68, 68, 255};

    // Graph colors per metric
    ColorRGBA cpuGraph{56, 189, 248, 255};
    ColorRGBA ramGraph{168, 85, 247, 255};
    ColorRGBA gpuGraph{34, 211, 238, 255};
    ColorRGBA netDownGraph{34, 197, 94, 255};
    ColorRGBA netUpGraph{251, 146, 60, 255};
    ColorRGBA batteryGraph{52, 211, 153, 255};
    ColorRGBA storageGraph{244, 114, 182, 255};
};

struct ThemeStyle {
    float cornerRadius = 8.0f;
    float borderThickness = 1.0f;
    float shadowIntensity = 0.35f;     // 0.0 - 1.0
    float backgroundOpacity = 0.92f;   // 0.0 - 1.0 (taskbar/floating)
    bool isDark = true;
};

struct ThemeDefinition {
    std::string id;
    std::string name;
    ThemeCategory category = ThemeCategory::Dark;
    bool builtin = true;
    ThemePalette palette;
    ThemeStyle style;

    JsonValue ToJson() const;
    static ThemeDefinition FromJson(const JsonValue& v, bool forceCustom = false);
};

enum class ThemeAppearanceMode : uint8_t {
    Manual = 0,
    FollowWindows = 1,
    Scheduled = 2
};

} // namespace byteon
