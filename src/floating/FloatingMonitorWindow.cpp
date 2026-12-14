#include "FloatingMonitorWindow.h"
#include "../core/WinUtils.h"
#include "../graphics/GraphRenderer.h"
#include "../graphics/VectorIcons.h"
#include "../typography/TypographyEngine.h"

#include <windowsx.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cstdio>

namespace byteon {

namespace {
constexpr const wchar_t* kFloatingClass = L"ByteOnFloatingMonitorClass";
}

FloatingMonitorWindow::~FloatingMonitorWindow() {
    Destroy();
}

bool FloatingMonitorWindow::Create(HINSTANCE hInst) {
    if (hwnd_) return true;
    hInst_ = hInst;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = FloatingMonitorWindow::WndProc;
    wc.hInstance = hInst_;
    wc.lpszClassName = kFloatingClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kFloatingClass,
        L"ByteOn Floating Monitor",
        WS_POPUP,
        48, 48, 300, 210,
        nullptr, nullptr, hInst_, this);

    tooltip_.Create(hInst_);
    return hwnd_ != nullptr;
}

void FloatingMonitorWindow::Destroy() {
    tooltip_.Destroy();
    if (hwnd_) {
        KillTimer(hwnd_, kAnimTimerId);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void FloatingMonitorWindow::SetCallbacks(
    std::function<void()> onConfigChanged,
    std::function<void(int)> onOpenDashboard) {
    onConfigChanged_ = std::move(onConfigChanged);
    onOpenDashboard_ = std::move(onOpenDashboard);
}

void FloatingMonitorWindow::ClampPositionToVirtualScreen() {
    if (!cfg_) return;
    const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    cfg_->floating.posX = std::clamp(cfg_->floating.posX, vx, vx + std::max(100, vw - 120));
    cfg_->floating.posY = std::clamp(cfg_->floating.posY, vy, vy + std::max(80, vh - 80));
}

void FloatingMonitorWindow::UpdateState(
    const std::shared_ptr<const SystemSnapshot>& snap,
    AppConfig* cfg,
    const ThemeDefinition& resolvedTheme) {
    snapshot_ = snap;
    cfg_ = cfg;
    theme_ = resolvedTheme;

    if (!hwnd_ || !cfg_) return;
    if (cfg_->floating.clickThrough != lastClickThrough_) {
        lastClickThrough_ = cfg_->floating.clickThrough;
        LONG_PTR ex = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
        if (lastClickThrough_) ex |= WS_EX_TRANSPARENT;
        else ex &= ~WS_EX_TRANSPARENT;
        SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex);
    }
    if (!cfg_->floating.enabled) {
        ShowWindow(hwnd_, SW_HIDE);
        tooltip_.Hide();
        return;
    }

    tooltip_.UpdateData(snapshot_, theme_, cfg_->typography, cfg_->tooltip, cfg_->animations);
    ClampPositionToVirtualScreen();
    Render();
    if (!IsWindowVisible(hwnd_)) {
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    }
}

void FloatingMonitorWindow::Render() {
    if (!hwnd_ || !cfg_ || !snapshot_ || !cfg_->floating.enabled) return;

    const UINT dpi = GetDpiForWindowSafe(hwnd_);
    const float dpiScale = static_cast<float>(dpi) / 96.0f;

    const auto& fl = cfg_->floating;
    const float dipW = static_cast<float>(std::clamp(fl.widthPx, 190, 720));

    // Collect enabled active modules
    std::vector<MetricKind> mods;
    for (size_t i = 0; i < static_cast<size_t>(MetricKind::Count); ++i) {
        if (!fl.moduleEnabled[i]) continue;
        MetricKind k = static_cast<MetricKind>(i);
        if (k == MetricKind::Battery && !snapshot_->battery.present) continue;
        mods.push_back(k);
    }
    if (mods.empty()) mods.push_back(MetricKind::Cpu);

    const float headerH = fl.compactMode ? 24.0f : 32.0f;
    const float rowH = fl.compactMode ? 24.0f : (fl.showGraphs ? 40.0f : 28.0f);
    const float autoDipH = headerH + 12.0f + static_cast<float>(mods.size()) * rowH;
    const float dipH = std::max(autoDipH, static_cast<float>(fl.heightPx));

    const int pxW = static_cast<int>(dipW * dpiScale + 0.5f);
    const int pxH = static_cast<int>(dipH * dpiScale + 0.5f);

    if (!surface_.Resize(pxW, pxH, static_cast<float>(dpi))) return;
    ID2D1DCRenderTarget* rt = surface_.BeginDraw();
    if (!rt) return;

    hitBoxes_.clear();
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    const float rad = std::max(8.0f, theme_.style.cornerRadius);
    D2D1_RECT_F card = D2D1::RectF(0.5f, 0.5f, dipW - 0.5f, dipH - 0.5f);

    rt->CreateSolidColorBrush(ToD2D(theme_.palette.background.WithOpacity(fl.opacity)), &br);
    rt->FillRoundedRectangle(D2D1::RoundedRect(card, rad, rad), br.Get());
    rt->CreateSolidColorBrush(ToD2D(theme_.palette.border.WithOpacity(0.85f)), &br);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(card, rad, rad), br.Get(), std::max(1.0f, theme_.style.borderThickness));

    // Header with ByteOn mark
    const float pad = 10.0f;
    VectorIcons::DrawByteOnMark(rt, D2D1::RectF(pad, 6.0f, pad + 18.0f, 24.0f), true, true);
    const FontSpec& font = cfg_->typography.ResolveFor(FontTarget::FloatingPanel);

    if (auto tl = TypographyEngine::Instance().CreateLayout(
            L"ByteOn", font, 120.0f, headerH - 4.0f,
            DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, 9.0f, 700)) {
        br->SetColor(ToD2D(theme_.palette.foreground));
        rt->DrawTextLayout(D2D1::Point2F(pad + 24.0f, 3.0f), tl.Get(), br.Get());
    }
    if (auto tl2 = TypographyEngine::Instance().CreateLayout(
            L"Every Byte.", font, 100.0f, headerH - 4.0f,
            DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, 7.6f, 500)) {
        br->SetColor(ToD2D(theme_.palette.accent));
        rt->DrawTextLayout(D2D1::Point2F(dipW - pad - 100.0f, 3.0f), tl2.Get(), br.Get());
    }

    br->SetColor(ToD2D(theme_.palette.border.WithOpacity(0.45f)));
    rt->DrawLine(D2D1::Point2F(pad, headerH), D2D1::Point2F(dipW - pad, headerH), br.Get(), 0.75f);

    // Module rows
    float y = headerH + 6.0f;
    const auto& s = *snapshot_;
    for (MetricKind k : mods) {
        D2D1_RECT_F rowRc = D2D1::RectF(pad - 2.0f, y, dipW - pad + 2.0f, y + rowH - 3.0f);
        hitBoxes_.push_back({k, rowRc});

        const HoverEffectType hovEff = cfg_->hover.ResolveFor(k);
        const float hovProg = hoverEngine_.ProgressFor(k);
        if (hovProg > 0.01f) {
            hoverEngine_.DrawHoverBackground(rt, rowRc, k, hovEff, hovProg, theme_, cfg_->hover);
        }

        ColorRGBA col = theme_.palette.accent;
        std::wstring valStr;
        std::array<float, 36> histBuf{};
        size_t histCount = 0;
        float histMax = 100.0f;
        bool batChg = false;
        float prog01 = 0.0f;

        switch (k) {
        case MetricKind::Cpu:
            col = theme_.palette.cpuGraph;
            valStr = FormatPercent(s.cpu.utilizationPct, 1);
            if (s.cpu.temperatureC) valStr += L" · " + FormatTempC(*s.cpu.temperatureC);
            histCount = s.history.cpuPct.CopyRecent(histBuf.data(), 35);
            prog01 = static_cast<float>(s.cpu.utilizationPct / 100.0);
            break;
        case MetricKind::Ram:
            col = theme_.palette.ramGraph;
            valStr = FormatPercent(s.memory.utilizationPct, 0) + L" · " + FormatBytes(s.memory.usedBytes, 1);
            histCount = s.history.ramPct.CopyRecent(histBuf.data(), 35);
            prog01 = static_cast<float>(s.memory.utilizationPct / 100.0);
            break;
        case MetricKind::Gpu:
            col = theme_.palette.gpuGraph;
            if (const auto* g = s.gpu.Primary()) {
                valStr = FormatPercent(g->utilizationPct, 0);
                if (g->temperatureC) valStr += L" · " + FormatTempC(*g->temperatureC);
            } else valStr = L"N/A";
            histCount = s.history.gpuPct.CopyRecent(histBuf.data(), 35);
            prog01 = s.gpu.Primary() ? static_cast<float>(s.gpu.Primary()->utilizationPct / 100.0) : 0.0f;
            break;
        case MetricKind::Network:
            col = theme_.palette.netDownGraph;
            valStr = L"↓" + FormatSpeed(s.network.downBytesPerSec, true) + L" ↑" + FormatSpeed(s.network.upBytesPerSec, true);
            histCount = s.history.netDownKbps.CopyRecent(histBuf.data(), 35);
            histMax = 64.0f;
            for (size_t hi = 0; hi < histCount; ++hi) histMax = std::max(histMax, histBuf[hi] * 1.15f);
            break;
        case MetricKind::Battery:
            col = theme_.palette.batteryGraph;
            valStr = FormatPercent(s.battery.percentage, 0) + (s.battery.acOnline ? L" AC" : L"");
            batChg = (s.battery.state == BatteryChargeState::Charging);
            histCount = s.history.batteryPct.CopyRecent(histBuf.data(), 35);
            prog01 = static_cast<float>(s.battery.percentage / 100.0);
            break;
        case MetricKind::Power:
            col = theme_.palette.statusWarn;
            valStr = s.power.totalSystemWatts ? FormatWatts(*s.power.totalSystemWatts, 1) : L"N/A";
            if (s.power.cpuPackageWatts) valStr += L" · CPU " + FormatWatts(*s.power.cpuPackageWatts, 1);
            histCount = s.history.totalPowerW.CopyRecent(histBuf.data(), 35);
            histMax = 25.0f;
            for (size_t hi = 0; hi < histCount; ++hi) histMax = std::max(histMax, histBuf[hi] * 1.25f);
            prog01 = s.power.totalSystemWatts ? std::clamp(static_cast<float>(*s.power.totalSystemWatts) / histMax, 0.0f, 1.0f) : 0.0f;
            break;
        case MetricKind::Storage:
        default:
            col = theme_.palette.storageGraph;
            valStr = FormatPercent(s.storage.activeTimePct, 0) + L" · " + FormatSpeed(s.storage.readBytesPerSec + s.storage.writeBytesPerSec, true);
            histCount = s.history.diskActivePct.CopyRecent(histBuf.data(), 35);
            prog01 = static_cast<float>(s.storage.activeTimePct / 100.0);
            break;
        }

        float rx = rowRc.left + 4.0f;
        const float rMidY = (rowRc.top + rowRc.bottom) * 0.5f;
        if (fl.showIcons) {
            VectorIcons::DrawMetricIcon(rt, k, D2D1::RectF(rx, rMidY - 7.5f, rx + 15.0f, rMidY + 7.5f), col, prog01, batChg);
            rx += 20.0f;
        }
        if (fl.showLabels) {
            if (auto ll = TypographyEngine::Instance().CreateLayout(
                    MetricKindLabel(k), font, 42.0f, rowH - 4.0f,
                    DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, 8.6f, 600)) {
                br->SetColor(ToD2D(theme_.palette.secondaryText));
                rt->DrawTextLayout(D2D1::Point2F(rx, rowRc.top), ll.Get(), br.Get());
            }
            rx += 40.0f;
        }

        const float graphW = (fl.showGraphs && !fl.compactMode) ? 62.0f : 0.0f;
        const float valW = std::max(40.0f, rowRc.right - 4.0f - rx - (graphW > 0 ? graphW + 8.0f : 0.0f));
        if (auto vl = TypographyEngine::Instance().CreateLayout(
                valStr, font, valW, rowH - 4.0f,
                DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
                fl.compactMode ? 8.8f : 9.5f, 600)) {
            br->SetColor(ToD2D(theme_.palette.foreground));
            rt->DrawTextLayout(D2D1::Point2F(rx, rowRc.top), vl.Get(), br.Get());
        }

        if (graphW > 0.0f) {
            D2D1_RECT_F gRc = D2D1::RectF(rowRc.right - 4.0f - graphW, rowRc.top + 4.0f, rowRc.right - 4.0f, rowRc.bottom - 4.0f);
            GraphRenderConfig gc = cfg_->graphs;
            gc.style = GraphVisualStyle::Mini;
            gc.showGrid = false;
            if (cfg_->monitoring.lowEndMode) {
                gc.smoothCurves = false;
                gc.gradientFill = false;
            }
            std::vector<float> hist(histBuf.begin(), histBuf.begin() + histCount);
            GraphRenderer::Draw(rt, gRc, {{std::move(hist), col}}, 0.0f, histMax, gc, theme_, true);
        }

        y += rowH;
    }

    // Subtle resize grip in bottom-right
    br->SetColor(ToD2D(theme_.palette.border.WithOpacity(0.8f)));
    rt->DrawLine(D2D1::Point2F(dipW - 11, dipH - 4), D2D1::Point2F(dipW - 4, dipH - 11), br.Get(), 1.2f);
    rt->DrawLine(D2D1::Point2F(dipW - 7, dipH - 4), D2D1::Point2F(dipW - 4, dipH - 7), br.Get(), 1.2f);

    surface_.EndDraw();

    HWND zOrder = fl.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST;
    SetWindowPos(hwnd_, zOrder, fl.posX, fl.posY, pxW, pxH, SWP_NOACTIVATE);
    surface_.Present(hwnd_, fl.posX, fl.posY, 255);
}

