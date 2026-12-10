#pragma once

#include <string>

namespace byteon {

class StartupManager {
public:
    static bool IsEnabled();
    static bool SetEnabled(bool enabled, bool startMinimized = true);
};

} // namespace byteon
