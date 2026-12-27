#include "TrayIconManager.h"
#include "../../resources/resource.h"
#include "../core/WinUtils.h"

namespace byteon {

namespace {
constexpr const wchar_t* kTrayWndClass = L"ByteOnTrayMessageWindowClass";
}

TrayIconManager::~TrayIconManager() {
    Destroy();
}

bool TrayIconManager::Create(HINSTANCE hInst) {
    if (hwnd_) return true;
    hInst_ = hInst;
    taskbarCreatedMsg_ = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = TrayIconManager::WndProc;
    wc.hInstance = hInst_;
    wc.lpszClassName = kTrayWndClass;
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(0, kTrayWndClass, L"ByteOn Tray Host", 0, 0, 0, 0, 0,
        nullptr, nullptr, hInst_, this);
    if (!hwnd_) return false;

    RegisterTrayIcon();
    return true;
}

void TrayIconManager::Destroy() {
    if (iconAdded_ && hwnd_) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd_;
        nid.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        iconAdded_ = false;
    }
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void TrayIconManager::SetCallbacks(
    std::function<void(UINT)> onCommand,
    std::function<void(std::vector<std::pair<std::string, std::string>>&,
                       std::vector<std::pair<std::string, std::string>>&)> onMenuPopulate) {
    onCommand_ = std::move(onCommand);
    onMenuPopulate_ = std::move(onMenuPopulate);
}

void TrayIconManager::RegisterTrayIcon() {
    if (!hwnd_) return;
    lastSystemLight_ = IsSystemUsesLightTheme();
    UINT iconRes = lastSystemLight_ ? IDI_BYTEON_TRAY_LIGHT : IDI_BYTEON_TRAY_DARK;

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = kTrayCallbackMsg;
    nid.hIcon = static_cast<HICON>(LoadImageW(hInst_, MAKEINTRESOURCEW(iconRes), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    wcscpy_s(nid.szTip, L"ByteOn – System Monitor");

    iconAdded_ = (Shell_NotifyIconW(NIM_ADD, &nid) != FALSE);
    if (nid.hIcon) DestroyIcon(nid.hIcon);
}

void TrayIconManager::RefreshIconForSystemTheme() {
    if (!hwnd_ || !iconAdded_) return;
    bool curLight = IsSystemUsesLightTheme();
    if (curLight == lastSystemLight_) return;
    lastSystemLight_ = curLight;
    UINT iconRes = curLight ? IDI_BYTEON_TRAY_LIGHT : IDI_BYTEON_TRAY_DARK;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = 1;
    nid.uFlags = NIF_ICON;
    nid.hIcon = static_cast<HICON>(LoadImageW(hInst_, MAKEINTRESOURCEW(iconRes), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    Shell_NotifyIconW(NIM_MODIFY, &nid);
    if (nid.hIcon) DestroyIcon(nid.hIcon);
}

void TrayIconManager::Update(
    const std::shared_ptr<const SystemSnapshot>& snap,
    const AppConfig& cfg,
    const ThemeDefinition& theme) {
    snap_ = snap;
    cfg_ = cfg;
    theme_ = theme;
    if (!hwnd_ || !iconAdded_ || !snap_) return;

    std::wstring tip = L"ByteOn • CPU " + FormatPercent(snap_->cpu.utilizationPct, 0) +
        L" • RAM " + FormatPercent(snap_->memory.utilizationPct, 0) +
        L" • ↓" + FormatSpeed(snap_->network.downBytesPerSec, true);
    if (snap_->battery.present) {
        tip += L" • BAT " + FormatPercent(snap_->battery.percentage, 0);
    }
    if (tip.size() >= 127) tip.resize(127);

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = 1;
    nid.uFlags = NIF_TIP;
    wcscpy_s(nid.szTip, tip.c_str());
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void TrayIconManager::ShowBalloonAlert(const std::wstring& title, const std::wstring& message) {
    if (!hwnd_ || !iconAdded_) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = 1;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_WARNING | NIIF_NOSOUND;
    std::wstring t = title.substr(0, 62);
    std::wstring m = message.substr(0, 250);
    wcscpy_s(nid.szInfoTitle, t.c_str());
    wcscpy_s(nid.szInfo, m.c_str());
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void TrayIconManager::ShowContextMenu() {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    if (snap_) {
        std::wstring status = L"CPU " + FormatPercent(snap_->cpu.utilizationPct, 0) +
            L"  |  RAM " + FormatBytes(snap_->memory.usedBytes, 1) +
            L"  |  ↓" + FormatSpeed(snap_->network.downBytesPerSec, true);
        AppendMenuW(menu, MF_STRING | MF_DISABLED, 0, status.c_str());
        if (snap_->battery.present) {
            std::wstring bat = L"Battery: " + FormatPercent(snap_->battery.percentage, 0) +
                (snap_->battery.acOnline ? L" (AC)" : L" (On Battery)");
            AppendMenuW(menu, MF_STRING, CmdBatteryDetails, bat.c_str());
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }

    AppendMenuW(menu, MF_STRING, CmdShowDashboard, L"Open ByteOn Dashboard");
    AppendMenuW(menu, MF_STRING | (cfg_.taskbar.enabled ? MF_CHECKED : 0), CmdToggleTaskbar, L"Show Taskbar Monitor");
    AppendMenuW(menu, MF_STRING | (cfg_.floating.enabled ? MF_CHECKED : 0), CmdToggleFloating, L"Show Floating Monitor");

    std::vector<std::pair<std::string, std::string>> profiles, themes;
    if (onMenuPopulate_) onMenuPopulate_(profiles, themes);

    if (!profiles.empty()) {
        HMENU pMenu = CreatePopupMenu();
        for (size_t i = 0; i < profiles.size() && i < 20; ++i) {
            UINT f = MF_STRING | (profiles[i].first == cfg_.activeProfileId ? MF_CHECKED : 0);
            AppendMenuW(pMenu, f, CmdProfileBase + static_cast<UINT>(i), Utf8ToWide(profiles[i].second).c_str());
        }
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(pMenu), L"Profiles");
    }

    if (!themes.empty()) {
        HMENU tMenu = CreatePopupMenu();
        for (size_t i = 0; i < themes.size() && i < 32; ++i) {
            UINT f = MF_STRING | (themes[i].first == theme_.id ? MF_CHECKED : 0);
            AppendMenuW(tMenu, f, CmdThemeBase + static_cast<UINT>(i), Utf8ToWide(themes[i].second).c_str());
        }
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(tMenu), L"Themes");
    }

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (cfg_.general.startWithWindows ? MF_CHECKED : 0), CmdToggleStartWithWindows, L"Start with Windows");
    AppendMenuW(menu, MF_STRING | (cfg_.general.startMinimized ? MF_CHECKED : 0), CmdToggleStartMinimized, L"Start Minimized");
    AppendMenuW(menu, MF_STRING, CmdMuteAlerts, L"Mute Alerts for 1 Hour");
    AppendMenuW(menu, MF_STRING, CmdOpenSettings, L"Settings...");
    AppendMenuW(menu, MF_STRING, CmdExit, L"Exit ByteOn");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd_);
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);

    if (cmd != 0 && onCommand_) {
        onCommand_(cmd);
    }
}

LRESULT CALLBACK TrayIconManager::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* self = static_cast<TrayIconManager*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    }
    auto* self = reinterpret_cast<TrayIconManager*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) return self->HandleMessage(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT TrayIconManager::HandleMessage(UINT msg, WPARAM, LPARAM lParam) {
    if (taskbarCreatedMsg_ != 0 && msg == taskbarCreatedMsg_) {
        iconAdded_ = false;
        RegisterTrayIcon();
        return 0;
    }
    if (msg == kTrayCallbackMsg) {
        if (lParam == WM_LBUTTONUP) {
            if (onCommand_) onCommand_(CmdTogglePopover);
        } else if (lParam == WM_LBUTTONDBLCLK) {
            if (onCommand_) onCommand_(CmdShowDashboard);
        } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
            ShowContextMenu();
        }
        return 0;
    }
    return DefWindowProcW(hwnd_, msg, 0, lParam);
}

} // namespace byteon
