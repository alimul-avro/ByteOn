#include "DashboardWindow.h"
#include "../../resources/resource.h"
#include "../core/WinUtils.h"
#include "../graphics/D2DContext.h"
#include "../graphics/ProcessIconCache.h"
#include "../graphics/VectorIcons.h"
#include "../typography/TypographyEngine.h"

#include <windowsx.h>
#include <algorithm>

namespace byteon {

namespace {
constexpr const wchar_t* kDashboardClass = L"ByteOnDashboardWindowClass";

struct NavItemDef {
    DashboardPage page;
    NavIconKind icon;
    const wchar_t* label;
};

constexpr NavItemDef kNavItems[] = {
    {DashboardPage::Processes, NavIconKind::Processes, L"Processes"},
    {DashboardPage::Overview,  NavIconKind::Overview,  L"Overview"},
    {DashboardPage::Power,     NavIconKind::Power,     L"Power"},
    {DashboardPage::Cpu,       NavIconKind::Cpu,       L"CPU"},
    {DashboardPage::Memory,    NavIconKind::Memory,    L"Memory"},
    {DashboardPage::Gpu,       NavIconKind::Gpu,       L"GPU"},
    {DashboardPage::Network,   NavIconKind::Network,   L"Network"},
    {DashboardPage::Storage,   NavIconKind::Storage,   L"Storage"},
    {DashboardPage::Analyzer,  NavIconKind::Analyzer,  L"Disk Analyzer"},
    {DashboardPage::Battery,   NavIconKind::Battery,   L"Battery"},
    {DashboardPage::Taskbar,   NavIconKind::Taskbar,   L"Taskbar"},
    {DashboardPage::Floating,  NavIconKind::Floating,  L"Floating Monitor"},
    {DashboardPage::Themes,    NavIconKind::Themes,    L"Themes"},
    {DashboardPage::Settings,  NavIconKind::Settings,  L"Settings"},
    {DashboardPage::About,     NavIconKind::About,     L"About"}
};
} // namespace

DashboardWindow::~DashboardWindow() {
    Destroy();
}

bool DashboardWindow::Create(HINSTANCE hInst) {
    if (hwnd_) return true;
    hInst_ = hInst;
    D2DContext::Instance().EnsureInitialized();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = DashboardWindow::WndProc;
    wc.hInstance = hInst_;
    wc.lpszClassName = kDashboardClass;
    wc.hIcon = LoadIconW(hInst_, MAKEINTRESOURCEW(IDI_BYTEON_APP));
    wc.hIconSm = LoadIconW(hInst_, MAKEINTRESOURCEW(IDI_BYTEON_APP));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    const UINT sysDpi = GetDpiForWindowSafe(nullptr);
    const float scale = static_cast<float>(sysDpi) / 96.0f;
    const int winW = static_cast<int>(1120.0f * scale);
    const int winH = static_cast<int>(740.0f * scale);

    RECT wa{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.left + ((wa.right - wa.left) - winW) / 2;
    int y = wa.top + ((wa.bottom - wa.top) - winH) / 2;

    hwnd_ = CreateWindowExW(
        WS_EX_APPWINDOW,
        kDashboardClass,
        L"ByteOn – System Monitor",
        WS_OVERLAPPEDWINDOW,
        x, y, winW, winH,
        nullptr, nullptr, hInst_, this);

    state_.hwnd = hwnd_;
    if (hwnd_) {
        ApplyWindowThemeAttributes(hwnd_, state_.activeTheme.style.isDark);
        lastDarkTitleBar_ = state_.activeTheme.style.isDark;
    }
    return hwnd_ != nullptr;
}

void DashboardWindow::Destroy() {
    state_.analyzer.ClearResults();
    ProcessIconCache::Instance().Clear();
    rt_.Reset();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        state_.hwnd = nullptr;
    }
}

void DashboardWindow::Show(DashboardPage page) {
    if (!hwnd_) return;
    if (state_.activePage != page) {
        state_.activePage = page;
        scrollY_ = 0.0f;
    }
    if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    if (onPageStateChanged_) onPageStateChanged_(true, state_.activePage);
    Invalidate();
}

void DashboardWindow::Hide() {
    if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
    if (onPageStateChanged_) onPageStateChanged_(false, state_.activePage);
}

void DashboardWindow::RefreshState() {
    if (!hwnd_) return;
    if (state_.activeTheme.style.isDark != lastDarkTitleBar_) {
        lastDarkTitleBar_ = state_.activeTheme.style.isDark;
        ApplyWindowThemeAttributes(hwnd_, lastDarkTitleBar_);
    }
    if (IsWindowVisible(hwnd_)) {
        Invalidate();
    }
}

void DashboardWindow::Invalidate() {
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void DashboardWindow::EnsureRenderTarget() {
    if (!hwnd_ || rt_) return;
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    UINT w = static_cast<UINT>(std::max<LONG>(1, rc.right - rc.left));
    UINT h = static_cast<UINT>(std::max<LONG>(1, rc.bottom - rc.top));
    rt_ = D2DContext::Instance().CreateHwndRenderTarget(hwnd_, w, h);
    if (rt_) {
        UINT dpi = GetDpiForWindowSafe(hwnd_);
        rt_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
        rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    }
}

void DashboardWindow::Render() {
    if (!hwnd_ || !state_.config || !state_.snapshot || !state_.themeEngine || !state_.profileManager) return;
    EnsureRenderTarget();
    if (!rt_) return;

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const UINT pxW = static_cast<UINT>(std::max<LONG>(1, rc.right - rc.left));
    const UINT pxH = static_cast<UINT>(std::max<LONG>(1, rc.bottom - rc.top));
    if (rt_->GetPixelSize().width != pxW || rt_->GetPixelSize().height != pxH) {
        rt_->Resize(D2D1::SizeU(pxW, pxH));
    }

    const UINT dpi = GetDpiForWindowSafe(hwnd_);
    const float dpiScale = static_cast<float>(dpi) / 96.0f;
    rt_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));

