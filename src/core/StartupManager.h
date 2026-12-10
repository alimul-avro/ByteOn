#pragma once

#include <string>

namespace byteon {

class StartupManager {
public:
    static constexpr const wchar_t* kDefaultValueName = L"ByteOnSystemMonitor";

    static std::wstring BuildCommandLine(const std::wstring& exePath, bool startMinimized);
    static bool IsEnabled(const wchar_t* valueName = kDefaultValueName);
    static bool IsMinimizedFlagSet(const wchar_t* valueName = kDefaultValueName);
    static bool SetEnabled(bool enabled, bool startMinimized = true, const wchar_t* valueName = kDefaultValueName);
};

} // namespace byteon
