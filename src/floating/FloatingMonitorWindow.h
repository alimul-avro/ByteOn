#pragma once

#include "../config/ConfigModel.h"
#include "../graphics/D2DContext.h"
#include "../interaction/HoverEngine.h"
#include "../interaction/TooltipWindow.h"
#include "../monitoring/Snapshot.h"
#include "../theme/ThemeTypes.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace byteon {

class FloatingMonitorWindow {
public:
    enum MenuCmd : UINT {
        CmdOpenDashboard = 43001,
        CmdToggleTopMost = 43002,
        CmdToggleCompact = 43003,
        CmdToggleGraphs  = 43004,
        CmdFloatingSettings = 43005,
        CmdHideFloating = 43006
    };

    FloatingMonitorWindow() = default;
    ~FloatingMonitorWindow();

    bool Create(HINSTANCE hInst);
    void Destroy();

    void UpdateState(
        const std::shared_ptr<const SystemSnapshot>& snap,
        AppConfig* cfg,
        const ThemeDefinition& resolvedTheme);

    void Render();
    void SetCallbacks(
        std::function<void()> onConfigChanged,
        std::function<void(int dashboardPage)> onOpenDashboard);

    HWND GetHwnd() const { return hwnd_; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void ClampPositionToVirtualScreen();
    std::optional<MetricKind> HitTestModule(int clientX, int clientY) const;
    bool InResizeGrip(int clientX, int clientY) const;
    void ShowContextMenu(POINT screenPt);

    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;
    LayeredSurface surface_;
    HoverEngine hoverEngine_;
    TooltipWindow tooltip_;

    struct ModRect {
        MetricKind kind;
        D2D1_RECT_F rect;
    };
    std::vector<ModRect> hitBoxes_;

    std::shared_ptr<const SystemSnapshot> snapshot_;
    AppConfig* cfg_ = nullptr;
    ThemeDefinition theme_;

    bool dragging_ = false;
    bool resizing_ = false;
    bool mouseTracking_ = false;
    POINT dragStartScreen_{};
    int startWinX_ = 0;
    int startWinY_ = 0;
    int startWinW_ = 300;
    int startWinH_ = 210;
    ULONGLONG lastAnimTick_ = 0;
    bool lastClickThrough_ = false;

    std::function<void()> onConfigChanged_;
    std::function<void(int)> onOpenDashboard_;

    static constexpr UINT_PTR kAnimTimerId = 301;
};

} // namespace byteon
