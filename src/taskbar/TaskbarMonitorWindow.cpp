#include "TaskbarMonitorWindow.h"
#include "../core/Logger.h"
#include "../core/WinUtils.h"

#include <shellapi.h>
#include <windowsx.h>
#include <algorithm>

namespace byteon {

namespace {
constexpr const wchar_t* kTaskbarWndClass = L"ByteOnTaskbarMonitorClass";
}

TaskbarMonitorWindow::~TaskbarMonitorWindow() {
    Destroy();
}

bool TaskbarMonitorWindow::Create(HINSTANCE hInst) {
    hInst_ = hInst;
    taskbarCreatedMsg_ = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = TaskbarMonitorWindow::WndProc;
    wc.hInstance = hInst_;
    wc.lpszClassName = kTaskbarWndClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    RegisterClassExW(&wc);

    tooltip_.Create(hInst_);
    EnsureWindowMode();
    return hwnd_ != nullptr;
}

void TaskbarMonitorWindow::Destroy() {
    tooltip_.Destroy();
    if (hwnd_) {
        KillTimer(hwnd_, kAnimTimerId);
        KillTimer(hwnd_, kZOrderTimerId);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void TaskbarMonitorWindow::SetCallbacks(
    ActionCallback onAction,
    CommandCallback onCommand,
    std::function<void(std::vector<std::pair<std::string, std::string>>& profiles,
                       std::vector<std::pair<std::string, std::string>>& themes)> onMenuPopulate) {
    onAction_ = std::move(onAction);
    onCommand_ = std::move(onCommand);
    onMenuPopulate_ = std::move(onMenuPopulate);
}

void TaskbarMonitorWindow::EnsureWindowMode() {
    shellTrayWnd_ = FindWindowW(L"Shell_TrayWnd", nullptr);
    trayNotifyWnd_ = shellTrayWnd_ ? FindWindowExW(shellTrayWnd_, nullptr, L"TrayNotifyWnd", nullptr) : nullptr;

    bool wantEmbedded = false;
    if (cfg_.taskbar.integrationMode == TaskbarIntegrationMode::EmbeddedChild) {
        wantEmbedded = (shellTrayWnd_ != nullptr);
    } else if (cfg_.taskbar.integrationMode == TaskbarIntegrationMode::Auto) {
        // Windows 10 classic taskbar supports direct child parenting cleanly;
        // Windows 11 XAML taskbar works reliably with DockedOverlay layered popup.
        wantEmbedded = (!GetWindowsVersion().isWindows11 && shellTrayWnd_ != nullptr);
    }

    if (hwnd_ && wantEmbedded == usingEmbedded_) {
        return;
    }

    if (hwnd_) {
        KillTimer(hwnd_, kAnimTimerId);
        KillTimer(hwnd_, kZOrderTimerId);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }

    usingEmbedded_ = wantEmbedded;
    if (usingEmbedded_) {
        hwnd_ = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            kTaskbarWndClass,
            L"ByteOn Taskbar Monitor",
            WS_CHILD | WS_CLIPSIBLINGS,
            0, 0, 200, 40,
            shellTrayWnd_, nullptr, hInst_, this);
    } else {
        hwnd_ = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
            kTaskbarWndClass,
            L"ByteOn Taskbar Monitor",
            WS_POPUP,
            0, 0, 200, 40,
            nullptr, nullptr, hInst_, this);
    }

    if (hwnd_) {
        // Periodic lightweight visibility/Z-order guard (handles fullscreen & explorer taskbar Z-order)
        SetTimer(hwnd_, kZOrderTimerId, 500, nullptr);
        LOG_INFO("TaskbarWnd", usingEmbedded_ ? "Created in EmbeddedChild mode" : "Created in DockedOverlay mode");
    }
}

void TaskbarMonitorWindow::UpdateState(
    const std::shared_ptr<const SystemSnapshot>& snap,
    const AppConfig& cfg,
    const ThemeDefinition& theme) {
    const bool modeChanged = (cfg.taskbar.integrationMode != cfg_.taskbar.integrationMode);
    snapshot_ = snap;
    cfg_ = cfg;
    theme_ = theme;

    if (modeChanged) {
        EnsureWindowMode();
    }

    tooltip_.UpdateData(snapshot_, theme_, cfg_.typography, cfg_.tooltip, cfg_.animations);
    RefreshPositionAndRender(true);
}

bool TaskbarMonitorWindow::IsFullscreenAppActive() const {
    if (!cfg_.taskbar.hideInFullscreen) return false;
    QUERY_USER_NOTIFICATION_STATE quns = QUNS_ACCEPTS_NOTIFICATIONS;
    if (SUCCEEDED(SHQueryUserNotificationState(&quns))) {
        if (quns == QUNS_RUNNING_D3D_FULL_SCREEN || quns == QUNS_PRESENTATION_MODE) {
            return true;
        }
    }
    HWND fg = GetForegroundWindow();
    if (!fg || fg == shellTrayWnd_ || fg == hwnd_) return false;
    wchar_t cls[64]{};
    GetClassNameW(fg, cls, 64);
    if (wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Progman") == 0) return false;

    RECT fgRc{};
    if (!GetWindowRect(fg, &fgRc)) return false;
    HMONITOR mon = MonitorFromWindow(shellTrayWnd_ ? shellTrayWnd_ : hwnd_, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) return false;

    return fgRc.left <= mi.rcMonitor.left &&
           fgRc.top <= mi.rcMonitor.top &&
           fgRc.right >= mi.rcMonitor.right &&
           fgRc.bottom >= mi.rcMonitor.bottom;
}

void TaskbarMonitorWindow::RefreshPositionAndRender(bool forceReposition) {
    if (!hwnd_) return;
    if (!cfg_.taskbar.enabled || !snapshot_) {
        ShowWindow(hwnd_, SW_HIDE);
        tooltip_.Hide();
        return;
    }
    if (!usingEmbedded_ && IsFullscreenAppActive()) {
        ShowWindow(hwnd_, SW_HIDE);
        tooltip_.Hide();
        return;
    }

    if (!shellTrayWnd_ || !IsWindow(shellTrayWnd_)) {
        shellTrayWnd_ = FindWindowW(L"Shell_TrayWnd", nullptr);
        trayNotifyWnd_ = shellTrayWnd_ ? FindWindowExW(shellTrayWnd_, nullptr, L"TrayNotifyWnd", nullptr) : nullptr;
    }

    const UINT dpi = GetDpiForWindowSafe(shellTrayWnd_ ? shellTrayWnd_ : hwnd_);
    const float dpiScale = static_cast<float>(dpi) / 96.0f;

    RECT trayRc{};
    if (shellTrayWnd_ && GetWindowRect(shellTrayWnd_, &trayRc)) {
        // Compute available taskbar height
    } else {
        trayRc = RECT{0, 0, GetSystemMetrics(SM_CXSCREEN), static_cast<LONG>(48 * dpiScale)};
    }
    const int taskbarPxH = std::max(28, static_cast<int>(trayRc.bottom - trayRc.top));
    const float desiredDipH = (cfg_.taskbar.heightOverridePx > 0)
        ? static_cast<float>(cfg_.taskbar.heightOverridePx)
        : std::max(26.0f, (static_cast<float>(taskbarPxH) / dpiScale) - 6.0f);

    const auto measured = TaskbarRenderer::Measure(desiredDipH, *snapshot_, cfg_);
    const int pxW = std::max(32, static_cast<int>(measured.widthDip * dpiScale + 0.5f));
    const int pxH = std::max(24, static_cast<int>(measured.heightDip * dpiScale + 0.5f));

    if (forceReposition || pxW != lastPxW_ || pxH != lastPxH_) {
        UpdatePosition(pxW, pxH);
    }

    if (!surface_.Resize(pxW, pxH, static_cast<float>(dpi))) return;
    ID2D1DCRenderTarget* rt = surface_.BeginDraw();
    if (!rt) return;

    auto layoutRes = TaskbarRenderer::Render(
        rt,
        static_cast<float>(pxW) / dpiScale,
        static_cast<float>(pxH) / dpiScale,
        *snapshot_,
        cfg_,
        theme_,
        &hoverEngine_,
        true);
    hitBoxes_ = std::move(layoutRes.hitBoxes);

    surface_.EndDraw();

    if (!IsWindowVisible(hwnd_)) {
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    }
    if (usingEmbedded_) {
        surface_.Present(hwnd_, lastPosX_, lastPosY_, 255);
    } else {
        SetWindowPos(hwnd_, HWND_TOPMOST, lastPosX_, lastPosY_, pxW, pxH, SWP_NOACTIVATE);
        surface_.Present(hwnd_, lastPosX_, lastPosY_, 255);
    }
}

void TaskbarMonitorWindow::UpdatePosition(int desiredPxW, int desiredPxH) {
    RECT rcTray{};
    if (!shellTrayWnd_ || !GetWindowRect(shellTrayWnd_, &rcTray)) {
        HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(mon, &mi);
        rcTray = RECT{mi.rcMonitor.left, mi.rcMonitor.bottom - 48, mi.rcMonitor.right, mi.rcMonitor.bottom};
    }

    RECT rcNotify{};
    bool hasNotify = (trayNotifyWnd_ && IsWindow(trayNotifyWnd_) && GetWindowRect(trayNotifyWnd_, &rcNotify));
    if (!hasNotify || rcNotify.left <= rcTray.left) {
        // Fallback reserve for system tray area
        const UINT dpi = GetDpiForWindowSafe(shellTrayWnd_);
        const int fallbackNotify = static_cast<int>(180.0f * static_cast<float>(dpi) / 96.0f);
        rcNotify = RECT{rcTray.right - fallbackNotify, rcTray.top, rcTray.right, rcTray.bottom};
    }

    const UINT dpi = GetDpiForWindowSafe(shellTrayWnd_);
    const float dpiScale = static_cast<float>(dpi) / 96.0f;
    const int margin = static_cast<int>(8.0f * dpiScale);
    const int offsetX = static_cast<int>(cfg_.taskbar.offsetXPx * dpiScale);
    const int offsetY = static_cast<int>(cfg_.taskbar.offsetYPx * dpiScale);

    int x = 0;
    if (cfg_.taskbar.position == TaskbarPosition::Left) {
        x = rcTray.left + margin + offsetX;
    } else {
        // AutoRight or Right: dock just left of TrayNotifyWnd
        x = rcNotify.left - desiredPxW - margin + offsetX;
    }
    x = std::clamp(x, static_cast<int>(rcTray.left + 4), static_cast<int>(rcTray.right - desiredPxW - 4));

    int y = rcTray.top + ((rcTray.bottom - rcTray.top) - desiredPxH) / 2 + offsetY;
    y = std::clamp(y, static_cast<int>(rcTray.top), static_cast<int>(rcTray.bottom - desiredPxH));

    if (usingEmbedded_ && shellTrayWnd_) {
        lastPosX_ = x - rcTray.left;
        lastPosY_ = y - rcTray.top;
        SetWindowPos(hwnd_, HWND_TOP, lastPosX_, lastPosY_, desiredPxW, desiredPxH, SWP_NOACTIVATE);
    } else {
        lastPosX_ = x;
        lastPosY_ = y;
        SetWindowPos(hwnd_, HWND_TOPMOST, lastPosX_, lastPosY_, desiredPxW, desiredPxH, SWP_NOACTIVATE);
    }
    lastPxW_ = desiredPxW;
    lastPxH_ = desiredPxH;
}

std::optional<MetricKind> TaskbarMonitorWindow::HitTest(int clientX, int clientY) const {
    const UINT dpi = GetDpiForWindowSafe(hwnd_);
    const float dpiScale = static_cast<float>(dpi) / 96.0f;
    const float dx = static_cast<float>(clientX) / dpiScale;
    const float dy = static_cast<float>(clientY) / dpiScale;
    for (const auto& hb : hitBoxes_) {
        if (dx >= hb.rect.left && dx <= hb.rect.right &&
            dy >= hb.rect.top && dy <= hb.rect.bottom) {
            return hb.kind;
        }
    }
    return std::nullopt;
}

RECT TaskbarMonitorWindow::GetModuleScreenRect(MetricKind kind) const {
    const UINT dpi = GetDpiForWindowSafe(hwnd_);
    const float dpiScale = static_cast<float>(dpi) / 96.0f;
    RECT wndRc{};
    GetWindowRect(hwnd_, &wndRc);
    for (const auto& hb : hitBoxes_) {
        if (hb.kind == kind) {
            return RECT{
                wndRc.left + static_cast<LONG>(hb.rect.left * dpiScale),
                wndRc.top + static_cast<LONG>(hb.rect.top * dpiScale),
                wndRc.left + static_cast<LONG>(hb.rect.right * dpiScale),
                wndRc.top + static_cast<LONG>(hb.rect.bottom * dpiScale)
            };
        }
    }
    return wndRc;
}

void TaskbarMonitorWindow::ShowContextMenu(POINT screenPt) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING, CmdOpenDashboard, L"Open ByteOn Dashboard");
    AppendMenuW(menu, MF_STRING, CmdTaskbarSettings, L"Taskbar Module & Layout Settings...");
    AppendMenuW(menu, MF_STRING, CmdOpenThemes, L"Themes & Appearance...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (cfg_.floating.enabled ? MF_CHECKED : 0), CmdToggleFloating, L"Floating Desktop Monitor");
    AppendMenuW(menu, MF_STRING | (cfg_.taskbar.enabled ? MF_CHECKED : 0), CmdToggleTaskbar, L"Show Taskbar Monitor");
    AppendMenuW(menu, MF_STRING | (cfg_.general.startWithWindows ? MF_CHECKED : 0), CmdToggleStartWithWindows, L"Start with Windows");
    AppendMenuW(menu, MF_STRING | (cfg_.general.startMinimized ? MF_CHECKED : 0), CmdToggleStartMinimized, L"Start Minimized");

    std::vector<std::pair<std::string, std::string>> profiles, themes;
    if (onMenuPopulate_) onMenuPopulate_(profiles, themes);

    if (!profiles.empty()) {
        HMENU profMenu = CreatePopupMenu();
        for (size_t i = 0; i < profiles.size() && i < 20; ++i) {
            UINT flags = MF_STRING | (profiles[i].first == cfg_.activeProfileId ? MF_CHECKED : 0);
            AppendMenuW(profMenu, flags, CmdProfileBase + static_cast<UINT>(i), Utf8ToWide(profiles[i].second).c_str());
        }
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(profMenu), L"Switch Profile");
    }

