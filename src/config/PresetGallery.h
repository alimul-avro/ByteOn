#pragma once

#include "ConfigModel.h"
#include <string>
#include <vector>

namespace byteon {

struct VisualPreset {
    std::string id;
    std::string name;
    std::string subtitle;
    std::string themeId;
    TaskbarLayoutType layout = TaskbarLayoutType::Standard;
    std::wstring fontFamily = L"Segoe UI Variable Text";
    HoverEffectType hoverEffect = HoverEffectType::RoundedBackground;
    bool animationsEnabled = true;
    bool showMiniGraph = false;
    int refreshMs = 1000;
};

class PresetGallery {
public:
    static const std::vector<VisualPreset>& GetPresets();
    static bool ApplyPreset(const std::string& presetId, AppConfig& cfg);
};

} // namespace byteon
