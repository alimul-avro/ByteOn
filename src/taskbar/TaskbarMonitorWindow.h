#pragma once

#include "../config/ConfigModel.h"
#include "../graphics/D2DContext.h"
#include "../interaction/HoverEngine.h"
#include "../interaction/TooltipWindow.h"
#include "../monitoring/Snapshot.h"
#include "TaskbarRenderer.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace byteon {

class TaskbarMonitorWindow {
public:
    using ActionCallback = std::function<void(ModuleClickAction, MetricKind)>;
    using CommandCallback = std::function<void(UINT commandId)>;

    enum MenuCmd : UINT {
        CmdOpenDashboard = 40001,
        CmdTaskbarSettings = 40002,
        CmdToggleFloating = 40003,
        CmdToggleTaskbar = 40004,
        CmdOpenThemes = 40005,
        CmdOpenTaskManager = 40006,
        CmdExitApp = 40007,
        CmdToggleStartWithWindows = 40008,
        CmdToggleStartMinimized = 40009,
        CmdProfileBase = 41000,
        CmdThemeBase = 42000
    };

    TaskbarMonitorWindow() = default;
    ~TaskbarMonitorWindow();

    bool Create(HINSTANCE hInst);
    void Destroy();

    void SetCallbacks(
        ActionCallback onAction,
        CommandCallback onCommand,
        std::function<void(std::vector<std::pair<std::string, std::string>>& profiles,
                           std::vector<std::pair<std::string, std::string>>& themes)> onMenuPopulate);

    void UpdateState(
        const std::shared_ptr<const SystemSnapshot>& snap,
        const AppConfig& cfg,
        const ThemeDefinition& theme);

    static std::vector<std::wstring> EnumerateDisplayLabels();

    void RefreshPositionAndRender(bool forceReposition = false);
    HWND GetHwnd() const { return hwnd_; }
    bool IsEmbeddedMode() const { return usingEmbedded_; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void EnsureWindowMode();
    void UpdatePosition(int desiredPxW, int desiredPxH);
    bool IsFullscreenAppActive() const;
    static void CALLBACK WinEventProc(HWINEVENTHOOK hook, DWORD event, HWND hwnd, LONG idObject, LONG idChild, DWORD dwEventThread, DWORD dwmsEventTime);
    std::optional<MetricKind> HitTest(int clientX, int clientY) const;
    RECT GetModuleScreenRect(MetricKind kind) const;
    void ShowContextMenu(POINT screenPt);

    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND shellTrayWnd_ = nullptr;
    HWND trayNotifyWnd_ = nullptr;
    bool usingEmbedded_ = false;
    UINT taskbarCreatedMsg_ = 0;

    LayeredSurface surface_;
    HoverEngine hoverEngine_;
    TooltipWindow tooltip_;
    std::vector<ModuleHitBox> hitBoxes_;

    std::shared_ptr<const SystemSnapshot> snapshot_;
    AppConfig cfg_;
    ThemeDefinition theme_;

    bool mouseTracking_ = false;
    bool menuOpen_ = false;
    int lastPxW_ = 0;
    int lastPxH_ = 0;
    int lastPosX_ = 0;
    int lastPosY_ = 0;
    ULONGLONG lastAnimTick_ = 0;
    uint64_t lastRenderSig_ = 0;
    UINT lastDpi_ = 96;
    HWINEVENTHOOK fgHook_ = nullptr;

    ActionCallback onAction_;
    CommandCallback onCommand_;
    std::function<void(std::vector<std::pair<std::string, std::string>>&,
                       std::vector<std::pair<std::string, std::string>>&)> onMenuPopulate_;

    static constexpr UINT_PTR kAnimTimerId = 201;
    static constexpr UINT_PTR kZOrderTimerId = 202;
};

} // namespace byteon
