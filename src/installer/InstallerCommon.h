#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#include <filesystem>
#include <string>

namespace byteon_setup {

inline constexpr const wchar_t* kUninstallRegKey =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\ByteOn";
inline constexpr const wchar_t* kRunRegKey =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr const wchar_t* kRunValueName = L"ByteOnSystemMonitor";

inline std::filesystem::path GetDefaultInstallDir() {
    PWSTR p = nullptr;
    std::filesystem::path dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p)) && p) {
        dir = std::filesystem::path(p) / L"Programs" / L"ByteOn";
        CoTaskMemFree(p);
    } else {
        dir = L"C:\\ByteOn";
    }
    return dir;
}

inline std::filesystem::path GetStartMenuShortcutPath() {
    PWSTR p = nullptr;
    std::filesystem::path dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Programs, 0, nullptr, &p)) && p) {
        dir = std::filesystem::path(p) / L"ByteOn System Monitor.lnk";
        CoTaskMemFree(p);
    }
    return dir;
}

inline std::filesystem::path GetUserDataDir() {
    PWSTR p = nullptr;
    std::filesystem::path dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p)) && p) {
        dir = std::filesystem::path(p) / L"ByteOn";
        CoTaskMemFree(p);
    }
    return dir;
}

inline bool CreateStartMenuShortcut(
    const std::filesystem::path& targetExe,
    const std::filesystem::path& lnkPath,
    const std::filesystem::path& workingDir,
    const std::wstring& description) {
    if (lnkPath.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(lnkPath.parent_path(), ec);

    IShellLinkW* psl = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&psl));
    if (FAILED(hr) || !psl) return false;

    psl->SetPath(targetExe.c_str());
    psl->SetWorkingDirectory(workingDir.c_str());
    psl->SetDescription(description.c_str());
    psl->SetIconLocation(targetExe.c_str(), 0);

    IPersistFile* ppf = nullptr;
    hr = psl->QueryInterface(IID_PPV_ARGS(&ppf));
    bool ok = false;
    if (SUCCEEDED(hr) && ppf) {
        ok = SUCCEEDED(ppf->Save(lnkPath.c_str(), TRUE));
        ppf->Release();
    }
    psl->Release();
    return ok;
}

inline void TerminateRunningByteOn() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"ByteOn.exe") == 0) {
                HANDLE hp = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
                if (hp) {
                    TerminateProcess(hp, 0);
                    WaitForSingleObject(hp, 2000);
                    CloseHandle(hp);
                }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
}

} // namespace byteon_setup
