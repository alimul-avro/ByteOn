#pragma once

#include "../core/Json.h"
#include "../core/Types.h"
#include <string>

namespace byteon {

enum class NumberAlignment : uint8_t {
    Left = 0,
    Right = 1,
    Center = 2
};

enum class FontTarget : uint8_t {
    Global = 0,
    Cpu,
    Ram,
    Gpu,
    Network,
    Battery,
    Storage,
    Power,
    FloatingPanel,
    Dashboard,
    Tooltip
};

struct FontSpec {
    std::wstring family = L"Segoe UI Variable Text";
    float sizePt = 9.5f;
    int weight = 500;           // 100..900 (400 normal, 600 semibold, 700 bold)
    bool italic = false;
    float letterSpacing = 0.0f; // em / DIPs extra tracking
    bool tabularNumbers = true; // monospaced digits for zero jitter
    float textScale = 1.0f;     // 0.75..1.50
    NumberAlignment numberAlign = NumberAlignment::Right;
    bool overrideGlobal = false; // used on per-module entries

    bool operator==(const FontSpec& o) const {
        return family == o.family &&
               sizePt == o.sizePt &&
               weight == o.weight &&
               italic == o.italic &&
               letterSpacing == o.letterSpacing &&
               tabularNumbers == o.tabularNumbers &&
               textScale == o.textScale &&
               numberAlign == o.numberAlign &&
               overrideGlobal == o.overrideGlobal;
    }

    JsonValue ToJson() const;
    static FontSpec FromJson(const JsonValue& v);
};

struct TypographyConfig {
    FontSpec global;
    FontSpec cpu;
    FontSpec ram;
    FontSpec gpu;
    FontSpec network;
    FontSpec battery;
    FontSpec storage;
    FontSpec power;
    FontSpec floatingPanel;
    FontSpec dashboard;
    FontSpec tooltip;

    TypographyConfig() {
        dashboard.family = L"Segoe UI Variable Display";
        dashboard.sizePt = 10.5f;
        dashboard.weight = 400;
        tooltip.sizePt = 9.5f;
    }

    const FontSpec& ResolveFor(FontTarget target) const {
        switch (target) {
        case FontTarget::Cpu: return cpu.overrideGlobal ? cpu : global;
        case FontTarget::Ram: return ram.overrideGlobal ? ram : global;
        case FontTarget::Gpu: return gpu.overrideGlobal ? gpu : global;
        case FontTarget::Network: return network.overrideGlobal ? network : global;
        case FontTarget::Battery: return battery.overrideGlobal ? battery : global;
        case FontTarget::Storage: return storage.overrideGlobal ? storage : global;
        case FontTarget::Power: return power.overrideGlobal ? power : global;
        case FontTarget::FloatingPanel: return floatingPanel.overrideGlobal ? floatingPanel : global;
        case FontTarget::Dashboard: return dashboard.overrideGlobal ? dashboard : global;
        case FontTarget::Tooltip: return tooltip.overrideGlobal ? tooltip : global;
        case FontTarget::Global:
        default:
            return global;
        }
    }

    FontSpec& MutableFor(FontTarget target) {
        switch (target) {
        case FontTarget::Cpu: return cpu;
        case FontTarget::Ram: return ram;
        case FontTarget::Gpu: return gpu;
        case FontTarget::Network: return network;
        case FontTarget::Battery: return battery;
        case FontTarget::Storage: return storage;
        case FontTarget::Power: return power;
        case FontTarget::FloatingPanel: return floatingPanel;
        case FontTarget::Dashboard: return dashboard;
        case FontTarget::Tooltip: return tooltip;
        case FontTarget::Global:
        default:
            return global;
        }
    }

    static FontTarget TargetFromMetric(MetricKind m) {
        switch (m) {
        case MetricKind::Cpu: return FontTarget::Cpu;
        case MetricKind::Ram: return FontTarget::Ram;
        case MetricKind::Gpu: return FontTarget::Gpu;
        case MetricKind::Network: return FontTarget::Network;
        case MetricKind::Battery: return FontTarget::Battery;
        case MetricKind::Storage: return FontTarget::Storage;
        case MetricKind::Power: return FontTarget::Power;
        default: return FontTarget::Global;
        }
    }

    JsonValue ToJson() const;
    static TypographyConfig FromJson(const JsonValue& v);
};

} // namespace byteon