    const float viewW = static_cast<float>(pxW) / dpiScale;
    const float viewH = static_cast<float>(pxH) / dpiScale;
    const auto& th = state_.activeTheme;
    const auto& ds = state_.config->typography.ResolveFor(FontTarget::Dashboard);

    if (state_.activePage != lastRenderedPage_) {
        scrollY_ = 0.0f;
        input_.openDropdownId = 0;
        UiToolkit::ClearActiveDropdown();
        input_.focusedTextId = 0;
        lastRenderedPage_ = state_.activePage;
        if (onPageStateChanged_) onPageStateChanged_(IsVisible(), state_.activePage);
    }

    input_.consumed = false;
    // Process any open dropdown popup click BEFORE page controls so clicks inside popup never bleed through!
    UiToolkit::HandleActiveDropdownInput(viewW, viewH, input_, 0);

    rt_->BeginDraw();
    rt_->Clear(ToD2D(th.palette.background));

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt_->CreateSolidColorBrush(ToD2D(th.palette.surface), &br);

    // 1. LEFT NAVIGATION SIDEBAR (Expandable / Collapsible)
    const bool sidebarCollapsed = state_.config && state_.config->general.sidebarCollapsed;
    const float sidebarW = sidebarCollapsed ? 64.0f : 212.0f;
    rt_->FillRectangle(D2D1::RectF(0, 0, sidebarW, viewH), br.Get());
    br->SetColor(ToD2D(th.palette.border.WithOpacity(0.6f)));
    rt_->DrawLine(D2D1::Point2F(sidebarW, 0), D2D1::Point2F(sidebarW, viewH), br.Get(), 1.0f);

    // Brand Header in Sidebar
    if (sidebarCollapsed) {
        VectorIcons::DrawByteOnMark(rt_.Get(), D2D1::RectF(16, 12, 48, 44), true, true);
    } else {
        VectorIcons::DrawByteOnMark(rt_.Get(), D2D1::RectF(16, 16, 52, 52), true, true);
        UiToolkit::DrawLabel(rt_.Get(), L"ByteOn", D2D1::RectF(62, 16, sidebarW - 12, 38),
            th.palette.foreground, ds, 13.5f, 700);
        UiToolkit::DrawLabel(rt_.Get(), L"Every Byte. Every Detail.", D2D1::RectF(62, 36, sidebarW - 12, 54),
            th.palette.accent, ds, 7.6f, 600);
    }

