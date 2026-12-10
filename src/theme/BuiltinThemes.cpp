#include "BuiltinThemes.h"

namespace byteon {

namespace {
ColorRGBA H(const char* hex) {
    return ColorRGBA::FromHex(hex);
}

ThemeDefinition MakeLightTheme(
    const char* id, const char* name,
    const char* bg, const char* surf, const char* surfAlt,
    const char* fg, const char* sec,
    const char* accent, const char* accentHover,
    const char* border, const char* hover, const char* active,
    const char* cpu, const char* ram, const char* gpu,
    const char* down, const char* up, const char* bat, const char* disk,
    float radius = 8.0f, float opacity = 0.94f) {
    ThemeDefinition t;
    t.id = id;
    t.name = name;
    t.category = ThemeCategory::Light;
    t.builtin = true;
    t.palette.background = H(bg);
    t.palette.surface = H(surf);
    t.palette.surfaceAlt = H(surfAlt);
    t.palette.foreground = H(fg);
    t.palette.secondaryText = H(sec);
    t.palette.accent = H(accent);
    t.palette.accentHover = H(accentHover);
    t.palette.border = H(border);
    t.palette.hover = H(hover);
    t.palette.active = H(active);
    t.palette.tooltipBg = H(surf).WithAlpha(246);
    t.palette.tooltipBorder = H(border);
    t.palette.selection = H(accent).WithAlpha(42);
    t.palette.statusGood = H("#16A34A");
    t.palette.statusWarn = H("#D97706");
    t.palette.statusCritical = H("#DC2626");
    t.palette.cpuGraph = H(cpu);
    t.palette.ramGraph = H(ram);
    t.palette.gpuGraph = H(gpu);
    t.palette.netDownGraph = H(down);
    t.palette.netUpGraph = H(up);
    t.palette.batteryGraph = H(bat);
    t.palette.storageGraph = H(disk);
    t.style.cornerRadius = radius;
    t.style.borderThickness = 1.0f;
    t.style.shadowIntensity = 0.22f;
    t.style.backgroundOpacity = opacity;
    t.style.isDark = false;
    return t;
}

ThemeDefinition MakeDarkTheme(
    const char* id, const char* name, ThemeCategory cat,
    const char* bg, const char* surf, const char* surfAlt,
    const char* fg, const char* sec,
    const char* accent, const char* accentHover,
    const char* border, const char* hover, const char* active,
    const char* cpu, const char* ram, const char* gpu,
    const char* down, const char* up, const char* bat, const char* disk,
    float radius = 8.0f, float opacity = 0.92f) {
    ThemeDefinition t;
    t.id = id;
    t.name = name;
    t.category = cat;
    t.builtin = true;
    t.palette.background = H(bg);
    t.palette.surface = H(surf);
    t.palette.surfaceAlt = H(surfAlt);
    t.palette.foreground = H(fg);
    t.palette.secondaryText = H(sec);
    t.palette.accent = H(accent);
    t.palette.accentHover = H(accentHover);
    t.palette.border = H(border);
    t.palette.hover = H(hover);
    t.palette.active = H(active);
    t.palette.tooltipBg = H(surf).WithAlpha(246);
    t.palette.tooltipBorder = H(accent).WithAlpha(180);
    t.palette.selection = H(accent).WithAlpha(68);
    t.palette.statusGood = H("#22C55E");
    t.palette.statusWarn = H("#F59E0B");
    t.palette.statusCritical = H("#EF4444");
    t.palette.cpuGraph = H(cpu);
    t.palette.ramGraph = H(ram);
    t.palette.gpuGraph = H(gpu);
    t.palette.netDownGraph = H(down);
    t.palette.netUpGraph = H(up);
    t.palette.batteryGraph = H(bat);
    t.palette.storageGraph = H(disk);
    t.style.cornerRadius = radius;
    t.style.borderThickness = 1.0f;
    t.style.shadowIntensity = 0.42f;
    t.style.backgroundOpacity = opacity;
    t.style.isDark = true;
    return t;
}
} // namespace

const std::vector<ThemeDefinition>& GetBuiltinThemes() {
    static const std::vector<ThemeDefinition> themes = []() {
        std::vector<ThemeDefinition> v;
        v.reserve(27);

        // === LIGHT THEMES (7) ===
        v.push_back(MakeLightTheme(
            "pure_white", "Pure White",
            "#FFFFFF", "#F8FAFC", "#F1F5F9", "#0F172A", "#64748B",
            "#2563EB", "#1D4ED8", "#E2E8F0", "#EFF6FF", "#DBEAFE",
            "#2563EB", "#7C3AED", "#0891B2", "#16A34A", "#EA580C", "#059669", "#DB2777"));

        v.push_back(MakeLightTheme(
            "soft_light", "Soft Light",
            "#F6F8FB", "#FFFFFF", "#EEF2F7", "#1E293B", "#64748B",
            "#3B82F6", "#2563EB", "#DCE4EE", "#E8F0FE", "#D4E4FC",
            "#2563EB", "#8B5CF6", "#06B6D4", "#10B981", "#F97316", "#14B8A6", "#EC4899"));

        v.push_back(MakeLightTheme(
            "minimal_gray", "Minimal Gray",
            "#F2F3F5", "#FAFAFA", "#E6E8EC", "#18181B", "#71717A",
            "#3F3F46", "#27272A", "#D4D4D8", "#E4E4E7", "#D4D4D8",
            "#2563EB", "#6366F1", "#0EA5E9", "#16A34A", "#F59E0B", "#10B981", "#8B5CF6", 6.0f));

        v.push_back(MakeLightTheme(
            "arctic_blue", "Arctic Blue",
            "#EFF6FF", "#F8FBFF", "#E0EEFF", "#0C1E3C", "#476A96",
            "#0284C7", "#0369A1", "#BFDBFE", "#DCEEFF", "#BAE6FD",
            "#0284C7", "#4F46E5", "#06B6D4", "#059669", "#EA580C", "#0D9488", "#9333EA"));

        v.push_back(MakeLightTheme(
            "clean_silver", "Clean Silver",
            "#EAECEF", "#F5F7FA", "#DFE3E8", "#111827", "#6B7280",
            "#2563EB", "#1E40AF", "#CBD5E1", "#E2E8F0", "#CBD5E1",
            "#1D4ED8", "#7C3AED", "#0284C7", "#15803D", "#D97706", "#059669", "#BE185D", 6.0f));

        v.push_back(MakeLightTheme(
            "frost", "Frost",
            "#F0F7FA", "#FAFCFE", "#E2EFF5", "#0F293A", "#52788D",
            "#0EA5E9", "#0284C7", "#CFE5F0", "#E0F2FE", "#BAE6FD",
            "#0EA5E9", "#6366F1", "#14B8A6", "#10B981", "#F59E0B", "#06B6D4", "#8B5CF6", 10.0f, 0.88f));

        v.push_back(MakeLightTheme(
            "cloud", "Cloud",
            "#F9FAFB", "#FFFFFF", "#F3F4F6", "#111827", "#6B7280",
            "#4F46E5", "#4338CA", "#E5E7EB", "#EEF2FF", "#E0E7FF",
            "#4F46E5", "#7C3AED", "#0EA5E9", "#10B981", "#F59E0B", "#14B8A6", "#EC4899", 10.0f));

        // === DARK THEMES (7) ===
        v.push_back(MakeDarkTheme(
            "midnight", "Midnight", ThemeCategory::Dark,
            "#0B1120", "#111B33", "#182442", "#F8FAFC", "#94A3B8",
            "#2563EB", "#3B82F6", "#233252", "#1D2C4D", "#283B66",
            "#38BDF8", "#A78BFA", "#22D3EE", "#22C55E", "#FB923C", "#34D399", "#F472B6"));

        v.push_back(MakeDarkTheme(
            "deep_graphite", "Deep Graphite", ThemeCategory::Dark,
            "#141619", "#1C1F24", "#242830", "#F3F4F6", "#9CA3AF",
            "#3B82F6", "#60A5FA", "#2F3540", "#2A2F3A", "#353C4A",
            "#38BDF8", "#C084FC", "#06B6D4", "#4ADE80", "#FB923C", "#34D399", "#F472B6"));

        v.push_back(MakeDarkTheme(
            "amoled_black", "AMOLED Black", ThemeCategory::Dark,
            "#000000", "#08090C", "#12141A", "#FFFFFF", "#A1A1AA",
            "#06B6D4", "#22D3EE", "#27272A", "#18181B", "#27272A",
            "#22D3EE", "#C084FC", "#38BDF8", "#4ADE80", "#FBBF24", "#34D399", "#FB7185", 6.0f, 0.96f));

        v.push_back(MakeDarkTheme(
            "dark_slate", "Dark Slate", ThemeCategory::Dark,
            "#0F172A", "#1E293B", "#283548", "#F1F5F9", "#94A3B8",
            "#0EA5E9", "#38BDF8", "#334155", "#293548", "#334155",
            "#38BDF8", "#A855F7", "#22D3EE", "#22C55E", "#F97316", "#2DD4BF", "#EC4899"));

        v.push_back(MakeDarkTheme(
            "carbon", "Carbon", ThemeCategory::Dark,
            "#18181B", "#222226", "#2C2C32", "#FAFAFA", "#A1A1AA",
            "#E11D48", "#F43F5E", "#3F3F46", "#2E2E35", "#3B3B44",
            "#60A5FA", "#A78BFA", "#22D3EE", "#4ADE80", "#FB923C", "#34D399", "#F43F5E", 6.0f));

        v.push_back(MakeDarkTheme(
            "obsidian", "Obsidian", ThemeCategory::Dark,
            "#0C0A14", "#151224", "#1F1A33", "#F5F3FF", "#A79DC9",
            "#8B5CF6", "#A78BFA", "#2E264D", "#261F42", "#342A59",
            "#60A5FA", "#C084FC", "#22D3EE", "#34D399", "#FB923C", "#4ADE80", "#F472B6"));

        v.push_back(MakeDarkTheme(
            "night_blue", "Night Blue", ThemeCategory::Dark,
            "#091326", "#10203D", "#172D54", "#EFF6FF", "#93C5FD",
            "#38BDF8", "#7DD3FC", "#1E3A66", "#1B335C", "#254478",
            "#38BDF8", "#818CF8", "#22D3EE", "#4ADE80", "#FBBF24", "#34D399", "#F472B6"));

        // === COLORFUL THEMES (8) ===
        v.push_back(MakeDarkTheme(
            "ocean_blue", "Ocean Blue", ThemeCategory::Colorful,
            "#061D2E", "#0B2C45", "#113D5E", "#ECFEFF", "#7DD3FC",
            "#0EA5E9", "#38BDF8", "#164E75", "#124263", "#195882",
            "#38BDF8", "#A5B4FC", "#2DD4BF", "#34D399", "#FBBF24", "#22D3EE", "#F472B6"));

        v.push_back(MakeDarkTheme(
            "cyber_cyan", "Cyber Cyan", ThemeCategory::Colorful,
            "#051018", "#0A1C29", "#10293B", "#E0F9FF", "#67E8F9",
            "#06B6D4", "#22D3EE", "#155E75", "#123D4F", "#164E63",
            "#22D3EE", "#A78BFA", "#38BDF8", "#4ADE80", "#F59E0B", "#2DD4BF", "#F472B6"));

        v.push_back(MakeDarkTheme(
            "purple_haze", "Purple Haze", ThemeCategory::Colorful,
            "#150B24", "#211238", "#2E1A4D", "#FAF5FF", "#C4B5FD",
            "#A855F7", "#C084FC", "#4C1D95", "#3B1B66", "#4E2485",
            "#38BDF8", "#D946EF", "#22D3EE", "#4ADE80", "#FB923C", "#34D399", "#F472B6"));

        v.push_back(MakeDarkTheme(
            "emerald", "Emerald", ThemeCategory::Colorful,
            "#051B14", "#0A2A20", "#103B2D", "#ECFDF5", "#6EE7B7",
            "#10B981", "#34D399", "#065F46", "#0D4735", "#125E47",
            "#34D399", "#38BDF8", "#2DD4BF", "#4ADE80", "#FBBF24", "#10B981", "#A78BFA"));

        v.push_back(MakeDarkTheme(
            "sunset", "Sunset", ThemeCategory::Colorful,
            "#1D1014", "#2B171D", "#3B2028", "#FFF1F2", "#FDA4AF",
            "#F97316", "#FB923C", "#6B2737", "#4A1E29", "#612736",
            "#FB923C", "#F472B6", "#FBBF24", "#34D399", "#FB7185", "#FACC15", "#C084FC"));

        v.push_back(MakeDarkTheme(
            "neon", "Neon", ThemeCategory::Colorful,
            "#090910", "#111122", "#191933", "#FFFFFF", "#A5B4FC",
            "#EC4899", "#F472B6", "#3730A3", "#241E4A", "#312966",
            "#00F5D4", "#F72585", "#4CC9F0", "#38B000", "#FEE440", "#72EFDD", "#B5179E"));

        v.push_back(MakeDarkTheme(
            "aurora", "Aurora", ThemeCategory::Colorful,
            "#07151E", "#0C212E", "#122F40", "#F0FDFA", "#81E6D9",
            "#14B8A6", "#2DD4BF", "#1E4D5C", "#163B47", "#1D4F5E",
            "#2DD4BF", "#A78BFA", "#38BDF8", "#4ADE80", "#FBBF24", "#34D399", "#F472B6"));

        v.push_back(MakeDarkTheme(
            "retro_terminal", "Retro Terminal", ThemeCategory::Colorful,
            "#050C07", "#0A170E", "#102416", "#4ADE80", "#22C55E",
            "#22C55E", "#4ADE80", "#14532D", "#12381F", "#164A29",
            "#4ADE80", "#86EFAC", "#22C55E", "#4ADE80", "#A3E635", "#22C55E", "#34D399", 2.0f, 0.96f));

        // === SPECIAL THEMES (5) ===
        v.push_back(MakeDarkTheme(
            "win11_inspired", "Windows 11 Inspired", ThemeCategory::Special,
            "#1C1C1E", "#262629", "#303034", "#FFFFFF", "#B4B4BA",
            "#60CDFF", "#7DD8FF", "#3A3A3F", "#333338", "#3F3F46",
            "#60CDFF", "#B4A0FF", "#4CC2FF", "#6CCB5F", "#FCE100", "#6CCB5F", "#F7630C", 8.0f, 0.90f));

        v.push_back(MakeDarkTheme(
            "minimal_monochrome", "Minimal Monochrome", ThemeCategory::Special,
            "#111111", "#1B1B1B", "#252525", "#F5F5F5", "#A3A3A3",
            "#E5E5E5", "#FFFFFF", "#333333", "#2B2B2B", "#3A3A3A",
            "#E5E5E5", "#C4C4C4", "#A3A3A3", "#D4D4D4", "#9CA3AF", "#E5E5E5", "#737373", 4.0f));

        v.push_back(MakeDarkTheme(
            "professional", "Professional", ThemeCategory::Special,
            "#131A24", "#1A2332", "#222E40", "#EDF2F7", "#94A3B8",
            "#3B82F6", "#60A5FA", "#2D3B50", "#263447", "#314259",
            "#60A5FA", "#A78BFA", "#38BDF8", "#34D399", "#F59E0B", "#2DD4BF", "#F472B6", 6.0f));

        {
            auto hc = MakeDarkTheme(
                "high_contrast", "High Contrast", ThemeCategory::Special,
                "#000000", "#000000", "#111111", "#FFFFFF", "#FFFF00",
                "#00FFFF", "#FFFF00", "#FFFFFF", "#1A1A1A", "#333333",
                "#00FFFF", "#FF00FF", "#00FF00", "#00FF00", "#FFFF00", "#00FF00", "#FFFFFF", 0.0f, 1.0f);
            hc.style.borderThickness = 2.0f;
            hc.style.shadowIntensity = 0.0f;
            hc.palette.statusGood = H("#00FF00");
            hc.palette.statusWarn = H("#FFFF00");
            hc.palette.statusCritical = H("#FF3333");
            v.push_back(std::move(hc));
        }

        v.push_back(MakeDarkTheme(
            "battery_saver", "Battery Saver", ThemeCategory::Special,
            "#0D1412", "#141F1B", "#1B2A25", "#E2F1EA", "#86A89B",
            "#10B981", "#34D399", "#243D33", "#1C3029", "#243E35",
            "#34D399", "#6EE7B7", "#2DD4BF", "#10B981", "#F59E0B", "#22C55E", "#A7F3D0", 6.0f, 0.96f));

        return v;
    }();
    return themes;
}

} // namespace byteon
