#pragma once

#include "../core/Types.h"
#include "../theme/ThemeTypes.h"
#include <d2d1_1.h>

namespace byteon {

enum class NavIconKind : uint8_t {
    Overview = 0,
    Cpu,
    Memory,
    Gpu,
    Network,
    Storage,
    Battery,
    Processes,
    Power,
    Taskbar,
    Floating,
    Themes,
    Settings,
    About,
    Analyzer
};

class VectorIcons {
public:
    static void DrawByteOnMark(
        ID2D1RenderTarget* rt,
        const D2D1_RECT_F& rect,
        bool withBadge = true,
        bool darkBadge = true);

    static void DrawMetricIcon(
        ID2D1RenderTarget* rt,
        MetricKind kind,
        const D2D1_RECT_F& rect,
        ColorRGBA color,
        float secondaryValue = 0.5f,
        bool flag = false);

    static void DrawNavIcon(
        ID2D1RenderTarget* rt,
        NavIconKind kind,
        const D2D1_RECT_F& rect,
        ColorRGBA color);
};

} // namespace byteon
