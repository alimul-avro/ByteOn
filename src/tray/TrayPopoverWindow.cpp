#include "TrayPopoverWindow.h"

#include "../core/WinUtils.h"
#include "../graphics/VectorIcons.h"
#include "../typography/TypographyEngine.h"

#include <windowsx.h>
#include <algorithm>
#include <dwmapi.h>

namespace byteon {

namespace {
constexpr const wchar_t* kPopoverClass = L"ByteOnTrayPopoverWnd";
} // namespace

TrayPopoverWindow::~TrayPopoverWindow() {
    Destroy();
}

bool TrayPopoverWindow::Create(HINSTANCE hInst) {
    hInst_ = hInst;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = TrayPopoverWindow::WndProc;
    wc.hInstance = hInst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kPopoverClass;
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        kPopoverClass,
        L"ByteOn Quick Summary",
        WS_POPUP,
        0, 0, widthPx_, heightPx_,
        nullptr, nullptr, hInst_, this);
    return hwnd_ != nullptr;
}

void TrayPopoverWindow::Destroy() {
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    visible_ = false;
}

void TrayPopoverWindow::SetCallbacks(
    std::function<void()> onOpenDashboard,
    std::function<void()> onToggleTaskbar,
    std::function<void()> onToggleFloating,
    std::function<void()> onToggleLowEndMode,
    std::function<void()> onFreeRam,
    std::function<void()> onEmptyTemp,
    std::function<void()> onTaskManager,
    std::function<void()> onCheckUpdates) {
    onOpenDashboard_ = std::move(onOpenDashboard);
    onToggleTaskbar_ = std::move(onToggleTaskbar);
    onToggleFloating_ = std::move(onToggleFloating);
    onToggleLowEndMode_ = std::move(onToggleLowEndMode);
    onFreeRam_ = std::move(onFreeRam);
    onEmptyTemp_ = std::move(onEmptyTemp);
    onTaskManager_ = std::move(onTaskManager);
    onCheckUpdates_ = std::move(onCheckUpdates);
}

void TrayPopoverWindow::Toggle(
    const std::shared_ptr<const SystemSnapshot>& snap,
    const AppConfig& cfg,
    const ThemeDefinition& theme) {
    snap_ = snap;
    cfg_ = cfg;
    theme_ = theme;
    if (!hwnd_) return;

    if (visible_) {
        Hide();
        return;
    }

    PositionNearTaskbar();
    Render();
    visible_ = true;
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
}

void TrayPopoverWindow::Hide() {
    visible_ = false;
    if (hwnd_) {
        ShowWindow(hwnd_, SW_HIDE);
    }
}

void TrayPopoverWindow::UpdateState(
    const std::shared_ptr<const SystemSnapshot>& snap,
    const AppConfig& cfg,
    const ThemeDefinition& theme) {
    snap_ = snap;
    cfg_ = cfg;
    theme_ = theme;
    if (visible_ && hwnd_) {
        Render();
    }
}

void TrayPopoverWindow::PositionNearTaskbar() {
    POINT cursor{};
    GetCursorPos(&cursor);
    HMONITOR mon = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);

    dpi_ = static_cast<float>(GetDpiForWindowSafe(hwnd_));
    const float scale = dpi_ / 96.0f;
    widthPx_ = static_cast<int>(348.0f * scale);
    heightPx_ = static_cast<int>(462.0f * scale);

    const RECT wa = mi.rcWork;
    const int margin = static_cast<int>(10.0f * scale);
    int x = std::clamp<int>(cursor.x - widthPx_ / 2, wa.left + margin, wa.right - widthPx_ - margin);
    int y = wa.bottom - heightPx_ - margin;
    if (wa.top > mi.rcMonitor.top + 8) {
        // Top taskbar
        y = wa.top + margin;
    }
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, widthPx_, heightPx_, SWP_NOACTIVATE);
}

