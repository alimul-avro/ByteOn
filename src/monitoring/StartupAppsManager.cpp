#include "StartupAppsManager.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#include <tlhelp32.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <vector>

namespace byteon {

namespace {

constexpr const wchar_t* kRunPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kApprovedRunPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";

bool ReadStartupApprovedState(HKEY root, const std::wstring& valueName, bool& enabledOut) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, kApprovedRunPath, 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    BYTE data[32]{};
    DWORD type = 0;
    DWORD size = sizeof(data);
    LSTATUS st = RegQueryValueExW(hKey, valueName.c_str(), nullptr, &type, data, &size);
    RegCloseKey(hKey);
    if (st != ERROR_SUCCESS || type != REG_BINARY || size < 4) {
        return false;
    }
    // Windows marks 0x02 (and sometimes 0x00 / 0x06) as enabled, odd byte (0x03/0x01) as disabled
    enabledOut = (data[0] == 0x02 || data[0] == 0x00 || data[0] == 0x06);
    return true;
}

bool WriteStartupApprovedState(HKEY root, const std::wstring& valueName, bool enable) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(root, kApprovedRunPath, 0, nullptr, 0, KEY_SET_VALUE | KEY_QUERY_VALUE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    std::array<BYTE, 12> data{};
    DWORD type = 0;
    DWORD size = static_cast<DWORD>(data.size());
    if (RegQueryValueExW(hKey, valueName.c_str(), nullptr, &type, data.data(), &size) != ERROR_SUCCESS || size != 12) {
        data.fill(0);
    }
    data[0] = enable ? 0x02 : 0x03;
    LSTATUS st = RegSetValueExW(hKey, valueName.c_str(), 0, REG_BINARY, data.data(), static_cast<DWORD>(data.size()));
    RegCloseKey(hKey);
    return st == ERROR_SUCCESS;
}

void EnumerateRegRunKey(HKEY root, StartupSource src, const std::wstring& label, std::vector<StartupAppItem>& out) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, kRunPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return;
    }

    DWORD count = 0;
    DWORD maxNameLen = 0;
    DWORD maxValLen = 0;
    if (RegQueryInfoKeyW(hKey, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
            &count, &maxNameLen, &maxValLen, nullptr, nullptr) == ERROR_SUCCESS) {
        std::vector<wchar_t> nameBuf(maxNameLen + 2);
        std::vector<BYTE> valBuf(maxValLen + 4);
        for (DWORD i = 0; i < count; ++i) {
            DWORD nameLen = static_cast<DWORD>(nameBuf.size());
            DWORD valLen = static_cast<DWORD>(valBuf.size());
            DWORD type = 0;
            if (RegEnumValueW(hKey, i, nameBuf.data(), &nameLen, nullptr, &type, valBuf.data(), &valLen) == ERROR_SUCCESS) {
                if (type == REG_SZ || type == REG_EXPAND_SZ) {
                    StartupAppItem item;
                    item.name.assign(nameBuf.data(), nameLen);
                    const wchar_t* cmdPtr = reinterpret_cast<const wchar_t*>(valBuf.data());
                    size_t cmdWchars = valLen / sizeof(wchar_t);
                    while (cmdWchars > 0 && cmdPtr[cmdWchars - 1] == L'\0') --cmdWchars;
                    item.command.assign(cmdPtr, cmdWchars);
                    item.source = src;
                    item.location = label;
                    item.id = label + L":" + item.name;
                    bool approvedEnabled = true;
                    ReadStartupApprovedState(root, item.name, approvedEnabled);
                    item.enabled = approvedEnabled;
                    item.canToggle = (root == HKEY_CURRENT_USER);
                    out.push_back(std::move(item));
                }
            }
        }
    }
    RegCloseKey(hKey);
}

void EnumerateFolder(int csidl, const std::wstring& label, std::vector<StartupAppItem>& out) {
    wchar_t pathBuf[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr, csidl, nullptr, SHGFP_TYPE_CURRENT, pathBuf))) {
        return;
    }
    std::error_code ec;
    std::filesystem::path folder(pathBuf);
    if (!std::filesystem::exists(folder, ec)) return;

    for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
        if (ec) break;
        if (!entry.is_regular_file(ec)) continue;
        std::wstring fname = entry.path().filename().wstring();
        std::wstring lower = fname;
        for (auto& c : lower) c = static_cast<wchar_t>(towlower(c));
        if (lower == L"desktop.ini") continue;

        StartupAppItem item;
        item.name = entry.path().stem().wstring();
        item.command = entry.path().wstring();
        item.location = label;
        item.source = StartupSource::StartupFolder;
        item.id = label + L":" + fname;
        item.enabled = true;
        item.canToggle = false;
        out.push_back(std::move(item));
    }
}

