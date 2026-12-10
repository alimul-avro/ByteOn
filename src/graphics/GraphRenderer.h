#pragma once

#include "../core/Json.h"
#include "../theme/ThemeTypes.h"
#include <d2d1_1.h>
#include <vector>

namespace byteon {

enum class GraphVisualStyle : uint8_t {
    Line = 0,
    Area = 1,
    Mini = 2,
    Historical = 3
};

struct GraphRenderConfig {
    bool visible = true;
    GraphVisualStyle style = GraphVisualStyle::Area;
    float lineThickness = 1.75f;
    float fillOpacity = 0.28f;
    bool gradientFill = true;
    bool showGrid = true;
    bool smoothCurves = true;
    int taskbarGraphWidth = 42;
    int historySeconds = 60;
    float bgOpacity = 0.16f;
    bool overrideColors = false;
    ColorRGBA cpuColor{56, 189, 248, 255};
    ColorRGBA ramColor{168, 85, 247, 255};
    ColorRGBA gpuColor{34, 211, 238, 255};
    ColorRGBA netDownColor{34, 197, 94, 255};
    ColorRGBA netUpColor{251, 146, 60, 255};
    ColorRGBA batteryColor{52, 211, 153, 255};
    ColorRGBA storageColor{244, 114, 182, 255};
    ColorRGBA powerColor{245, 158, 11, 255};

    JsonValue ToJson() const;
    static GraphRenderConfig FromJson(const JsonValue& v);
};

class GraphRenderer {
public:
    struct Series {
        std::vector<float> values;
        ColorRGBA color;
    };

    static void Draw(
        ID2D1RenderTarget* rt,
        const D2D1_RECT_F& rect,
        const std::vector<Series>& seriesList,
        float minVal,
        float maxVal,
        const GraphRenderConfig& cfg,
        const ThemeDefinition& theme,
        bool compact = false);
};

} // namespace byteon
