#include "StartupManager.h"
#include "WinUtils.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <vector>

namespace byteon {

namespace {
constexpr const wchar_t* kRunSubkey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

std::wstring ReadRunValue(const wchar_t* valueName) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunSubkey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return {};
    }
    DWORD type = 0;
    DWORD size = 0;
    LONG rc = RegQueryValueExW(hKey, valueName, nullptr, &type, nullptr, &size);
    std::wstring out;
    if (rc == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && size > sizeof(wchar_t)) {
        std::vector<wchar_t> buf(size / sizeof(wchar_t) + 1, L'\0');
        if (RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buf.data()), &size) == ERROR_SUCCESS) {
            out = buf.data();
        }
    }
    RegCloseKey(hKey);
    return out;
}
} // namespace

std::wstring StartupManager::BuildCommandLine(const std::wstring& exePath, bool startMinimized) {
    std::wstring cmd = L"\"" + exePath + L"\"";
    if (startMinimized) {
        cmd += L" --minimized";
    }
    return cmd;
}

bool StartupManager::IsEnabled(const wchar_t* valueName) {
    return !ReadRunValue(valueName).empty();
}

bool StartupManager::IsMinimizedFlagSet(const wchar_t* valueName) {
    std::wstring val = ReadRunValue(valueName);
    return !val.empty() && val.find(L"--minimized") != std::wstring::npos;
}

bool StartupManager::SetEnabled(bool enabled, bool startMinimized, const wchar_t* valueName) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunSubkey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    LONG rc = ERROR_SUCCESS;
    if (enabled) {
        std::wstring cmd = BuildCommandLine(GetExecutablePath().wstring(), startMinimized);
        const DWORD bytes = static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t));
        rc = RegSetValueExW(hKey, valueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()), bytes);
    } else {
        rc = RegDeleteValueW(hKey, valueName);
        if (rc == ERROR_FILE_NOT_FOUND) rc = ERROR_SUCCESS;
    }
    RegCloseKey(hKey);
    return rc == ERROR_SUCCESS;
}

} // namespace byteon