void TrayPopoverWindow::Render() {
    if (!hwnd_ || !D2DContext::Instance().EnsureInitialized()) return;
    const float scale = dpi_ / 96.0f;
    const int dipW = static_cast<int>(static_cast<float>(widthPx_) / scale);
    const int dipH = static_cast<int>(static_cast<float>(heightPx_) / scale);

    if (!surface_.Resize(widthPx_, heightPx_, dpi_)) return;
    auto* rt = surface_.BeginDraw();
    if (!rt) return;

    rt->Clear(D2D1::ColorF(0, 0, 0, 0));
    const ThemePalette& p = theme_.palette;

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt->CreateSolidColorBrush(ToD2D(p.background), &br);

    D2D1_ROUNDED_RECT bg{D2D1::RectF(1.0f, 1.0f, static_cast<float>(dipW) - 1.0f, static_cast<float>(dipH) - 1.0f), 12.0f, 12.0f};
    br->SetColor(ToD2D(p.background, 0.98f));
    rt->FillRoundedRectangle(bg, br.Get());
    br->SetColor(ToD2D(p.border));
    rt->DrawRoundedRectangle(bg, br.Get(), 1.2f);

    FontSpec baseFont = cfg_.typography.global;
    if (baseFont.family.empty()) baseFont.family = L"Segoe UI";

    auto drawText = [&](const std::wstring& txt, D2D1_RECT_F rc, float pt, int weight, ColorRGBA col, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING) {
        auto lay = TypographyEngine::Instance().CreateLayout(
            txt, baseFont,
            std::max(10.0f, rc.right - rc.left), std::max(10.0f, rc.bottom - rc.top),
            align, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, pt, weight, false);
        if (lay) {
            br->SetColor(ToD2D(col));
            rt->DrawTextLayout(D2D1::Point2F(rc.left, rc.top), lay.Get(), br.Get());
        }
    };

    // Header
    drawText(L"ByteOn Quick Summary", D2D1::RectF(16.0f, 14.0f, 250.0f, 36.0f), 14.0f, 600, p.foreground);
    std::wstring badge = snap_ && snap_->alertActive ? L"ALERT" : L"LIVE";
    ColorRGBA badgeCol = snap_ && snap_->alertActive ? p.statusCritical : p.accent;
    br->SetColor(ToD2D(badgeCol, 0.2f));
    rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(dipW - 68.0f, 14.0f, dipW - 16.0f, 34.0f), 6.0f, 6.0f), br.Get());
    drawText(badge, D2D1::RectF(dipW - 68.0f, 14.0f, dipW - 16.0f, 34.0f), 10.0f, 700, badgeCol, DWRITE_TEXT_ALIGNMENT_CENTER);

    // 6-tile grid
    const float cardW = (dipW - 44.0f) * 0.5f;
    const float cardH = 48.0f;
    auto drawStatTile = [&](int colIdx, int rowIdx, const std::wstring& lbl, const std::wstring& val, ColorRGBA dotCol) {
        float x = 16.0f + colIdx * (cardW + 12.0f);
        float y = 44.0f + rowIdx * (cardH + 8.0f);
        D2D1_ROUNDED_RECT rr{D2D1::RectF(x, y, x + cardW, y + cardH), 8.0f, 8.0f};
        br->SetColor(ToD2D(p.surface));
        rt->FillRoundedRectangle(rr, br.Get());
        br->SetColor(ToD2D(p.border, 0.65f));
        rt->DrawRoundedRectangle(rr, br.Get(), 1.0f);
        br->SetColor(ToD2D(dotCol));
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + 12.0f, y + 15.0f), 3.5f, 3.5f), br.Get());
        drawText(lbl, D2D1::RectF(x + 21.0f, y + 6.0f, x + cardW - 8.0f, y + 23.0f), 10.5f, 500, p.secondaryText);
        drawText(val, D2D1::RectF(x + 12.0f, y + 22.0f, x + cardW - 8.0f, y + 44.0f), 12.5f, 700, p.foreground);
    };

    if (snap_) {
        drawStatTile(0, 0, L"CPU", FormatPercent(snap_->cpu.utilizationPct, 1) +
            (snap_->cpu.temperatureC ? (L"  " + std::to_wstring(static_cast<int>(*snap_->cpu.temperatureC)) + L"\u00B0C") : L""), p.cpuGraph);
        drawStatTile(1, 0, L"RAM", FormatPercent(snap_->memory.utilizationPct, 0) + L" (" + FormatBytes(snap_->memory.usedBytes, 1) + L")", p.ramGraph);
        const auto* gpu = snap_->gpu.Primary();
        drawStatTile(0, 1, L"GPU", gpu ? FormatPercent(gpu->utilizationPct, 0) : L"--", p.gpuGraph);
        drawStatTile(1, 1, L"Network", L"\u2193" + FormatSpeed(snap_->network.downBytesPerSec, true), p.netDownGraph);
        drawStatTile(0, 2, L"Power", snap_->power.totalSystemWatts ? FormatWatts(*snap_->power.totalSystemWatts) : L"--", p.statusWarn);
        drawStatTile(1, 2, L"Battery", snap_->battery.present
            ? (FormatPercent(snap_->battery.percentage, 0) + (snap_->battery.acOnline ? L" AC" : L" DC"))
            : L"AC Desktop", p.batteryGraph);
    }

    // Top 3 CPU / RAM Processes
    float listY = 216.0f;
    drawText(L"Top Active Apps", D2D1::RectF(16.0f, listY, 200.0f, listY + 18.0f), 11.0f, 600, p.secondaryText);
    listY += 20.0f;
    if (snap_ && !snap_->processes.processes.empty()) {
        auto groups = ProcessMonitor::GroupProcesses(snap_->processes.processes, ProcessSortBy::Cpu, true);
        for (size_t i = 0; i < groups.size() && i < 3; ++i) {
            const auto& g = groups[i];
            float y = listY + static_cast<float>(i) * 24.0f;
            br->SetColor(ToD2D(p.surface, 0.7f));
            rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(16.0f, y, dipW - 16.0f, y + 21.0f), 5.0f, 5.0f), br.Get());
            drawText(g.displayName, D2D1::RectF(24.0f, y, dipW - 138.0f, y + 21.0f), 10.5f, 500, p.foreground);
            std::wstring stats = FormatPercent(g.totalCpuPct, 1) + L"  \u2022  " + FormatBytes(g.totalWorkingSetBytes, 0);
            drawText(stats, D2D1::RectF(dipW - 134.0f, y, dipW - 22.0f, y + 21.0f), 10.0f, 500, p.secondaryText, DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
    } else {
        drawText(L"Sampling process table...", D2D1::RectF(16.0f, listY, dipW - 16.0f, listY + 20.0f), 10.5f, 400, p.secondaryText);
    }

    // Quick actions row (Free RAM, Empty Temp, Task Manager, Check Updates)
    buttons_.clear();
    const float actionY = 310.0f;
    const float actionW = (dipW - 32.0f - 18.0f) / 4.0f;
    auto drawAction = [&](int idx, int actionId, const std::wstring& label) {
        float x = 16.0f + static_cast<float>(idx) * (actionW + 6.0f);
        D2D1_RECT_F rc{x, actionY, x + actionW, actionY + 30.0f};
        buttons_.push_back({rc, actionId});
        br->SetColor(ToD2D(hoveredAction_ == actionId ? p.accent : p.surface, hoveredAction_ == actionId ? 0.85f : 1.0f));
        rt->FillRoundedRectangle(D2D1::RoundedRect(rc, 6.0f, 6.0f), br.Get());
        br->SetColor(ToD2D(hoveredAction_ == actionId ? p.accent : p.border));
        rt->DrawRoundedRectangle(D2D1::RoundedRect(rc, 6.0f, 6.0f), br.Get(), 1.0f);
        drawText(label, D2D1::RectF(rc.left + 2.0f, rc.top, rc.right - 2.0f, rc.bottom),
            8.6f, 600, hoveredAction_ == actionId ? p.background : p.secondaryText, DWRITE_TEXT_ALIGNMENT_CENTER);
    };
    drawText(L"Quick Actions", D2D1::RectF(16.0f, 290.0f, 200.0f, 308.0f), 10.0f, 600, p.secondaryText);
    drawAction(0, 5, L"Free RAM");
    drawAction(1, 6, L"Empty Temp");
    drawAction(2, 7, L"Task Manager");
    drawAction(3, 8, L"Updates");

    // Quick toggle pills + Open Dashboard button
    const float toggleY = static_cast<float>(dipH - 86);
    const float pillW = (dipW - 44.0f) / 3.0f;
    auto drawPill = [&](int idx, int actionId, const std::wstring& label, bool active) {
        float x = 16.0f + idx * (pillW + 6.0f);
        D2D1_RECT_F rc{x, toggleY, x + pillW, toggleY + 30.0f};
        buttons_.push_back({rc, actionId});
        ColorRGBA fill = active ? p.accent : p.surface;
        br->SetColor(ToD2D(fill, hoveredAction_ == actionId ? 0.92f : (active ? 0.22f : 1.0f)));
        rt->FillRoundedRectangle(D2D1::RoundedRect(rc, 6.0f, 6.0f), br.Get());
        br->SetColor(ToD2D(active ? p.accent : p.border));
        rt->DrawRoundedRectangle(D2D1::RoundedRect(rc, 6.0f, 6.0f), br.Get(), 1.0f);
        drawText(label, D2D1::RectF(rc.left + 4.0f, rc.top, rc.right - 4.0f, rc.bottom),
            10.5f, 600, (hoveredAction_ == actionId) ? p.foreground : (active ? p.accent : p.secondaryText), DWRITE_TEXT_ALIGNMENT_CENTER);
    };

    drawPill(0, 2, L"Taskbar", cfg_.taskbar.enabled);
    drawPill(1, 3, L"Floating", cfg_.floating.enabled);
    drawPill(2, 4, L"Eco Mode", cfg_.monitoring.lowEndMode);

    D2D1_RECT_F dashRc{16.0f, static_cast<float>(dipH - 46), static_cast<float>(dipW - 16), static_cast<float>(dipH - 14)};
    buttons_.push_back({dashRc, 1});
    br->SetColor(ToD2D(p.accent, hoveredAction_ == 1 ? 0.95f : 0.85f));
    rt->FillRoundedRectangle(D2D1::RoundedRect(dashRc, 8.0f, 8.0f), br.Get());
    drawText(L"Open Full Dashboard", D2D1::RectF(dashRc.left, dashRc.top, dashRc.right, dashRc.bottom),
        11.5f, 600, ColorRGBA{255, 255, 255, 255}, DWRITE_TEXT_ALIGNMENT_CENTER);

    surface_.EndDraw();
    RECT wr{};
    GetWindowRect(hwnd_, &wr);
    surface_.Present(hwnd_, wr.left, wr.top, 255);
}

