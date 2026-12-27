#pragma once

#include "../config/ConfigModel.h"
#include "../monitoring/Snapshot.h"
#include "../theme/ThemeTypes.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace byteon {

class TrayIconManager {
public:
    enum MenuCmd : UINT {
        CmdShowDashboard = 44001,
        CmdToggleTaskbar = 44002,
        CmdToggleFloating = 44003,
        CmdOpenSettings = 44004,
        CmdBatteryDetails = 44005,
        CmdExit = 44006,
        CmdToggleStartWithWindows = 44007,
        CmdToggleStartMinimized = 44008,
        CmdTogglePopover = 44009,
        CmdMuteAlerts = 44010,
        CmdProfileBase = 45000,
        CmdThemeBase = 46000
    };

    void ShowBalloonAlert(const std::wstring& title, const std::wstring& message);

    TrayIconManager() = default;
    ~TrayIconManager();

    bool Create(HINSTANCE hInst);
    void Destroy();

    void Update(
        const std::shared_ptr<const SystemSnapshot>& snap,
        const AppConfig& cfg,
        const ThemeDefinition& theme);

    void SetCallbacks(
        std::function<void(UINT cmd)> onCommand,
        std::function<void(std::vector<std::pair<std::string, std::string>>& profiles,
                           std::vector<std::pair<std::string, std::string>>& themes)> onMenuPopulate);

    void RefreshIconForSystemTheme();

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
    void RegisterTrayIcon();
    void ShowContextMenu();

    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;
    UINT taskbarCreatedMsg_ = 0;
    bool iconAdded_ = false;
    bool lastSystemLight_ = false;

    std::shared_ptr<const SystemSnapshot> snap_;
    AppConfig cfg_;
    ThemeDefinition theme_;

    std::function<void(UINT)> onCommand_;
    std::function<void(std::vector<std::pair<std::string, std::string>>&,
                       std::vector<std::pair<std::string, std::string>>&)> onMenuPopulate_;

    static constexpr UINT kTrayCallbackMsg = WM_APP + 50;
};

} // namespace byteon
