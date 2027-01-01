#include "InstallerCommon.h"
#include "../../resources/resource.h"

#include <commctrl.h>
#include <compressapi.h>
#include <shellapi.h>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace byteon_setup;

namespace {

constexpr int IDC_PATH_EDIT = 1001;
constexpr int IDC_BROWSE_BTN = 1002;
constexpr int IDC_CHK_STARTUP = 1003;
constexpr int IDC_CHK_LAUNCH = 1004;
constexpr int IDC_INSTALL_BTN = 1005;
constexpr int IDC_CANCEL_BTN = 1006;
constexpr int IDC_STATUS_LBL = 1007;
constexpr int IDC_CHK_MINIMIZED = 1008;

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), n);
    return out;
}

bool ExtractEmbeddedPayload(const std::filesystem::path& targetDir, uint64_t& totalKbOut) {
    HRSRC hrsrc = FindResourceW(nullptr, MAKEINTRESOURCEW(201), RT_RCDATA);
    if (!hrsrc) return false;
    HGLOBAL hglob = LoadResource(nullptr, hrsrc);
    if (!hglob) return false;
    const uint8_t* ptr = static_cast<const uint8_t*>(LockResource(hglob));
    DWORD resSz = SizeofResource(nullptr, hrsrc);
    if (!ptr || resSz < 20) return false;

    if (std::memcmp(ptr, "BOPK", 4) != 0) return false;
    uint64_t rawSize = 0;
    uint64_t compSize = 0;
    std::memcpy(&rawSize, ptr + 4, 8);
    std::memcpy(&compSize, ptr + 12, 8);
    if (20 + compSize > resSz) return false;

    DECOMPRESSOR_HANDLE decomp = nullptr;
    if (!CreateDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &decomp)) return false;

    std::vector<uint8_t> raw(static_cast<size_t>(rawSize));
    SIZE_T outSz = 0;
    BOOL ok = Decompress(decomp, ptr + 20, static_cast<SIZE_T>(compSize), raw.data(), raw.size(), &outSz);
    CloseDecompressor(decomp);
    if (!ok || outSz != rawSize) return false;

    size_t pos = 0;
    auto readU32 = [&](uint32_t& v) -> bool {
        if (pos + 4 > raw.size()) return false;
        std::memcpy(&v, raw.data() + pos, 4);
        pos += 4;
        return true;
    };
    auto readU64 = [&](uint64_t& v) -> bool {
        if (pos + 8 > raw.size()) return false;
        std::memcpy(&v, raw.data() + pos, 8);
        pos += 8;
        return true;
    };

    uint32_t fileCount = 0;
    if (!readU32(fileCount)) return false;

    std::error_code ec;
    std::filesystem::create_directories(targetDir, ec);
    totalKbOut = rawSize / 1024;

    for (uint32_t i = 0; i < fileCount; ++i) {
        uint32_t pathLen = 0;
        if (!readU32(pathLen) || pos + pathLen > raw.size()) return false;
        std::string relUtf8(reinterpret_cast<const char*>(raw.data() + pos), pathLen);
        pos += pathLen;

        uint64_t dataLen = 0;
        if (!readU64(dataLen) || pos + dataLen > raw.size()) return false;

        std::filesystem::path dest = targetDir / Utf8ToWide(relUtf8);
        std::filesystem::create_directories(dest.parent_path(), ec);
        std::ofstream ofs(dest, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) return false;
        if (dataLen > 0) {
            ofs.write(reinterpret_cast<const char*>(raw.data() + pos), static_cast<std::streamsize>(dataLen));
        }
        ofs.close();
        if (!ofs.good()) return false;
        pos += static_cast<size_t>(dataLen);
    }
    return true;
}

