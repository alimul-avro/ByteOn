#include "InstallerCommon.h"
#include <shellapi.h>
#include <string>
#include <vector>

using namespace byteon_setup;

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool silent = false;
    bool purgeConfig = false;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"/S" || a == L"-S" || a == L"--silent") silent = true;
        else if (a == L"--purge") purgeConfig = true;
    }
    if (argv) LocalFree(argv);

    if (!silent) {
        int res = MessageBoxW(
            nullptr,
            L"Uninstall ByteOn – System Monitor?\n\n"
            L"Your saved profiles, custom themes, and monitoring history in AppData will be preserved.",
            L"ByteOn Uninstaller",
            MB_YESNO | MB_ICONQUESTION);
        if (res != IDYES) return 0;
    }

    TerminateRunningByteOn();

    wchar_t selfBuf[MAX_PATH * 2]{};
    GetModuleFileNameW(nullptr, selfBuf, static_cast<DWORD>(std::size(selfBuf)));
    std::filesystem::path selfPath(selfBuf);
    std::filesystem::path installDir = selfPath.parent_path();

    // Remove Start Menu shortcut
    std::error_code ec;
    auto lnk = GetStartMenuShortcutPath();
    if (!lnk.empty()) std::filesystem::remove(lnk, ec);

    // Remove Startup Run entry
    HKEY hRun = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegKey, 0, KEY_SET_VALUE, &hRun) == ERROR_SUCCESS) {
        RegDeleteValueW(hRun, kRunValueName);
        RegCloseKey(hRun);
    }

    // Remove Add/Remove Programs Uninstall key
    RegDeleteTreeW(HKEY_CURRENT_USER, kUninstallRegKey);

    // Remove installed files (except self which is deleted asynchronously below)
    const wchar_t* filesToRemove[] = {
        L"ByteOn.exe",
        L"LICENSE",
        L"THIRD_PARTY_NOTICES.md",
        L"README.md"
    };
    for (const wchar_t* f : filesToRemove) {
        std::filesystem::remove(installDir / f, ec);
    }
    std::filesystem::remove_all(installDir / L"branding", ec);

    if (purgeConfig) {
        auto dataDir = GetUserDataDir();
        if (!dataDir.empty()) std::filesystem::remove_all(dataDir, ec);
    }

    // Schedule clean self-deletion + directory removal
    std::wstring cmd = L"cmd.exe /c ping 127.0.0.1 -n 2 >nul & del /f /q \"" + selfPath.wstring() +
                       L"\" & rmdir \"" + installDir.wstring() + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }

    if (!silent) {
        MessageBoxW(nullptr, L"ByteOn – System Monitor has been uninstalled.", L"ByteOn Uninstaller", MB_OK | MB_ICONINFORMATION);
    }
    return 0;
}
