#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace byteon {

enum class StartupSource : uint8_t {
    RegistryCurrentUser = 0,
    RegistryLocalMachine = 1,
    StartupFolder = 2
};

enum class StartupImpact : uint8_t { Low = 0, Medium = 1, High = 2, Unknown = 3 };

struct StartupAppItem {
    std::wstring id;
    std::wstring name;
    std::wstring command;
    std::wstring location;
    StartupSource source = StartupSource::RegistryCurrentUser;
    bool enabled = true;
    bool canToggle = true;
    StartupImpact impact = StartupImpact::Unknown;
    uint64_t exeBytes = 0;
    bool runningNow = false;
};

class StartupAppsManager {
public:
    static std::vector<StartupAppItem> Enumerate();
    static bool ToggleStartupApp(const StartupAppItem& item, bool enable, std::wstring& errOut);
    static StartupImpact ClassifyImpact(uint64_t exeBytes, bool found);
    static const wchar_t* ImpactLabel(StartupImpact impact);
};

} // namespace byteon
