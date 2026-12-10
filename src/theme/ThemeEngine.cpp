#include "ThemeEngine.h"
#include "BuiltinThemes.h"
#include "../core/WinUtils.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace byteon {

ThemeEngine::ThemeEngine() = default;

void ThemeEngine::SetCustomThemesDir(const std::filesystem::path& dir) {
    customDir_ = dir;
    std::error_code ec;
    std::filesystem::create_directories(customDir_, ec);
}

void ThemeEngine::LoadCustomThemes() {
    customThemes_.clear();
    if (customDir_.empty()) return;
    std::error_code ec;
    if (!std::filesystem::exists(customDir_, ec)) return;

    for (const auto& entry : std::filesystem::directory_iterator(customDir_, ec)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() != L".json") continue;
        auto theme = ImportThemeFromFile(entry.path());
        if (theme) {
            customThemes_.push_back(std::move(*theme));
        }
    }
}

bool ThemeEngine::SaveCustomTheme(const ThemeDefinition& theme) {
    ThemeDefinition copy = theme;
    copy.builtin = false;
    copy.category = ThemeCategory::Custom;
    if (copy.id.empty()) copy.id = "custom_1";

    bool replaced = false;
    for (auto& t : customThemes_) {
        if (t.id == copy.id) {
            t = copy;
            replaced = true;
            break;
        }
    }
    if (!replaced) customThemes_.push_back(copy);

    if (!customDir_.empty()) {
        std::filesystem::path file = customDir_ / (Utf8ToWide(copy.id) + L".json");
        return ExportThemeToFile(copy, file);
    }
    return true;
}

bool ThemeEngine::DeleteCustomTheme(const std::string& id) {
    auto prev = customThemes_.size();
    std::erase_if(customThemes_, [&](const ThemeDefinition& t) { return t.id == id; });
    if (customThemes_.size() == prev) return false;

    if (!customDir_.empty()) {
        std::error_code ec;
        std::filesystem::remove(customDir_ / (Utf8ToWide(id) + L".json"), ec);
    }
    return true;
}

std::string ThemeEngine::DuplicateTheme(const std::string& sourceId, const std::string& newName) {
    auto src = FindById(sourceId);
    if (!src) return {};
    ThemeDefinition copy = *src;
    copy.builtin = false;
    copy.category = ThemeCategory::Custom;
    copy.name = newName.empty() ? (src->name + " Copy") : newName;

    int suffix = 1;
    std::string baseId = "custom_" + src->id;
    std::string candidate = baseId;
    while (FindById(candidate).has_value()) {
        candidate = baseId + "_" + std::to_string(++suffix);
    }
    copy.id = candidate;
    SaveCustomTheme(copy);
    return copy.id;
}

std::vector<ThemeDefinition> ThemeEngine::GetAllThemes() const {
    std::vector<ThemeDefinition> out = GetBuiltinThemes();
    out.insert(out.end(), customThemes_.begin(), customThemes_.end());
    return out;
}

std::vector<ThemeDefinition> ThemeEngine::GetThemesByCategory(ThemeCategory cat) const {
    std::vector<ThemeDefinition> out;
    for (const auto& t : GetBuiltinThemes()) {
        if (t.category == cat) out.push_back(t);
    }
    if (cat == ThemeCategory::Custom) {
        out.insert(out.end(), customThemes_.begin(), customThemes_.end());
    }
    return out;
}

std::optional<ThemeDefinition> ThemeEngine::FindById(const std::string& id) const {
    for (const auto& t : GetBuiltinThemes()) {
        if (t.id == id) return t;
    }
    for (const auto& t : customThemes_) {
        if (t.id == id) return t;
    }
    return std::nullopt;
}

ThemeDefinition ThemeEngine::ResolveActiveTheme(
    ThemeAppearanceMode mode,
    const std::string& manualThemeId,
    const std::string& lightThemeId,
    const std::string& darkThemeId,
    int scheduleLightHour,
    int scheduleDarkHour) const {
    std::string targetId = manualThemeId;
    if (mode == ThemeAppearanceMode::FollowWindows) {
        targetId = IsAppsUseLightTheme() ? lightThemeId : darkThemeId;
    } else if (mode == ThemeAppearanceMode::Scheduled) {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        const int h = static_cast<int>(st.wHour);
        bool isLight = false;
        if (scheduleLightHour < scheduleDarkHour) {
            isLight = (h >= scheduleLightHour && h < scheduleDarkHour);
        } else {
            isLight = (h >= scheduleLightHour || h < scheduleDarkHour);
        }
        targetId = isLight ? lightThemeId : darkThemeId;
    }

    if (auto found = FindById(targetId)) return *found;
    if (auto def = FindById("midnight")) return *def;
    return GetBuiltinThemes().front();
}

bool ThemeEngine::ExportThemeToFile(const ThemeDefinition& theme, const std::filesystem::path& path) {
    return WriteTextFileUtf8Atomic(path, theme.ToJson().Dump(2));
}

std::optional<ThemeDefinition> ThemeEngine::ImportThemeFromFile(const std::filesystem::path& path) {
    auto text = ReadTextFileUtf8(path);
    if (!text) return std::nullopt;
    auto parsed = JsonValue::Parse(*text);
    if (!parsed || !parsed->IsObject()) return std::nullopt;
    return ThemeDefinition::FromJson(*parsed, true);
}

} // namespace byteon