LRESULT CALLBACK TrayPopoverWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* self = static_cast<TrayPopoverWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    }
    auto* self = reinterpret_cast<TrayPopoverWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) return self->HandleMessage(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT TrayPopoverWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE) {
            Hide();
        }
        return 0;
    case WM_MOUSEMOVE: {
        const float scale = dpi_ / 96.0f;
        const float mx = static_cast<float>(GET_X_LPARAM(lParam)) / scale;
        const float my = static_cast<float>(GET_Y_LPARAM(lParam)) / scale;
        int hit = 0;
        for (const auto& b : buttons_) {
            if (mx >= b.rc.left && mx <= b.rc.right && my >= b.rc.top && my <= b.rc.bottom) {
                hit = b.action;
                break;
            }
        }
        if (hit != hoveredAction_) {
            hoveredAction_ = hit;
            Render();
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        const float scale = dpi_ / 96.0f;
        const float mx = static_cast<float>(GET_X_LPARAM(lParam)) / scale;
        const float my = static_cast<float>(GET_Y_LPARAM(lParam)) / scale;
        for (const auto& b : buttons_) {
            if (mx >= b.rc.left && mx <= b.rc.right && my >= b.rc.top && my <= b.rc.bottom) {
                if (b.action == 1 && onOpenDashboard_) {
                    Hide();
                    onOpenDashboard_();
                } else if (b.action == 2 && onToggleTaskbar_) {
                    onToggleTaskbar_();
                } else if (b.action == 3 && onToggleFloating_) {
                    onToggleFloating_();
                } else if (b.action == 4 && onToggleLowEndMode_) {
                    onToggleLowEndMode_();
                } else if (b.action == 5 && onFreeRam_) {
                    Hide();
                    onFreeRam_();
                } else if (b.action == 6 && onEmptyTemp_) {
                    Hide();
                    onEmptyTemp_();
                } else if (b.action == 7 && onTaskManager_) {
                    Hide();
                    onTaskManager_();
                } else if (b.action == 8 && onCheckUpdates_) {
                    Hide();
                    onCheckUpdates_();
                }
                break;
            }
        }
        return 0;
    }
    default:
        return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

} // namespace byteon
