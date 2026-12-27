#pragma once

#include "DashboardContext.h"

namespace byteon {

class DashboardPages {
public:
    // Renders the active page into contentRect (scrollable). Returns total content height in DIPs.
    static float RenderActivePage(
        ID2D1RenderTarget* rt,
        const D2D1_RECT_F& contentRect,
        float scrollY,
        DashboardState& state,
        UiInputState& input);

    static float RenderOverview(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
    static float RenderCpu(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
    static float RenderMemory(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
    static float RenderGpu(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
    static float RenderNetwork(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
    static float RenderStorage(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
    static float RenderBattery(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
    static float RenderProcesses(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
    static float RenderPower(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);

    static float RenderTaskbar(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
    static float RenderFloating(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
    static float RenderThemes(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
    static float RenderSettings(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
    static float RenderAbout(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
    static float RenderAnalyzer(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in);
};

} // namespace byteon