    float ny = 64.0f;
    D2D1_RECT_F collapsedTipRc{};
    const wchar_t* collapsedTipTxt = nullptr;
    for (const auto& item : kNavItems) {
        if (item.page == DashboardPage::Taskbar || item.page == DashboardPage::About) {
            br->SetColor(ToD2D(th.palette.border.WithOpacity(0.4f)));
            rt_->DrawLine(D2D1::Point2F(sidebarCollapsed ? 12.0f : 16.0f, ny + 2),
                D2D1::Point2F(sidebarW - (sidebarCollapsed ? 12.0f : 16.0f), ny + 2), br.Get(), 0.75f);
            ny += 8.0f;
        }
        D2D1_RECT_F itemRc = D2D1::RectF(sidebarCollapsed ? 8.0f : 10.0f, ny, sidebarW - (sidebarCollapsed ? 8.0f : 10.0f), ny + 30.0f);
        const bool active = (state_.activePage == item.page);
        const bool hov = !input_.consumed && input_.mouseX >= itemRc.left && input_.mouseX <= itemRc.right &&
                           input_.mouseY >= itemRc.top && input_.mouseY <= itemRc.bottom;
        if (active || hov) {
            br->SetColor(ToD2D(active ? th.palette.selection : th.palette.hover.WithOpacity(0.6f)));
            rt_->FillRoundedRectangle(D2D1::RoundedRect(itemRc, 6.0f, 6.0f), br.Get());
        }
        if (active) {
            br->SetColor(ToD2D(th.palette.accent));
            rt_->FillRoundedRectangle(D2D1::RoundedRect(
                D2D1::RectF(itemRc.left + 2, itemRc.top + 6, itemRc.left + 5.0f, itemRc.bottom - 6), 2.0f, 2.0f), br.Get());
        }
        if (sidebarCollapsed) {
            const float iconX = itemRc.left + ((itemRc.right - itemRc.left) - 16.0f) * 0.5f;
            VectorIcons::DrawNavIcon(rt_.Get(), item.icon,
                D2D1::RectF(iconX, itemRc.top + 7, iconX + 16.0f, itemRc.top + 23),
                active ? th.palette.accent : th.palette.secondaryText);
            if (hov) {
                collapsedTipRc = itemRc;
                collapsedTipTxt = item.label;
            }
        } else {
            VectorIcons::DrawNavIcon(rt_.Get(), item.icon,
                D2D1::RectF(itemRc.left + 14, itemRc.top + 7, itemRc.left + 30, itemRc.top + 23),
                active ? th.palette.accent : th.palette.secondaryText);
            UiToolkit::DrawLabel(rt_.Get(), item.label,
                D2D1::RectF(itemRc.left + 38, itemRc.top, itemRc.right - 8, itemRc.bottom),
                active ? th.palette.foreground : th.palette.secondaryText, ds, 9.4f, active ? 600 : 500);
        }

        if (hov && input_.mouseJustReleased) {
            state_.activePage = item.page;
            scrollY_ = 0.0f;
            input_.openDropdownId = 0;
            input_.consumed = true;
        }
        ny += 32.0f;
    }

    // 2. TOP HEADER BAR
    const float headerH = 52.0f;
    br->SetColor(ToD2D(th.palette.surface.WithOpacity(0.85f)));
    rt_->FillRectangle(D2D1::RectF(sidebarW + 1, 0, viewW, headerH), br.Get());
    br->SetColor(ToD2D(th.palette.border.WithOpacity(0.55f)));
    rt_->DrawLine(D2D1::Point2F(sidebarW + 1, headerH), D2D1::Point2F(viewW, headerH), br.Get(), 1.0f);

    if (UiToolkit::DrawButton(rt_.Get(), D2D1::RectF(sidebarW + 12, 11, sidebarW + 44, 41),
            sidebarCollapsed ? L"»" : L"«", th, state_.config->typography, input_, false, false, false, 11.0f)) {
        state_.config->general.sidebarCollapsed = !state_.config->general.sidebarCollapsed;
        if (state_.onConfigChanged) state_.onConfigChanged();
    }

