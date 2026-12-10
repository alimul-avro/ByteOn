#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace byteon {

std::wstring Utf8ToWide(const std::string& utf8);
std::string WideToUtf8(const std::wstring& wide);

std::filesystem::path GetExecutablePath();
std::filesystem::path GetExecutableDir();
bool IsPortableMode();
std::filesystem::path GetAppDataDir();

std::optional<std::string> ReadTextFileUtf8(const std::filesystem::path& path);
bool WriteTextFileUtf8Atomic(const std::filesystem::path& path, const std::string& content);

struct OsVersionInfo {
    uint32_t major = 10;
    uint32_t minor = 0;
    uint32_t build = 0;
    bool isWindows11 = false;
};

OsVersionInfo GetWindowsVersion();
bool IsAppsUseLightTheme();
bool IsSystemUsesLightTheme();
bool IsReducedMotionPreferred();

void ApplyWindowThemeAttributes(HWND hwnd, bool darkMode);
UINT GetDpiForWindowSafe(HWND hwnd);

std::wstring FormatBytes(uint64_t bytes, int precision = 1);
std::wstring FormatSpeed(double bytesPerSec, bool compact = false);
std::wstring FormatPercent(double pct, int decimals = 0);
std::wstring FormatDuration(int64_t seconds);
std::wstring FormatFrequencyMhz(double mhz);
std::wstring FormatTempC(double celsius);
std::wstring FormatWatts(double watts, int decimals = 1);

} // namespace byteon
