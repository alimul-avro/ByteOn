#pragma once

#include "DashboardContext.h"
#include "DashboardPages.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1_1.h>
#include <wrl/client.h>

namespace byteon {

class DashboardWindow {
public:
    DashboardWindow() = default;
    ~DashboardWindow();

    bool Create(HINSTANCE hInst);
    void Destroy();

    void Show(DashboardPage page = DashboardPage::Overview);
    void Hide();
    bool IsVisible() const { return hwnd_ && IsWindowVisible(hwnd_); }
    HWND GetHwnd() const { return hwnd_; }

    DashboardState& State() { return state_; }
    void RefreshState();
    void Invalidate();

    void SetOnRequestExit(std::function<void()> cb) { onRequestExit_ = std::move(cb); }
    void SetOnPageStateChanged(std::function<void(bool visible, DashboardPage page)> cb) {
        onPageStateChanged_ = std::move(cb);
    }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
    void EnsureRenderTarget();
    void Render();

    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> rt_;

    DashboardState state_;
    UiInputState input_;
    UiToolkit::DropdownPopupState dropdownPopup_;

    float scrollY_ = 0.0f;
    float maxScrollY_ = 0.0f;
    DashboardPage lastRenderedPage_ = DashboardPage::Overview;
    bool lastDarkTitleBar_ = true;
    ULONGLONG lastMouseMoveRepaint_ = 0;
    std::function<void()> onRequestExit_;
    std::function<void(bool visible, DashboardPage page)> onPageStateChanged_;
};

} // namespace byteon
