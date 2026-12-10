#pragma once

#include "ThemeTypes.h"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace byteon {

class ThemeEngine {
public:
    ThemeEngine();

    void SetCustomThemesDir(const std::filesystem::path& dir);
    void LoadCustomThemes();
    bool SaveCustomTheme(const ThemeDefinition& theme);
    bool DeleteCustomTheme(const std::string& id);
    std::string DuplicateTheme(const std::string& sourceId, const std::string& newName);

    std::vector<ThemeDefinition> GetAllThemes() const;
    std::vector<ThemeDefinition> GetThemesByCategory(ThemeCategory cat) const;
    std::optional<ThemeDefinition> FindById(const std::string& id) const;

    ThemeDefinition ResolveActiveTheme(
        ThemeAppearanceMode mode,
        const std::string& manualThemeId,
        const std::string& lightThemeId,
        const std::string& darkThemeId,
        int scheduleLightHour,
        int scheduleDarkHour) const;

    static bool ExportThemeToFile(const ThemeDefinition& theme, const std::filesystem::path& path);
    static std::optional<ThemeDefinition> ImportThemeFromFile(const std::filesystem::path& path);

private:
    std::filesystem::path customDir_;
    std::vector<ThemeDefinition> customThemes_;
};

} // namespace byteon