std::wstring ExtractExePath(const std::wstring& command) {
    size_t start = command.find_first_not_of(L" \t");
    if (start == std::wstring::npos) return {};
    std::wstring raw;
    if (command[start] == L'"') {
        const size_t end = command.find(L'"', start + 1);
        raw = command.substr(start + 1, end == std::wstring::npos ? std::wstring::npos : end - start - 1);
    } else {
        const size_t end = command.find_first_of(L" \t", start);
        raw = command.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
    }
    if (raw.empty()) return {};
    wchar_t expanded[1024]{};
    const DWORD n = ExpandEnvironmentStringsW(raw.c_str(), expanded, 1024);
    if (n > 0 && n <= 1024) return std::wstring(expanded);
    return raw;
}

std::wstring LowerFileName(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    std::wstring name = slash == std::wstring::npos ? path : path.substr(slash + 1);
    for (auto& c : name) c = static_cast<wchar_t>(towlower(c));
    return name;
}

std::vector<std::wstring> RunningProcessNames() {
    std::vector<std::wstring> names;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return names;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            std::wstring n = pe.szExeFile;
            for (auto& c : n) c = static_cast<wchar_t>(towlower(c));
            names.push_back(std::move(n));
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return names;
}

} // namespace

StartupImpact StartupAppsManager::ClassifyImpact(uint64_t exeBytes, bool found) {
    if (!found) return StartupImpact::Unknown;
    if (exeBytes >= 20ULL * 1024ULL * 1024ULL) return StartupImpact::High;
    if (exeBytes >= 2ULL * 1024ULL * 1024ULL) return StartupImpact::Medium;
    return StartupImpact::Low;
}

const wchar_t* StartupAppsManager::ImpactLabel(StartupImpact impact) {
    switch (impact) {
    case StartupImpact::High: return L"High";
    case StartupImpact::Medium: return L"Medium";
    case StartupImpact::Low: return L"Low";
    default: return L"Unknown";
    }
}

std::vector<StartupAppItem> StartupAppsManager::Enumerate() {
    std::vector<StartupAppItem> items;
    items.reserve(24);
    EnumerateRegRunKey(HKEY_CURRENT_USER, StartupSource::RegistryCurrentUser, L"HKCU\\Run", items);
    EnumerateRegRunKey(HKEY_LOCAL_MACHINE, StartupSource::RegistryLocalMachine, L"HKLM\\Run", items);
    EnumerateFolder(CSIDL_STARTUP, L"User Startup Folder", items);
    EnumerateFolder(CSIDL_COMMON_STARTUP, L"All Users Startup Folder", items);

    const auto running = RunningProcessNames();
    for (auto& item : items) {
        const std::wstring exe = ExtractExePath(item.command);
        bool found = false;
        if (!exe.empty()) {
            WIN32_FILE_ATTRIBUTE_DATA fad{};
            if (GetFileAttributesExW(exe.c_str(), GetFileExInfoStandard, &fad) &&
                !(fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                item.exeBytes = (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
                found = true;
            }
            const std::wstring lowerName = LowerFileName(exe);
            item.runningNow = std::find(running.begin(), running.end(), lowerName) != running.end();
        }
        item.impact = ClassifyImpact(item.exeBytes, found);
    }

    std::sort(items.begin(), items.end(), [](const StartupAppItem& a, const StartupAppItem& b) {
        return static_cast<int>(a.impact) > static_cast<int>(b.impact) ||
            (a.impact == b.impact && _wcsicmp(a.name.c_str(), b.name.c_str()) < 0);
    });
    return items;
}

bool StartupAppsManager::ToggleStartupApp(const StartupAppItem& item, bool enable, std::wstring& errOut) {
    if (item.source == StartupSource::StartupFolder) {
        errOut = L"Startup folder shortcuts cannot be toggled in-place; remove shortcut manually.";
        return false;
    }
    HKEY root = (item.source == StartupSource::RegistryLocalMachine) ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
    if (!WriteStartupApprovedState(root, item.name, enable)) {
        errOut = (root == HKEY_LOCAL_MACHINE)
            ? L"Administrator privileges are required to modify HKLM startup items."
            : L"Failed to update Windows StartupApproved registry state.";
        return false;
    }
    errOut.clear();
    return true;
}

} // namespace byteon
