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

struct StartupAppItem {
    std::wstring id;
    std::wstring name;
    std::wstring command;
    std::wstring location;
    StartupSource source = StartupSource::RegistryCurrentUser;
    bool enabled = true;
    bool canToggle = true;
};

class StartupAppsManager {
public:
    static std::vector<StartupAppItem> Enumerate();
    static bool ToggleStartupApp(const StartupAppItem& item, bool enable, std::wstring& errOut);
};

} // namespace byteon