std::optional<MetricKind> FloatingMonitorWindow::HitTestModule(int clientX, int clientY) const {
    const UINT dpi = GetDpiForWindowSafe(hwnd_);
    const float dpiScale = static_cast<float>(dpi) / 96.0f;
    const float dx = static_cast<float>(clientX) / dpiScale;
    const float dy = static_cast<float>(clientY) / dpiScale;
    for (const auto& hb : hitBoxes_) {
        if (dx >= hb.rect.left && dx <= hb.rect.right && dy >= hb.rect.top && dy <= hb.rect.bottom) {
            return hb.kind;
        }
    }
    return std::nullopt;
}

bool FloatingMonitorWindow::InResizeGrip(int clientX, int clientY) const {
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    return (clientX >= rc.right - 18 && clientY >= rc.bottom - 18);
}

void FloatingMonitorWindow::ShowContextMenu(POINT screenPt) {
    if (!cfg_) return;
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, CmdOpenDashboard, L"Open ByteOn Dashboard");
    AppendMenuW(menu, MF_STRING | (cfg_->floating.alwaysOnTop ? MF_CHECKED : 0), CmdToggleTopMost, L"Always on Top");
    AppendMenuW(menu, MF_STRING | (cfg_->floating.compactMode ? MF_CHECKED : 0), CmdToggleCompact, L"Compact Mode");
    AppendMenuW(menu, MF_STRING | (cfg_->floating.showGraphs ? MF_CHECKED : 0), CmdToggleGraphs, L"Show Mini Graphs");
    AppendMenuW(menu, MF_STRING, CmdFloatingSettings, L"Floating Monitor Settings...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CmdHideFloating, L"Hide Floating Monitor");

    SetForegroundWindow(hwnd_);
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, screenPt.x, screenPt.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);

    switch (cmd) {
    case CmdOpenDashboard: if (onOpenDashboard_) onOpenDashboard_(0); break;
    case CmdToggleTopMost: cfg_->floating.alwaysOnTop = !cfg_->floating.alwaysOnTop; if (onConfigChanged_) onConfigChanged_(); break;
    case CmdToggleCompact: cfg_->floating.compactMode = !cfg_->floating.compactMode; if (onConfigChanged_) onConfigChanged_(); break;
    case CmdToggleGraphs:  cfg_->floating.showGraphs = !cfg_->floating.showGraphs; if (onConfigChanged_) onConfigChanged_(); break;
    case CmdFloatingSettings: if (onOpenDashboard_) onOpenDashboard_(10); break;
    case CmdHideFloating: cfg_->floating.enabled = false; if (onConfigChanged_) onConfigChanged_(); break;
    default: break;
    }
}