bool PerformInstall(const std::filesystem::path& installDir, bool startup, bool startMinimized, bool launchAfter, std::wstring& errOut, bool silent = false) {
    TerminateRunningByteOn();

    uint64_t totalKb = 0;
    if (!ExtractEmbeddedPayload(installDir, totalKb)) {
        errOut = L"Failed to extract compressed ByteOn installation payload.";
        return false;
    }

    const std::filesystem::path exePath = installDir / L"ByteOn.exe";
    const std::filesystem::path uninstPath = installDir / L"ByteOnUninstall.exe";

    CreateStartMenuShortcut(exePath, GetStartMenuShortcutPath(), installDir,
        L"ByteOn System Monitor - Every Byte. Every Detail.");

    // Startup registration (optional)
    HKEY hRun = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunRegKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hRun, nullptr) == ERROR_SUCCESS) {
        if (startup) {
            std::wstring cmd = L"\"" + exePath.wstring() + L"\"";
            if (startMinimized) cmd += L" --minimized";
            RegSetValueExW(hRun, kRunValueName, 0, REG_SZ,
                reinterpret_cast<const BYTE*>(cmd.c_str()),
                static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
        } else if (!silent) { // An older ByteOn updates itself silently, and then the choice stays.
            RegDeleteValueW(hRun, kRunValueName);
        }
        RegCloseKey(hRun);
    }

    // Seed initial startup preferences only if config.json does not exist yet (preserve existing config on upgrade)
    std::error_code ec;
    const auto dataDir = GetUserDataDir();
    if (!dataDir.empty()) {
        const auto cfgPath = dataDir / L"config.json";
        if (!std::filesystem::exists(cfgPath, ec) && (startup || startMinimized)) {
            std::filesystem::create_directories(dataDir, ec);
            std::ofstream cfgOut(cfgPath, std::ios::binary | std::ios::trunc);
            if (cfgOut.is_open()) {
                cfgOut << "{\n  \"general\": {\n    \"startWithWindows\": "
                       << (startup ? "true" : "false")
                       << ",\n    \"startMinimized\": "
                       << (startMinimized ? "true" : "false")
                       << "\n  }\n}\n";
            }
        }
    }

    // Add/Remove Programs Uninstall registration (upgrades cleanly preserve %LOCALAPPDATA%\ByteOn config)
    HKEY hUn = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kUninstallRegKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hUn, nullptr) == ERROR_SUCCESS) {
        auto setStr = [&](const wchar_t* name, const std::wstring& val) {
            RegSetValueExW(hUn, name, 0, REG_SZ,
                reinterpret_cast<const BYTE*>(val.c_str()),
                static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t)));
        };
        setStr(L"DisplayName", L"ByteOn – System Monitor");
        setStr(L"DisplayVersion", BYTEON_VERSION_WSTR);
        setStr(L"Publisher", L"ByteOn");
        setStr(L"DisplayIcon", exePath.wstring() + L",0");
        setStr(L"InstallLocation", installDir.wstring());
        setStr(L"UninstallString", L"\"" + uninstPath.wstring() + L"\"");
        setStr(L"QuietUninstallString", L"\"" + uninstPath.wstring() + L"\" /S");
        DWORD noModify = 1;
        DWORD estSize = static_cast<DWORD>(totalKb);
        RegSetValueExW(hUn, L"NoModify", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&noModify), sizeof(noModify));
        RegSetValueExW(hUn, L"NoRepair", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&noModify), sizeof(noModify));
        RegSetValueExW(hUn, L"EstimatedSize", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&estSize), sizeof(estSize));
        RegCloseKey(hUn);
    }

    if (launchAfter) {
        ShellExecuteW(nullptr, L"open", exePath.c_str(),
            startMinimized ? L"--minimized" : nullptr,
            installDir.c_str(), SW_SHOWNORMAL);
    }
    return true;
}

