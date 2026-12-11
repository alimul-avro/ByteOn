#include "ProfileManager.h"
#include "../core/WinUtils.h"

namespace byteon {

JsonValue ProfileEntry::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("id", id);
    v.Set("name", name);
    v.Set("description", description);
    v.Set("builtin", builtin);
    v.Set("config", config.ToJson());
    return v;
}

std::optional<ProfileEntry> ProfileEntry::FromJson(const JsonValue& v, bool forceCustom) {
    if (!v.IsObject()) return std::nullopt;
    ProfileEntry p;
    p.id = v.Get("id").AsString("custom_profile");
    p.name = v.Get("name").AsString("Custom Profile");
    p.description = v.Get("description").AsString("");
    p.builtin = forceCustom ? false : v.Get("builtin").AsBool(false);
    if (v.Has("config")) {
        p.config = AppConfig::FromJson(v.Get("config"));
    }
    p.config.activeProfileId = p.id;
    return p;
}

void ProfileManager::SetProfilesDir(const std::filesystem::path& dir) {
    dir_ = dir;
    std::error_code ec;
    std::filesystem::create_directories(dir_, ec);
}

void ProfileManager::LoadProfiles() {
    customProfiles_.clear();
    if (dir_.empty()) return;
    std::error_code ec;
    if (!std::filesystem::exists(dir_, ec)) return;
    for (const auto& entry : std::filesystem::directory_iterator(dir_, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != L".json") continue;
        if (auto p = ImportProfileFromFile(entry.path())) {
            customProfiles_.push_back(std::move(*p));
        }
    }
}

