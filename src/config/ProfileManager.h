#pragma once

#include "ConfigModel.h"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace byteon {

struct ProfileEntry {
    std::string id;
    std::string name;
    std::string description;
    bool builtin = true;
    AppConfig config;

    JsonValue ToJson() const;
    static std::optional<ProfileEntry> FromJson(const JsonValue& v, bool forceCustom = false);
};

class ProfileManager {
public:
    void SetProfilesDir(const std::filesystem::path& dir);
    void LoadProfiles();

    const std::vector<ProfileEntry>& GetBuiltins() const;
    std::vector<ProfileEntry> GetAllProfiles() const;
    std::optional<ProfileEntry> FindById(const std::string& id) const;

    bool ApplyProfile(const std::string& id, AppConfig& targetConfig) const;
    std::string CreateProfileFromCurrent(const std::string& name, const AppConfig& cfg);
    std::string DuplicateProfile(const std::string& sourceId, const std::string& newName);
    bool RenameProfile(const std::string& id, const std::string& newName);
    bool SaveProfileSnapshot(const std::string& id, const AppConfig& cfg);
    bool DeleteProfile(const std::string& id);

    static bool ExportProfileToFile(const ProfileEntry& profile, const std::filesystem::path& path);
    static std::optional<ProfileEntry> ImportProfileFromFile(const std::filesystem::path& path);

private:
    std::filesystem::path dir_;
    std::vector<ProfileEntry> customProfiles_;
};

} // namespace byteon
