#include "WinUtils.h"

#include <dwmapi.h>
#include <shlobj.h>
#include <cstdio>
#include <fstream>
#include <sstream>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWCP_ROUND
#define DWMWCP_ROUND 2
#endif

namespace byteon {

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), needed);
    return out;
}

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::filesystem::path GetExecutablePath() {
    wchar_t buf[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return std::filesystem::path(std::wstring(buf, len));
}

std::filesystem::path GetExecutableDir() {
    return GetExecutablePath().parent_path();
}

bool IsPortableMode() {
    std::error_code ec;
    return std::filesystem::exists(GetExecutableDir() / L"portable.flag", ec);
}

std::filesystem::path GetAppDataDir() {
    if (IsPortableMode()) {
        auto dir = GetExecutableDir() / L"data";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        return dir;
    }
    PWSTR pathPtr = nullptr;
    std::filesystem::path dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &pathPtr)) && pathPtr) {
        dir = std::filesystem::path(pathPtr) / L"ByteOn";
        CoTaskMemFree(pathPtr);
    } else {
        dir = GetExecutableDir() / L"data";
    }
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

std::optional<std::string> ReadTextFileUtf8(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) return std::nullopt;
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

bool WriteTextFileUtf8Atomic(const std::filesystem::path& path, const std::string& content) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    auto tmpPath = path;
    tmpPath += L".tmp";
    {
        std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) return false;
        ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
        ofs.flush();
        if (!ofs.good()) return false;
    }
    if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(tmpPath, ec);
        return false;
    }
    return true;
}

OsVersionInfo GetWindowsVersion() {
    static OsVersionInfo cached = []() {
        OsVersionInfo info{};
        using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        if (ntdll) {
            auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"));
            if (fn) {
                RTL_OSVERSIONINFOW osvi{};
                osvi.dwOSVersionInfoSize = sizeof(osvi);
                if (fn(&osvi) == 0) {
                    info.major = osvi.dwMajorVersion;
                    info.minor = osvi.dwMinorVersion;
                    info.build = osvi.dwBuildNumber;
                    info.isWindows11 = (info.major >= 10 && info.build >= 22000);
                }
            }
        }
        return info;
    }();
    return cached;
}

namespace {
bool ReadPersonalizeDword(const wchar_t* valueName, bool defaultVal) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0,
            KEY_READ,
            &hKey) != ERROR_SUCCESS) {
        return defaultVal;
    }
    DWORD val = defaultVal ? 1 : 0;
    DWORD size = sizeof(val);
    DWORD type = 0;
    bool result = defaultVal;
    if (RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(&val), &size) == ERROR_SUCCESS &&
        type == REG_DWORD) {
        result = (val != 0);
    }
    RegCloseKey(hKey);
    return result;
}
} // namespace

bool IsAppsUseLightTheme() {
    return ReadPersonalizeDword(L"AppsUseLightTheme", false);
}

bool IsSystemUsesLightTheme() {
    return ReadPersonalizeDword(L"SystemUsesLightTheme", false);
}

bool IsReducedMotionPreferred() {
    BOOL animEnabled = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animEnabled, 0)) {
        return animEnabled == FALSE;
    }
    return false;
}

void ApplyWindowThemeAttributes(HWND hwnd, bool darkMode) {
    if (!hwnd || !IsWindow(hwnd)) return;
    BOOL useDark = darkMode ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDark, sizeof(useDark));
    if (GetWindowsVersion().isWindows11) {
        DWORD cornerPref = DWMWCP_ROUND;
        DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPref, sizeof(cornerPref));
    }
}

UINT GetDpiForWindowSafe(HWND hwnd) {
    if (hwnd && IsWindow(hwnd)) {
        UINT dpi = GetDpiForWindow(hwnd);
        if (dpi > 0) return dpi;
    }
    HDC hdc = GetDC(nullptr);
    UINT dpi = hdc ? static_cast<UINT>(GetDeviceCaps(hdc, LOGPIXELSX)) : 96;
    if (hdc) ReleaseDC(nullptr, hdc);
    return dpi > 0 ? dpi : 96;
}

std::wstring FormatBytes(uint64_t bytes, int precision) {
    static const wchar_t* kUnits[] = { L"B", L"KB", L"MB", L"GB", L"TB", L"PB" };
    double val = static_cast<double>(bytes);
    int idx = 0;
    while (val >= 1024.0 && idx < 5) {
        val /= 1024.0;
        ++idx;
    }
    wchar_t buf[64];
    if (idx == 0) {
        std::swprintf(buf, std::size(buf), L"%llu B", static_cast<unsigned long long>(bytes));
    } else {
        std::swprintf(buf, std::size(buf), L"%.*f %s", precision, val, kUnits[idx]);
    }
    return buf;
}

std::wstring FormatSpeed(double bytesPerSec, bool compact) {
    if (bytesPerSec < 0.0) bytesPerSec = 0.0;
    const double kbps = bytesPerSec / 1024.0;
    wchar_t buf[64];
    if (kbps < 1000.0) {
        if (kbps < 10.0) {
            std::swprintf(buf, std::size(buf), compact ? L"%.1f K" : L"%.1f KB/s", kbps);
        } else {
            std::swprintf(buf, std::size(buf), compact ? L"%.0f K" : L"%.0f KB/s", kbps);
        }
    } else {
        const double mbps = kbps / 1024.0;
        if (mbps < 1000.0) {
            std::swprintf(buf, std::size(buf), compact ? L"%.1f M" : L"%.1f MB/s", mbps);
        } else {
            const double gbps = mbps / 1024.0;
            std::swprintf(buf, std::size(buf), compact ? L"%.2f G" : L"%.2f GB/s", gbps);
        }
    }
    return buf;
}

std::wstring FormatPercent(double pct, int decimals) {
    if (pct < 0.0) pct = 0.0;
    if (pct > 100.0) pct = 100.0;
    wchar_t buf[32];
    std::swprintf(buf, std::size(buf), L"%.*f%%", decimals, pct);
    return buf;
}

std::wstring FormatDuration(int64_t seconds) {
    if (seconds < 0) return L"--";
    int64_t h = seconds / 3600;
    int64_t m = (seconds % 3600) / 60;
    int64_t s = seconds % 60;
    wchar_t buf[64];
    if (h > 0) {
        std::swprintf(buf, std::size(buf), L"%lldh %02lldm", static_cast<long long>(h), static_cast<long long>(m));
    } else if (m > 0) {
        std::swprintf(buf, std::size(buf), L"%lldm %02llds", static_cast<long long>(m), static_cast<long long>(s));
    } else {
        std::swprintf(buf, std::size(buf), L"%llds", static_cast<long long>(s));
    }
    return buf;
}

std::wstring FormatFrequencyMhz(double mhz) {
    wchar_t buf[48];
    if (mhz >= 1000.0) {
        std::swprintf(buf, std::size(buf), L"%.2f GHz", mhz / 1000.0);
    } else {
        std::swprintf(buf, std::size(buf), L"%.0f MHz", mhz);
    }
    return buf;
}

std::wstring FormatTempC(double celsius) {
    wchar_t buf[32];
    std::swprintf(buf, std::size(buf), L"%.0f°C", celsius);
    return buf;
}

std::wstring FormatWatts(double watts, int decimals) {
    wchar_t buf[32];
    std::swprintf(buf, std::size(buf), L"%.*f W", decimals, watts);
    return buf;
}

} // namespace byteon
