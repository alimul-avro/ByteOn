#pragma once

#include "../config/ConfigModel.h"
#include "../interaction/HoverEngine.h"
#include "../monitoring/Snapshot.h"
#include "../theme/ThemeTypes.h"
#include <d2d1_1.h>
#include <memory>
#include <optional>
#include <vector>

namespace byteon {

struct ModuleHitBox {
    MetricKind kind = MetricKind::Cpu;
    D2D1_RECT_F rect{};
};

struct TaskbarLayoutMetrics {
    float widthDip = 220.0f;
    float heightDip = 40.0f;
    std::vector<ModuleHitBox> hitBoxes;
};

class TaskbarRenderer {
public:
    static std::vector<TaskbarModuleConfig> ActiveModules(
        const TaskbarConfig& tbCfg,
        const SystemSnapshot& snap);

    static TaskbarLayoutMetrics Render(
        ID2D1RenderTarget* rt,
        float availableWidthDip,
        float heightDip,
        const SystemSnapshot& snap,
        const AppConfig& cfg,
        const ThemeDefinition& theme,
        const HoverEngine* hoverEngine,
        bool drawBackgroundPanel = true);

    static TaskbarLayoutMetrics Measure(
        float heightDip,
        const SystemSnapshot& snap,
        const AppConfig& cfg);

    static uint64_t ComputeRenderSignature(
        float heightDip,
        const SystemSnapshot& snap,
        const AppConfig& cfg,
        const ThemeDefinition& theme,
        const HoverEngine* hoverEngine);
};

} // namespace byteon