    if (!themes.empty()) {
        HMENU thMenu = CreatePopupMenu();
        for (size_t i = 0; i < themes.size() && i < 32; ++i) {
            UINT flags = MF_STRING | (themes[i].first == theme_.id ? MF_CHECKED : 0);
            AppendMenuW(thMenu, flags, CmdThemeBase + static_cast<UINT>(i), Utf8ToWide(themes[i].second).c_str());
        }
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(thMenu), L"Switch Theme");
    }

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CmdOpenTaskManager, L"Open Windows Task Manager");
    AppendMenuW(menu, MF_STRING, CmdExitApp, L"Exit ByteOn");

    menuOpen_ = true;
    tooltip_.Hide();
    SetForegroundWindow(hwnd_);
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, screenPt.x, screenPt.y, 0, hwnd_, nullptr);
    menuOpen_ = false;
    DestroyMenu(menu);

    if (cmd != 0 && onCommand_) {
        onCommand_(cmd);
    }
}

LRESULT CALLBACK TaskbarMonitorWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* self = static_cast<TaskbarMonitorWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    }
    auto* self = reinterpret_cast<TaskbarMonitorWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) return self->HandleMessage(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT TaskbarMonitorWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (taskbarCreatedMsg_ != 0 && msg == taskbarCreatedMsg_) {
        LOG_INFO("TaskbarWnd", "TaskbarCreated received (Explorer restarted); re-attaching");
        shellTrayWnd_ = nullptr;
        EnsureWindowMode();
        RefreshPositionAndRender(true);
        return 0;
    }

    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;

    case WM_MOUSEMOVE: {
        if (!mouseTracking_) {
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
            TrackMouseEvent(&tme);
            mouseTracking_ = true;
        }
        auto hit = HitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        if (hit != hoverEngine_.GetHovered()) {
            hoverEngine_.SetHovered(hit);
            if (cfg_.monitoring.lowEndMode || !cfg_.animations.enabled) {
                hoverEngine_.Step(1.0f, cfg_.animations);
                RefreshPositionAndRender(false);
            } else {
                lastAnimTick_ = GetTickCount64();
                SetTimer(hwnd_, kAnimTimerId, 16, nullptr);
            }
            if (hit && !menuOpen_) {
                tooltip_.ScheduleShow(*hit, GetModuleScreenRect(*hit));
            } else {
                tooltip_.Hide();
            }
        }
        return 0;
    }

    case WM_MOUSELEAVE: {
        mouseTracking_ = false;
        hoverEngine_.SetHovered(std::nullopt);
        tooltip_.Hide();
        if (cfg_.monitoring.lowEndMode || !cfg_.animations.enabled) {
            hoverEngine_.Step(1.0f, cfg_.animations);
            RefreshPositionAndRender(false);
        } else {
            lastAnimTick_ = GetTickCount64();
            SetTimer(hwnd_, kAnimTimerId, 16, nullptr);
        }
        return 0;
    }

    case WM_LBUTTONUP: {
        auto hit = HitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        MetricKind k = hit.value_or(MetricKind::Cpu);
        if (onAction_) onAction_(cfg_.hover.singleClick, k);
        return 0;
    }

    case WM_LBUTTONDBLCLK: {
        auto hit = HitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        MetricKind k = hit.value_or(MetricKind::Cpu);
        if (onAction_) onAction_(cfg_.hover.doubleClick, k);
        return 0;
    }

    case WM_MBUTTONUP: {
        auto hit = HitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        MetricKind k = hit.value_or(MetricKind::Cpu);
        if (onAction_) onAction_(cfg_.hover.middleClick, k);
        return 0;
    }

    case WM_RBUTTONUP: {
        POINT pt{};
        GetCursorPos(&pt);
        ShowContextMenu(pt);
        return 0;
    }

    case WM_TIMER: {
        if (wParam == kAnimTimerId) {
            ULONGLONG now = GetTickCount64();
            float dt = std::clamp(static_cast<float>(now - lastAnimTick_) / 1000.0f, 0.001f, 0.1f);
            lastAnimTick_ = now;
            bool more = hoverEngine_.Step(dt, cfg_.animations);
            RefreshPositionAndRender(false);
            if (!more) KillTimer(hwnd_, kAnimTimerId);
            return 0;
        }
        if (wParam == kZOrderTimerId) {
            if (cfg_.taskbar.enabled && snapshot_) {
                if (!usingEmbedded_ && IsFullscreenAppActive()) {
                    if (IsWindowVisible(hwnd_)) {
                        ShowWindow(hwnd_, SW_HIDE);
                        tooltip_.Hide();
                    }
                } else {
                    if (!IsWindowVisible(hwnd_)) {
                        RefreshPositionAndRender(true);
                    } else if (!usingEmbedded_ && !menuOpen_) {
                        // Keep DockedOverlay cleanly ordered above taskbar without stealing focus
                        SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                    }
                }
            }
            return 0;
        }
        break;
    }

    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
        RefreshPositionAndRender(true);
        return 0;
    }

    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

} // namespace byteon