// Replaces the files of an installed or portable ByteOn and changes nothing else. When
// anything fails, the old files stay.
bool PerformUpdate(const std::filesystem::path& installDir, DWORD waitFor) {
    if (HANDLE old = OpenProcess(SYNCHRONIZE, FALSE, waitFor)) {
        const DWORD r = WaitForSingleObject(old, 60000);
        CloseHandle(old);
        if (r != WAIT_OBJECT_0) return false;
    }
    const auto with = [](const std::filesystem::path& p, const wchar_t* ending) { return std::filesystem::path(p.wstring() + ending); };
    const auto move = [](const std::filesystem::path& from, const std::filesystem::path& to) {
        // A virus scanner may hold a new file for a moment.
        for (int i = 0; i < 20; ++i) {
            if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
            Sleep(100);
        }
        return false;
    };
    std::error_code ec;
    const auto fresh = installDir / L".update";
    std::filesystem::remove_all(fresh, ec);
    uint64_t kb = 0;
    bool ok = ExtractEmbeddedPayload(fresh, kb);
    if (std::filesystem::exists(installDir / L"portable.flag", ec)) std::filesystem::remove(fresh / L"ByteOnUninstall.exe", ec);
    std::vector<std::filesystem::path> files;
    for (std::filesystem::recursive_directory_iterator i(fresh, ec), end; ok && !ec && i != end; i.increment(ec)) {
        if (i->is_regular_file()) files.push_back(i->path().lexically_relative(fresh));
    }
    ok = ok && !ec && !files.empty();
    size_t done = 0;
    for (; ok && done < files.size(); ++done) {
        const auto to = installDir / files[done];
        std::filesystem::create_directories(to.parent_path(), ec);
        const bool had = std::filesystem::exists(to, ec);
        if (had && !move(to, with(to, L".old"))) {
            ok = false;
        } else if (!move(fresh / files[done], to)) {
            if (had) move(with(to, L".old"), to);
            ok = false;
        }
        if (!ok) break;
    }
    while (!ok && done > 0) {
        const auto to = installDir / files[--done];
        if (std::filesystem::exists(with(to, L".old"), ec)) move(with(to, L".old"), to);
        else std::filesystem::remove(to, ec); // It is new in this version.
    }
    for (const auto& f : files) std::filesystem::remove(with(installDir / f, L".old"), ec);
    std::filesystem::remove_all(fresh, ec);

    HKEY key = nullptr;
    if (ok && RegOpenKeyExW(HKEY_CURRENT_USER, kUninstallRegKey, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
        wchar_t where[MAX_PATH * 4]{};
        DWORD size = sizeof(where);
        if (RegGetValueW(key, nullptr, L"InstallLocation", RRF_RT_REG_SZ, nullptr, where, &size) == ERROR_SUCCESS &&
            std::filesystem::equivalent(where, installDir, ec)) {
            RegSetValueExW(key, L"DisplayVersion", 0, REG_SZ, reinterpret_cast<const BYTE*>(BYTEON_VERSION_WSTR), sizeof(BYTEON_VERSION_WSTR));
        }
        RegCloseKey(key);
    }
    return ok;
}

struct SetupUiState {
    HFONT fontTitle = nullptr;
    HFONT fontUi = nullptr;
    HWND editPath = nullptr;
    HWND chkStartup = nullptr;
    HWND chkMinimized = nullptr;
    HWND chkLaunch = nullptr;
    HWND lblStatus = nullptr;
    std::filesystem::path installDir;
};

LRESULT CALLBACK SetupWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* st = reinterpret_cast<SetupUiState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_CREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        st = static_cast<SetupUiState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

        st->fontTitle = CreateFontW(-22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        st->fontUi = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");

        HWND hTitle = CreateWindowW(L"STATIC", L"ByteOn – System Monitor Setup",
            WS_CHILD | WS_VISIBLE, 24, 18, 460, 28, hwnd, nullptr, nullptr, nullptr);
        SendMessageW(hTitle, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontTitle), TRUE);

        HWND hSub = CreateWindowW(L"STATIC",
            L"Every Byte. Every Detail.  •  Version " BYTEON_VERSION_WSTR L" (x64, Zero Drivers)",
            WS_CHILD | WS_VISIBLE, 24, 48, 460, 20, hwnd, nullptr, nullptr, nullptr);
        SendMessageW(hSub, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontUi), TRUE);

        HWND hDirLbl = CreateWindowW(L"STATIC", L"Installation Folder:",
            WS_CHILD | WS_VISIBLE, 24, 86, 200, 20, hwnd, nullptr, nullptr, nullptr);
        SendMessageW(hDirLbl, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontUi), TRUE);

        st->editPath = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", st->installDir.c_str(),
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 24, 110, 366, 26, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PATH_EDIT)), nullptr, nullptr);
        SendMessageW(st->editPath, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontUi), TRUE);

        HWND hBrowse = CreateWindowW(L"BUTTON", L"Browse...",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 398, 109, 86, 28, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BROWSE_BTN)), nullptr, nullptr);
        SendMessageW(hBrowse, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontUi), TRUE);

        st->chkStartup = CreateWindowW(L"BUTTON", L"Start ByteOn automatically when Windows starts",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 24, 150, 440, 24, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CHK_STARTUP)), nullptr, nullptr);
        SendMessageW(st->chkStartup, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontUi), TRUE);

        st->chkMinimized = CreateWindowW(L"BUTTON", L"Start minimized to tray (keep taskbar monitor active)",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 24, 178, 440, 24, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CHK_MINIMIZED)), nullptr, nullptr);
        SendMessageW(st->chkMinimized, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontUi), TRUE);
        SendMessageW(st->chkMinimized, BM_SETCHECK, BST_CHECKED, 0);

        st->chkLaunch = CreateWindowW(L"BUTTON", L"Launch ByteOn – System Monitor after installation",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 24, 206, 440, 24, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CHK_LAUNCH)), nullptr, nullptr);
        SendMessageW(st->chkLaunch, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontUi), TRUE);
        SendMessageW(st->chkLaunch, BM_SETCHECK, BST_CHECKED, 0);

        st->lblStatus = CreateWindowW(L"STATIC",
            L"Existing configuration is preserved automatically during upgrades.",
            WS_CHILD | WS_VISIBLE, 24, 244, 460, 20, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_STATUS_LBL)), nullptr, nullptr);
        SendMessageW(st->lblStatus, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontUi), TRUE);

        HWND hInst = CreateWindowW(L"BUTTON", L"Install",
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 286, 282, 96, 32, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_INSTALL_BTN)), nullptr, nullptr);
        SendMessageW(hInst, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontUi), TRUE);

        HWND hCanc = CreateWindowW(L"BUTTON", L"Cancel",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 390, 282, 94, 32, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CANCEL_BTN)), nullptr, nullptr);
        SendMessageW(hCanc, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontUi), TRUE);
        return 0;
    }

    case WM_COMMAND: {
        if (!st) break;
        const int id = LOWORD(wParam);
        if (id == IDC_CANCEL_BTN) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (id == IDC_BROWSE_BTN) {
            BROWSEINFOW bi{};
            bi.hwndOwner = hwnd;
            bi.lpszTitle = L"Select ByteOn installation folder:";
            bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
            PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
            if (pidl) {
                wchar_t buf[MAX_PATH]{};
                if (SHGetPathFromIDListW(pidl, buf)) {
                    SetWindowTextW(st->editPath, (std::filesystem::path(buf) / L"ByteOn").c_str());
                }
                CoTaskMemFree(pidl);
            }
            return 0;
        }
        if (id == IDC_INSTALL_BTN) {
            wchar_t pathBuf[MAX_PATH * 2]{};
            GetWindowTextW(st->editPath, pathBuf, static_cast<DWORD>(std::size(pathBuf)));
            bool startup = (SendMessageW(st->chkStartup, BM_GETCHECK, 0, 0) == BST_CHECKED);
            bool minimized = (SendMessageW(st->chkMinimized, BM_GETCHECK, 0, 0) == BST_CHECKED);
            bool launch = (SendMessageW(st->chkLaunch, BM_GETCHECK, 0, 0) == BST_CHECKED);
            SetWindowTextW(st->lblStatus, L"Installing ByteOn...");
            UpdateWindow(hwnd);
            std::wstring err;
            if (PerformInstall(pathBuf, startup, minimized, launch, err)) {
                MessageBoxW(hwnd, L"ByteOn – System Monitor installed successfully!", L"ByteOn Setup", MB_OK | MB_ICONINFORMATION);
                DestroyWindow(hwnd);
            } else {
                MessageBoxW(hwnd, err.c_str(), L"ByteOn Setup Error", MB_OK | MB_ICONERROR);
            }
            return 0;
        }
        break;
    }

    case WM_DESTROY:
        if (st) {
            if (st->fontTitle) DeleteObject(st->fontTitle);
            if (st->fontUi) DeleteObject(st->fontUi);
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    InitCommonControls();

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool silent = false;
    bool startup = false;
    bool startMinimized = true;
    bool noLaunch = false;
    bool update = false;
    DWORD waitFor = 0;
    std::filesystem::path installDir = GetDefaultInstallDir();

    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"/S" || a == L"-S" || a == L"--silent") silent = true;
        else if (a == L"/STARTUP") startup = true;
        else if (a == L"/MINIMIZED") startMinimized = true;
        else if (a == L"/NOMINIMIZED") startMinimized = false;
        else if (a == L"/NOSTART") noLaunch = true;
        else if (a == L"/UPDATE") update = true;
        else if (a.rfind(L"/WAIT=", 0) == 0) waitFor = std::wcstoul(a.c_str() + 6, nullptr, 10);
        else if (a.rfind(L"/D=", 0) == 0 && a.size() > 3) installDir = a.substr(3);
    }
    if (argv) LocalFree(argv);

    if (update) {
        const bool ok = PerformUpdate(installDir, waitFor);
        // The new version, or the old one when the update failed.
        if (!noLaunch) {
            ShellExecuteW(nullptr, L"open", (installDir / L"ByteOn.exe").c_str(),
                startMinimized ? L"--minimized" : nullptr, installDir.c_str(), SW_SHOWNORMAL);
        }
        CoUninitialize();
        return ok ? 0 : 1;
    }

    if (silent) {
        std::wstring err;
        bool ok = PerformInstall(installDir, startup, startMinimized, !noLaunch, err, true);
        CoUninitialize();
        return ok ? 0 : 1;
    }

    SetupUiState st;
    st.installDir = installDir;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = SetupWndProc;
    wc.hInstance = hInst;
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"ByteOnSetupWizardClass";
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_BYTEON_INSTALLER));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    RECT wa{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    const int w = 524;
    const int h = 370;
    HWND hwnd = CreateWindowExW(
        0,
        L"ByteOnSetupWizardClass",
        L"ByteOn – System Monitor Setup",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        wa.left + ((wa.right - wa.left) - w) / 2,
        wa.top + ((wa.bottom - wa.top) - h) / 2,
        w, h,
        nullptr, nullptr, hInst, &st);

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    return 0;
}