const std::vector<ProfileEntry>& ProfileManager::GetBuiltins() const {
    static const std::vector<ProfileEntry> builtins = []() {
        std::vector<ProfileEntry> list;

        // 1. Minimal
        {
            ProfileEntry p;
            p.id = "minimal";
            p.name = "Minimal";
            p.description = "Clean CPU + Network compact indicator";
            p.config = AppConfig::MakeDefault();
            p.config.activeProfileId = p.id;
            p.config.taskbar.layout = TaskbarLayoutType::Minimal;
            p.config.taskbar.showLabels = false;
            p.config.taskbar.showMiniGraph = false;
            p.config.taskbar.surfaceStyle = TaskbarSurfaceStyle::SeamlessBlend;
            p.config.taskbar.colorMode = TaskbarColorMode::AdaptiveTaskbar;
            p.config.taskbar.graphStyle = TaskbarGraphStyle::None;
            for (auto& m : p.config.taskbar.modules) {
                m.enabled = (m.kind == MetricKind::Cpu || m.kind == MetricKind::Network);
                m.showSecondary = (m.kind == MetricKind::Network);
                m.showTertiary = false;
            }
            list.push_back(std::move(p));
        }

        // 2. Gaming
        {
            ProfileEntry p;
            p.id = "gaming";
            p.name = "Gaming";
            p.description = "CPU + GPU + VRAM + Temps with mini graphs";
            p.config = AppConfig::MakeDefault();
            p.config.activeProfileId = p.id;
            p.config.theme.activeThemeId = "cyber_cyan";
            p.config.taskbar.layout = TaskbarLayoutType::Standard;
            p.config.taskbar.showMiniGraph = false;
            p.config.taskbar.surfaceStyle = TaskbarSurfaceStyle::FrostedPill;
            p.config.taskbar.colorMode = TaskbarColorMode::MetricColored;
            p.config.taskbar.graphStyle = TaskbarGraphStyle::BackdropGraph;
            p.config.monitoring.refreshIntervalMs = 750;
            for (auto& m : p.config.taskbar.modules) {
                m.enabled = (m.kind == MetricKind::Cpu || m.kind == MetricKind::Gpu || m.kind == MetricKind::Ram || m.kind == MetricKind::Network || m.kind == MetricKind::Power);
                m.showPrimary = true;
                m.showSecondary = (m.kind != MetricKind::Power);
                m.showTertiary = (m.kind == MetricKind::Cpu || m.kind == MetricKind::Gpu);
            }
            list.push_back(std::move(p));
        }

        // 3. Productivity
        {
            ProfileEntry p;
            p.id = "productivity";
            p.name = "Productivity";
            p.description = "Balanced CPU, RAM, Network & Storage metrics";
            p.config = AppConfig::MakeDefault();
            p.config.activeProfileId = p.id;
            p.config.theme.activeThemeId = "professional";
            p.config.taskbar.layout = TaskbarLayoutType::Standard;
            p.config.taskbar.surfaceStyle = TaskbarSurfaceStyle::SeamlessBlend;
            p.config.taskbar.colorMode = TaskbarColorMode::MetricColored;
            p.config.taskbar.graphStyle = TaskbarGraphStyle::InlineMeter;
            for (auto& m : p.config.taskbar.modules) {
                m.enabled = (m.kind != MetricKind::Gpu);
            }
            list.push_back(std::move(p));
        }

        // 4. Laptop
        {
            ProfileEntry p;
            p.id = "laptop";
            p.name = "Laptop";
            p.description = "Emphasizes Battery, CPU, RAM & Wi-Fi speed";
            p.config = AppConfig::MakeDefault();
            p.config.activeProfileId = p.id;
            p.config.theme.activeThemeId = "win11_inspired";
            p.config.taskbar.layout = TaskbarLayoutType::Standard;
            for (auto& m : p.config.taskbar.modules) {
                m.enabled = (m.kind == MetricKind::Battery || m.kind == MetricKind::Cpu || m.kind == MetricKind::Ram || m.kind == MetricKind::Network || m.kind == MetricKind::Power);
                m.showSecondary = (m.kind != MetricKind::Power);
                if (m.kind == MetricKind::Battery) {
                    m.showPrimary = true;
                    m.showSecondary = true;
                    m.showTertiary = true;
                }
            }
            list.push_back(std::move(p));
        }

        // 5. Battery Saving
        {
            ProfileEntry p;
            p.id = "battery_saving";
            p.name = "Battery Saving";
            p.description = "2s polling, animations disabled, compact footprint";
            p.config = AppConfig::MakeDefault();
            p.config.activeProfileId = p.id;
            p.config.theme.activeThemeId = "battery_saver";
            p.config.taskbar.layout = TaskbarLayoutType::Compact;
            p.config.taskbar.showMiniGraph = false;
            p.config.taskbar.surfaceStyle = TaskbarSurfaceStyle::SeamlessBlend;
            p.config.taskbar.colorMode = TaskbarColorMode::ThresholdHeatmap;
            p.config.taskbar.graphStyle = TaskbarGraphStyle::None;
            p.config.animations.enabled = false;
            p.config.monitoring.refreshIntervalMs = 2000;
            p.config.monitoring.lowEndMode = true;
            for (auto& m : p.config.taskbar.modules) {
                m.enabled = (m.kind == MetricKind::Battery || m.kind == MetricKind::Cpu || m.kind == MetricKind::Ram || m.kind == MetricKind::Power);
                m.showSecondary = (m.kind != MetricKind::Power);
                m.showTertiary = false;
            }
            list.push_back(std::move(p));
        }

        // 6. Full Monitoring
        {
            ProfileEntry p;
            p.id = "full_monitoring";
            p.name = "Full Monitoring";
            p.description = "All modules enabled with detailed readouts";
            p.config = AppConfig::MakeDefault();
            p.config.activeProfileId = p.id;
            p.config.taskbar.layout = TaskbarLayoutType::Detailed;
            p.config.taskbar.showMiniGraph = true;
            p.config.taskbar.surfaceStyle = TaskbarSurfaceStyle::FrostedPill;
            p.config.taskbar.colorMode = TaskbarColorMode::MetricColored;
            p.config.taskbar.graphStyle = TaskbarGraphStyle::MiniBars;
            for (auto& m : p.config.taskbar.modules) {
                m.enabled = true;
                m.showPrimary = true;
                m.showSecondary = true;
                m.showTertiary = true;
            }
            list.push_back(std::move(p));
        }

        // 7. Standard / Custom Default
        {
            ProfileEntry p;
            p.id = "standard";
            p.name = "Default (Standard)";
            p.description = "Clean balanced ByteOn default setup";
            p.config = AppConfig::MakeDefault();
            p.config.activeProfileId = p.id;
            list.push_back(std::move(p));
        }

        return list;
    }();
    return builtins;
}

