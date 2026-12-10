#pragma once

#include "../core/Types.h"
#include "../graphics/D2DContext.h"
#include "../monitoring/Snapshot.h"
#include "../theme/ThemeTypes.h"
#include "../typography/TypographyTypes.h"
#include "HoverTypes.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <memory>
#include <optional>
#include <vector>

namespace byteon {

class TooltipWindow {
public:
    TooltipWindow() = default;
    ~TooltipWindow();

    bool Create(HINSTANCE hInst);
    void Destroy();

    void ScheduleShow(MetricKind metric, RECT anchorScreenRect);
    void Hide();
    void UpdateData(
        const std::shared_ptr<const SystemSnapshot>& snap,
        const ThemeDefinition& theme,
        const TypographyConfig& typo,
        const TooltipConfig& cfg,
        const AnimationConfig& animCfg);

    bool IsVisible() const { return visible_ || alpha_ > 0.01f; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
    void RenderAndPresent();

    struct Row {
        std::wstring label;
        std::wstring value;
    };
    void BuildContent(MetricKind metric, std::wstring& title, std::vector<Row>& rows) const;

    HWND hwnd_ = nullptr;
    LayeredSurface surface_;
    std::shared_ptr<const SystemSnapshot> snapshot_;
    ThemeDefinition theme_;
    TypographyConfig typo_;
    TooltipConfig cfg_;
    AnimationConfig animCfg_;

    std::optional<MetricKind> activeMetric_;
    std::optional<MetricKind> pendingMetric_;
    RECT anchorRect_{};
    bool visible_ = false;
    bool targetVisible_ = false;
    float alpha_ = 0.0f;
    ULONGLONG lastStepTick_ = 0;

    static constexpr UINT_PTR kDelayTimerId = 101;
    static constexpr UINT_PTR kAnimTimerId = 102;
};

} // namespace byteon