    std::wstring badge = L"Profile: " + Utf8ToWide(state_.config->activeProfileId) +
        L"   •   Theme: " + Utf8ToWide(th.name);
    if (!state_.statusBanner.empty()) badge = state_.statusBanner;
    UiToolkit::DrawLabel(rt_.Get(), badge, D2D1::RectF(sidebarW + 54, 8, viewW - 260, headerH - 8),
        state_.statusBanner.empty() ? th.palette.secondaryText : th.palette.statusGood, ds, 9.2f, 500);

    if (UiToolkit::DrawButton(rt_.Get(), D2D1::RectF(viewW - 246, 11, viewW - 134, 41),
            th.style.isDark ? L"Switch to Light" : L"Switch to Dark",
            th, state_.config->typography, input_, false, false, false, 8.6f)) {
        state_.config->theme.appearanceMode = ThemeAppearanceMode::Manual;
        state_.config->theme.activeThemeId = th.style.isDark ? state_.config->theme.lightThemeId : state_.config->theme.darkThemeId;
        state_.hasDraftTheme = false;
        if (state_.onConfigChanged) state_.onConfigChanged();
    }
    if (UiToolkit::DrawButton(rt_.Get(), D2D1::RectF(viewW - 124, 11, viewW - 16, 41),
            L"Taskbar Setup", th, state_.config->typography, input_, true, false, false, 8.6f)) {
        state_.activePage = DashboardPage::Taskbar;
        scrollY_ = 0.0f;
    }