std::vector<ProfileEntry> ProfileManager::GetAllProfiles() const {
    std::vector<ProfileEntry> out = GetBuiltins();
    out.insert(out.end(), customProfiles_.begin(), customProfiles_.end());
    return out;
}

std::optional<ProfileEntry> ProfileManager::FindById(const std::string& id) const {
    for (const auto& p : GetBuiltins()) {
        if (p.id == id) return p;
    }
    for (const auto& p : customProfiles_) {
        if (p.id == id) return p;
    }
    return std::nullopt;
}

bool ProfileManager::ApplyProfile(const std::string& id, AppConfig& targetConfig) const {
    auto found = FindById(id);
    if (!found) return false;
    // Preserve general startup/app-lifecycle preferences across profile switch
    GeneralConfig keepGen = targetConfig.general;
    AdvancedConfig keepAdv = targetConfig.advanced;
    targetConfig = found->config;
    targetConfig.activeProfileId = found->id;
    targetConfig.general = keepGen;
    targetConfig.advanced = keepAdv;
    return true;
}

std::string ProfileManager::CreateProfileFromCurrent(const std::string& name, const AppConfig& cfg) {
    ProfileEntry p;
    p.builtin = false;
    p.name = name.empty() ? "Custom Profile" : name;
    p.description = "User saved configuration profile";

    int idx = 1;
    std::string base = "custom_profile";
    std::string cand = base + "_" + std::to_string(idx);
    while (FindById(cand).has_value()) {
        cand = base + "_" + std::to_string(++idx);
    }
    p.id = cand;
    p.config = cfg;
    p.config.activeProfileId = p.id;
    customProfiles_.push_back(p);
    if (!dir_.empty()) {
        ExportProfileToFile(p, dir_ / (Utf8ToWide(p.id) + L".json"));
    }
    return p.id;
}

std::string ProfileManager::DuplicateProfile(const std::string& sourceId, const std::string& newName) {
    auto src = FindById(sourceId);
    if (!src) return {};
    return CreateProfileFromCurrent(newName.empty() ? (src->name + " Copy") : newName, src->config);
}

bool ProfileManager::RenameProfile(const std::string& id, const std::string& newName) {
    if (newName.empty()) return false;
    for (auto& p : customProfiles_) {
        if (p.id == id) {
            p.name = newName;
            if (!dir_.empty()) {
                ExportProfileToFile(p, dir_ / (Utf8ToWide(p.id) + L".json"));
            }
            return true;
        }
    }
    return false;
}

bool ProfileManager::SaveProfileSnapshot(const std::string& id, const AppConfig& cfg) {
    for (auto& p : customProfiles_) {
        if (p.id == id) {
            p.config = cfg;
            p.config.activeProfileId = id;
            if (!dir_.empty()) {
                return ExportProfileToFile(p, dir_ / (Utf8ToWide(p.id) + L".json"));
            }
            return true;
        }
    }
    return false;
}

bool ProfileManager::DeleteProfile(const std::string& id) {
    auto prev = customProfiles_.size();
    std::erase_if(customProfiles_, [&](const ProfileEntry& p) { return p.id == id; });
    if (customProfiles_.size() == prev) return false;
    if (!dir_.empty()) {
        std::error_code ec;
        std::filesystem::remove(dir_ / (Utf8ToWide(id) + L".json"), ec);
    }
    return true;
}

bool ProfileManager::ExportProfileToFile(const ProfileEntry& profile, const std::filesystem::path& path) {
    return WriteTextFileUtf8Atomic(path, profile.ToJson().Dump(2));
}

std::optional<ProfileEntry> ProfileManager::ImportProfileFromFile(const std::filesystem::path& path) {
    auto txt = ReadTextFileUtf8(path);
    if (!txt) return std::nullopt;
    auto parsed = JsonValue::Parse(*txt);
    if (!parsed) return std::nullopt;
    return ProfileEntry::FromJson(*parsed, true);
}

} // namespace byteon
