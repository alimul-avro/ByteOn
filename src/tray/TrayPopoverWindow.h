#pragma once

#include "../config/ConfigModel.h"
#include "../graphics/D2DContext.h"
#include "../monitoring/ProcessMonitor.h"
#include "../monitoring/Snapshot.h"
#include "../theme/ThemeTypes.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <functional>
#include <memory>
#include <vector>

namespace byteon {

class TrayPopoverWindow {
public:
    TrayPopoverWindow() = default;
    ~TrayPopoverWindow();

    bool Create(HINSTANCE hInst);
    void Destroy();

    void Toggle(
        const std::shared_ptr<const SystemSnapshot>& snap,
        const AppConfig& cfg,
        const ThemeDefinition& theme);
    void Hide();
    bool IsVisible() const { return visible_; }

    void UpdateState(
        const std::shared_ptr<const SystemSnapshot>& snap,
        const AppConfig& cfg,
        const ThemeDefinition& theme);

    void SetCallbacks(
        std::function<void()> onOpenDashboard,
        std::function<void()> onToggleTaskbar,
        std::function<void()> onToggleFloating,
        std::function<void()> onToggleLowEndMode,
        std::function<void()> onFreeRam,
        std::function<void()> onEmptyTemp,
        std::function<void()> onTaskManager,
        std::function<void()> onCheckUpdates);

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void PositionNearTaskbar();
    void Render();

    struct ButtonRect {
        D2D1_RECT_F rc{};
        int action = 0; // 1=dashboard, 2=taskbar, 3=floating, 4=eco
    };

    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;
    bool visible_ = false;
    float dpi_ = 96.0f;
    int widthPx_ = 340;
    int heightPx_ = 380;
    LayeredSurface surface_;

    std::shared_ptr<const SystemSnapshot> snap_;
    AppConfig cfg_;
    ThemeDefinition theme_;
    std::vector<ButtonRect> buttons_;
    int hoveredAction_ = 0;

    std::function<void()> onOpenDashboard_;
    std::function<void()> onToggleTaskbar_;
    std::function<void()> onToggleFloating_;
    std::function<void()> onToggleLowEndMode_;
    std::function<void()> onFreeRam_;
    std::function<void()> onEmptyTemp_;
    std::function<void()> onTaskManager_;
    std::function<void()> onCheckUpdates_;
};

} // namespace byteon