    // 3. SCROLLABLE CONTENT REGION
    const float bottomActionH = state_.hasPendingSettings ? 54.0f : 0.0f;
    D2D1_RECT_F contentRect = D2D1::RectF(sidebarW + 1, headerH + 1, viewW, viewH - bottomActionH);
    const float contentViewportH = std::max(100.0f, contentRect.bottom - contentRect.top);
    rt_->PushAxisAlignedClip(contentRect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    const float totalContentH = DashboardPages::RenderActivePage(rt_.Get(), contentRect, scrollY_, state_, input_);
    rt_->PopAxisAlignedClip();

    maxScrollY_ = std::max(0.0f, totalContentH - contentViewportH);
    if (scrollY_ > maxScrollY_) scrollY_ = maxScrollY_;

    // Vertical scrollbar indicator
    if (maxScrollY_ > 1.0f) {
        const float trackH = contentViewportH - 12.0f;
        const float thumbH = std::max(32.0f, trackH * (contentViewportH / totalContentH));
        const float thumbY = contentRect.top + 6.0f + (trackH - thumbH) * (scrollY_ / maxScrollY_);
        br->SetColor(ToD2D(th.palette.border.WithOpacity(0.85f)));
        rt_->FillRoundedRectangle(D2D1::RoundedRect(
            D2D1::RectF(viewW - 8.0f, thumbY, viewW - 3.0f, thumbY + thumbH), 2.5f, 2.5f), br.Get());
    }

    // Sticky Pending Settings Action Bar (Apply / Discard / Restore Defaults)
    if (state_.hasPendingSettings) {
        D2D1_RECT_F barRc = D2D1::RectF(sidebarW + 12.0f, viewH - 50.0f, viewW - 12.0f, viewH - 6.0f);
        UiToolkit::DrawCard(rt_.Get(), barRc, th, false, true);
        UiToolkit::DrawLabel(rt_.Get(),
            L"Unapplied changes staged — previewing live. Click Apply to take effect.",
            D2D1::RectF(barRc.left + 16.0f, barRc.top + 4.0f, barRc.right - 344.0f, barRc.bottom - 4.0f),
            th.palette.foreground, ds, 9.0f, 600);
        if (UiToolkit::DrawButton(rt_.Get(), D2D1::RectF(barRc.right - 336.0f, barRc.top + 7.0f, barRc.right - 216.0f, barRc.bottom - 7.0f),
                L"Restore Defaults", th, state_.config->typography, input_, false, false, false, 8.5f)) {
            if (state_.onRestoreDefaultSettings) state_.onRestoreDefaultSettings();
        }
        if (UiToolkit::DrawButton(rt_.Get(), D2D1::RectF(barRc.right - 208.0f, barRc.top + 7.0f, barRc.right - 122.0f, barRc.bottom - 7.0f),
                L"Discard", th, state_.config->typography, input_, false, false, true, 8.5f)) {
            if (state_.onDiscardSettings) state_.onDiscardSettings();
        }
        if (UiToolkit::DrawButton(rt_.Get(), D2D1::RectF(barRc.right - 114.0f, barRc.top + 7.0f, barRc.right - 12.0f, barRc.bottom - 7.0f),
                L"Apply", th, state_.config->typography, input_, true, false, false, 8.8f)) {
            if (state_.onApplySettings) state_.onApplySettings();
        }
    }

    // 4. TOP-MOST POPUP OVERLAY (Collapsed Sidebar Tooltip & Dropdowns)
    if (sidebarCollapsed && collapsedTipTxt) {
        const float tipW = std::max(72.0f, TypographyEngine::Instance().MeasureText(collapsedTipTxt, ds, 9.2f, 600).width + 22.0f);
        D2D1_RECT_F tipRc = D2D1::RectF(sidebarW + 8.0f, collapsedTipRc.top + 2.0f, sidebarW + 8.0f + tipW, collapsedTipRc.bottom - 2.0f);
        br->SetColor(ToD2D(th.palette.surface));
        rt_->FillRoundedRectangle(D2D1::RoundedRect(tipRc, 6.0f, 6.0f), br.Get());
        br->SetColor(ToD2D(th.palette.border));
        rt_->DrawRoundedRectangle(D2D1::RoundedRect(tipRc, 6.0f, 6.0f), br.Get(), 1.0f);
        UiToolkit::DrawLabel(rt_.Get(), collapsedTipTxt, tipRc, th.palette.foreground, ds, 9.2f, 600, DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    UiToolkit::DrawOpenDropdownPopup(rt_.Get(), viewW, viewH, dropdownPopup_, th, state_.config->typography, input_);

    HRESULT hr = rt_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        ProcessIconCache::Instance().Clear();
        rt_.Reset();
    }

    input_.mouseJustPressed = false;
    input_.mouseJustReleased = false;
    input_.typedChars.clear();
    input_.keyBackspace = false;
    input_.keyEscape = false;
}

LRESULT CALLBACK DashboardWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* self = static_cast<DashboardWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
        self->state_.hwnd = hwnd;
    }
    auto* self = reinterpret_cast<DashboardWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) return self->HandleMessage(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT DashboardWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    const UINT dpi = GetDpiForWindowSafe(hwnd_);
    const float dpiScale = static_cast<float>(dpi) / 96.0f;

    switch (msg) {
    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        mmi->ptMinTrackSize.x = static_cast<LONG>(860.0f * dpiScale);
        mmi->ptMinTrackSize.y = static_cast<LONG>(560.0f * dpiScale);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        BeginPaint(hwnd_, &ps);
        Render();
        EndPaint(hwnd_, &ps);
        return 0;
    }

    case WM_SIZE:
        Invalidate();
        return 0;

    case WM_BYTEON_ANALYZER: {
        state_.analyzer.PollResult();
        Invalidate();
        return 0;
    }

    case WM_DPICHANGED: {
        RECT* suggested = reinterpret_cast<RECT*>(lParam);
        SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top,
            suggested->right - suggested->left, suggested->bottom - suggested->top,
            SWP_NOZORDER | SWP_NOACTIVATE);
        Invalidate();
        return 0;
    }

    case WM_MOUSEMOVE: {
        input_.mouseX = static_cast<float>(GET_X_LPARAM(lParam)) / dpiScale;
        input_.mouseY = static_cast<float>(GET_Y_LPARAM(lParam)) / dpiScale;
        const ULONGLONG now = GetTickCount64();
        const ULONGLONG throttleMs = (state_.config && state_.config->monitoring.lowEndMode) ? 45ULL : 16ULL;
        if (input_.mouseDown || (now - lastMouseMoveRepaint_) >= throttleMs) {
            lastMouseMoveRepaint_ = now;
            Invalidate();
        }
        return 0;
    }

    case WM_KEYDOWN: {
        if (wParam == VK_F5) {
            if (state_.onRequestProcessRefresh) state_.onRequestProcessRefresh();
            RefreshState();
            Invalidate();
            return 0;
        }
        if (state_.activePage == DashboardPage::Processes) {
            if (wParam == 'F' && (GetKeyState(VK_CONTROL) & 0x8000)) {
                input_.focusedTextId = 7001;
                Invalidate();
                return 0;
            }
            if (wParam == VK_ESCAPE && (input_.focusedTextId == 7001 || !state_.processSearchQuery.empty())) {
                input_.focusedTextId = 7001;
                input_.keyEscape = true;
                Render();
                Invalidate();
                return 0;
            }
        }
        break;
    }

    case WM_CHAR: {
        if (state_.activePage == DashboardPage::Processes) {
            const wchar_t ch = static_cast<wchar_t>(wParam);
            if (ch == 0x08) { // Backspace
                if (input_.focusedTextId == 7001 || !state_.processSearchQuery.empty()) {
                    input_.focusedTextId = 7001;
                    input_.keyBackspace = true;
                    Invalidate();
                    return 0;
                }
            } else if (ch == 0x16) { // Ctrl+V paste Unicode text
                input_.focusedTextId = 7001;
                if (OpenClipboard(hwnd_)) {
                    HANDLE hData = GetClipboardData(CF_UNICODETEXT);
                    if (hData) {
                        const wchar_t* psz = static_cast<const wchar_t*>(GlobalLock(hData));
                        if (psz) {
                            for (const wchar_t* p = psz; *p && input_.typedChars.size() < 64; ++p) {
                                if (*p >= 0x20) input_.typedChars.push_back(*p);
                            }
                            GlobalUnlock(hData);
                        }
                    }
                    CloseClipboard();
                    Invalidate();
                }
                return 0;
            } else if (ch >= 0x20) {
                input_.focusedTextId = 7001;
                if (input_.typedChars.size() < 64) {
                    input_.typedChars.push_back(ch);
                }
                Invalidate();
                return 0;
            }
        }
        break;
    }

    case WM_LBUTTONDOWN: {
        SetCapture(hwnd_);
        input_.mouseX = static_cast<float>(GET_X_LPARAM(lParam)) / dpiScale;
        input_.mouseY = static_cast<float>(GET_Y_LPARAM(lParam)) / dpiScale;
        input_.mouseDown = true;
        input_.mouseJustPressed = true;
        Invalidate();
        return 0;
    }

    case WM_LBUTTONUP: {
        ReleaseCapture();
        input_.mouseX = static_cast<float>(GET_X_LPARAM(lParam)) / dpiScale;
        input_.mouseY = static_cast<float>(GET_Y_LPARAM(lParam)) / dpiScale;
        input_.mouseDown = false;
        input_.mouseJustReleased = true;
        Render(); // Process click synchronously before paint clears state
        Invalidate();
        return 0;
    }

    case WM_MOUSEWHEEL: {
        short delta = GET_WHEEL_DELTA_WPARAM(wParam);
        RECT cRc{};
        GetClientRect(hwnd_, &cRc);
        const float viewW = static_cast<float>(std::max<LONG>(1, cRc.right - cRc.left)) / dpiScale;
        const float viewH = static_cast<float>(std::max<LONG>(1, cRc.bottom - cRc.top)) / dpiScale;
        if (UiToolkit::HandleActiveDropdownInput(viewW, viewH, input_, delta)) {
            Invalidate();
            return 0;
        }
        scrollY_ = std::clamp(scrollY_ - static_cast<float>(delta) * 0.45f, 0.0f, maxScrollY_);
        Invalidate();
        return 0;
    }

    case WM_CLOSE: {
        if (state_.config && state_.config->general.minimizeToTray) {
            Hide();
            return 0;
        }
        if (onRequestExit_) {
            onRequestExit_();
            return 0;
        }
        break;
    }
    }

    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

} // namespace byteon