LRESULT CALLBACK FloatingMonitorWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* self = static_cast<FloatingMonitorWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    }
    auto* self = reinterpret_cast<FloatingMonitorWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) return self->HandleMessage(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT FloatingMonitorWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;

    case WM_LBUTTONDOWN: {
        if (!cfg_) return 0;
        SetCapture(hwnd_);
        GetCursorPos(&dragStartScreen_);
        startWinX_ = cfg_->floating.posX;
        startWinY_ = cfg_->floating.posY;
        startWinW_ = cfg_->floating.widthPx;
        startWinH_ = cfg_->floating.heightPx;
        if (InResizeGrip(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam))) {
            resizing_ = true;
        } else {
            dragging_ = true;
        }
        tooltip_.Hide();
        return 0;
    }

    case WM_MOUSEMOVE: {
        if (dragging_ && cfg_) {
            POINT pt{};
            GetCursorPos(&pt);
            cfg_->floating.posX = startWinX_ + (pt.x - dragStartScreen_.x);
            cfg_->floating.posY = startWinY_ + (pt.y - dragStartScreen_.y);
            ClampPositionToVirtualScreen();
            SetWindowPos(hwnd_, nullptr, cfg_->floating.posX, cfg_->floating.posY, 0, 0,
                SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        if (resizing_ && cfg_) {
            POINT pt{};
            GetCursorPos(&pt);
            const float dpiScale = static_cast<float>(GetDpiForWindowSafe(hwnd_)) / 96.0f;
            cfg_->floating.widthPx = std::clamp(startWinW_ + static_cast<int>((pt.x - dragStartScreen_.x) / dpiScale), 190, 720);
            cfg_->floating.heightPx = std::clamp(startWinH_ + static_cast<int>((pt.y - dragStartScreen_.y) / dpiScale), 90, 620);
            Render();
            return 0;
        }

        if (!mouseTracking_) {
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
            TrackMouseEvent(&tme);
            mouseTracking_ = true;
        }
        auto hit = HitTestModule(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        if (hit != hoverEngine_.GetHovered()) {
            hoverEngine_.SetHovered(hit);
            if (cfg_ && (cfg_->monitoring.lowEndMode || !cfg_->animations.enabled)) {
                hoverEngine_.Step(1.0f, cfg_->animations);
                Render();
            } else {
                lastAnimTick_ = GetTickCount64();
                SetTimer(hwnd_, kAnimTimerId, 16, nullptr);
            }
            if (hit) {
                RECT rc{};
                GetWindowRect(hwnd_, &rc);
                tooltip_.ScheduleShow(*hit, rc);
            } else {
                tooltip_.Hide();
            }
        }
        return 0;
    }

    case WM_LBUTTONUP: {
        if (dragging_ || resizing_) {
            ReleaseCapture();
            dragging_ = false;
            resizing_ = false;
            if (onConfigChanged_) onConfigChanged_();
        }
        return 0;
    }

    case WM_LBUTTONDBLCLK: {
        auto hit = HitTestModule(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        if (onOpenDashboard_) {
            int pg = 0;
            if (hit) {
                switch (*hit) {
                case MetricKind::Cpu: pg = 1; break;
                case MetricKind::Ram: pg = 2; break;
                case MetricKind::Gpu: pg = 3; break;
                case MetricKind::Network: pg = 4; break;
                case MetricKind::Storage: pg = 5; break;
                case MetricKind::Battery: pg = 6; break;
                case MetricKind::Power: pg = 8; break;
                default: break;
                }
            }
            onOpenDashboard_(pg);
        }
        return 0;
    }

    case WM_MOUSELEAVE: {
        mouseTracking_ = false;
        hoverEngine_.SetHovered(std::nullopt);
        tooltip_.Hide();
        if (cfg_ && (cfg_->monitoring.lowEndMode || !cfg_->animations.enabled)) {
            hoverEngine_.Step(1.0f, cfg_->animations);
            Render();
        } else {
            lastAnimTick_ = GetTickCount64();
            SetTimer(hwnd_, kAnimTimerId, 16, nullptr);
        }
        return 0;
    }

    case WM_RBUTTONUP: {
        POINT pt{};
        GetCursorPos(&pt);
        ShowContextMenu(pt);
        return 0;
    }

    case WM_TIMER: {
        if (wParam == kAnimTimerId && cfg_) {
            ULONGLONG now = GetTickCount64();
            float dt = std::clamp(static_cast<float>(now - lastAnimTick_) / 1000.0f, 0.001f, 0.1f);
            lastAnimTick_ = now;
            bool more = hoverEngine_.Step(dt, cfg_->animations);
            Render();
            if (!more) KillTimer(hwnd_, kAnimTimerId);
            return 0;
        }
        break;
    }
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

} // namespace byteon
