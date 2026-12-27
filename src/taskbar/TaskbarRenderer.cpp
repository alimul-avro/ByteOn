#include "TaskbarRenderer.h"
#include "../core/WinUtils.h"
#include "../graphics/D2DContext.h"
#include "../graphics/GraphRenderer.h"
#include "../graphics/VectorIcons.h"
#include "../typography/TypographyEngine.h"

#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <array>
#include <cstdio>

namespace byteon {

namespace {

constexpr size_t kTaskbarHistMax = 32;

struct ModuleTextContent {
    std::wstring label;
    std::wstring line1;
    std::wstring line2;
    float progress01 = 0.0f;
    ColorRGBA metricColor;
    std::array<float, kTaskbarHistMax> historyBuf{};
    size_t historyCount = 0;
    float historyMax = 100.0f;
    bool chargingFlag = false;
};

ColorRGBA MetricColorFromConfig(MetricKind kind, const AppConfig& cfg, const ThemeDefinition& theme) {
    if (cfg.graphs.overrideColors) {
        switch (kind) {
        case MetricKind::Cpu: return cfg.graphs.cpuColor;
        case MetricKind::Ram: return cfg.graphs.ramColor;
        case MetricKind::Gpu: return cfg.graphs.gpuColor;
        case MetricKind::Network: return cfg.graphs.netDownColor;
        case MetricKind::Battery: return cfg.graphs.batteryColor;
        case MetricKind::Storage: return cfg.graphs.storageColor;
        case MetricKind::Power: return cfg.graphs.powerColor;
        default: break;
        }
    }
    switch (kind) {
    case MetricKind::Cpu: return theme.palette.cpuGraph;
    case MetricKind::Ram: return theme.palette.ramGraph;
    case MetricKind::Gpu: return theme.palette.gpuGraph;
    case MetricKind::Network: return theme.palette.netDownGraph;
    case MetricKind::Battery: return theme.palette.batteryGraph;
    case MetricKind::Storage: return theme.palette.storageGraph;
    case MetricKind::Power: return theme.palette.statusWarn;
    default: return theme.palette.accent;
    }
}

ModuleTextContent BuildModuleContent(
    const TaskbarModuleConfig& mod,
    TaskbarLayoutType layout,
    const SystemSnapshot& snap,
    const AppConfig& cfg,
    const ThemeDefinition& theme) {
    ModuleTextContent out;
    out.label = MetricKindLabel(mod.kind);
    out.metricColor = MetricColorFromConfig(mod.kind, cfg, theme);

    const bool minimal = (layout == TaskbarLayoutType::Minimal || layout == TaskbarLayoutType::Compact);
    const bool detailed = (layout == TaskbarLayoutType::Detailed);
    const bool iconPercent = (layout == TaskbarLayoutType::IconPercent);

    switch (mod.kind) {
    case MetricKind::Cpu: {
        out.progress01 = static_cast<float>(std::clamp(snap.cpu.utilizationPct / 100.0, 0.0, 1.0));
        out.historyCount = snap.history.cpuPct.CopyRecent(out.historyBuf.data(), 30);
        out.historyMax = 100.0f;
        if (iconPercent || minimal) {
            out.line1 = FormatPercent(snap.cpu.utilizationPct, 0);
        } else {
            if (mod.showPrimary) out.line1 = FormatPercent(snap.cpu.utilizationPct, 0);
            if ((mod.showSecondary || detailed) && snap.cpu.temperatureC) {
                if (!out.line1.empty()) out.line1 += L" ";
                out.line1 += FormatTempC(*snap.cpu.temperatureC);
            }
            if ((mod.showTertiary || detailed) && snap.cpu.frequencyMhz > 0.0) {
                out.line2 = FormatFrequencyMhz(snap.cpu.frequencyMhz);
            }
            if (out.line1.empty()) out.line1 = FormatPercent(snap.cpu.utilizationPct, 0);
        }
        break;
    }
    case MetricKind::Ram: {
        out.progress01 = static_cast<float>(std::clamp(snap.memory.utilizationPct / 100.0, 0.0, 1.0));
        out.historyCount = snap.history.ramPct.CopyRecent(out.historyBuf.data(), 30);
        out.historyMax = 100.0f;
        if (iconPercent) {
            out.line1 = FormatPercent(snap.memory.utilizationPct, 0);
        } else if (minimal) {
            out.line1 = FormatPercent(snap.memory.utilizationPct, 0);
        } else {
            if (mod.showPrimary) out.line1 = FormatPercent(snap.memory.utilizationPct, 0);
            if (mod.showSecondary || detailed) {
                std::wstring gb = FormatBytes(snap.memory.usedBytes, 1);
                if (layout == TaskbarLayoutType::Vertical || detailed) {
                    out.line2 = gb;
                } else {
                    if (!out.line1.empty()) out.line1 += L" ";
                    out.line1 = mod.showPrimary ? (FormatPercent(snap.memory.utilizationPct, 0) + L" · " + gb) : gb;
                }
            }
            if (out.line1.empty()) out.line1 = FormatPercent(snap.memory.utilizationPct, 0);
        }
        break;
    }
    case MetricKind::Gpu: {
        const auto* g = snap.gpu.Primary();
        const double pct = g ? g->utilizationPct : 0.0;
        out.progress01 = static_cast<float>(std::clamp(pct / 100.0, 0.0, 1.0));
        out.historyCount = snap.history.gpuPct.CopyRecent(out.historyBuf.data(), 30);
        out.historyMax = 100.0f;
        if (iconPercent || minimal) {
            out.line1 = FormatPercent(pct, 0);
        } else {
            out.line1 = FormatPercent(pct, 0);
            if (g && (mod.showSecondary || detailed) && g->temperatureC) {
                out.line1 += L" " + FormatTempC(*g->temperatureC);
            }
            if (g && (mod.showTertiary || detailed) && g->dedicatedTotalBytes > 0) {
                out.line2 = FormatBytes(g->dedicatedUsedBytes, 1);
            }
        }
        break;
    }
    case MetricKind::Network: {
        out.historyCount = snap.history.netDownKbps.CopyRecent(out.historyBuf.data(), 30);
        float maxKbps = 64.0f;
        for (size_t hi = 0; hi < out.historyCount; ++hi) maxKbps = std::max(maxKbps, out.historyBuf[hi] * 1.15f);
        out.historyMax = maxKbps;
        out.progress01 = std::clamp(static_cast<float>(snap.network.downBytesPerSec / 1024.0) / maxKbps, 0.0f, 1.0f);

        if (iconPercent) {
            out.line1 = FormatSpeed(snap.network.combinedBytesPerSec, true);
        } else if (minimal) {
            out.line1 = L"↓" + FormatSpeed(snap.network.downBytesPerSec, true);
        } else if (layout == TaskbarLayoutType::Vertical || layout == TaskbarLayoutType::Standard ||
                   layout == TaskbarLayoutType::Detailed || layout == TaskbarLayoutType::IconValueGraph ||
                   layout == TaskbarLayoutType::Custom) {
            if (mod.showPrimary && mod.showSecondary) {
                if (layout == TaskbarLayoutType::Horizontal || layout == TaskbarLayoutType::TextOnly) {
                    out.line1 = L"↓" + FormatSpeed(snap.network.downBytesPerSec, true) +
                                L" ↑" + FormatSpeed(snap.network.upBytesPerSec, true);
                } else {
                    out.line1 = L"↓" + FormatSpeed(snap.network.downBytesPerSec, true);
                    out.line2 = L"↑" + FormatSpeed(snap.network.upBytesPerSec, true);
                }
            } else if (mod.showPrimary) {
                out.line1 = L"↓" + FormatSpeed(snap.network.downBytesPerSec, true);
            } else if (mod.showSecondary) {
                out.line1 = L"↑" + FormatSpeed(snap.network.upBytesPerSec, true);
            } else {
                out.line1 = FormatSpeed(snap.network.combinedBytesPerSec, true);
            }
        } else {
            out.line1 = L"↓" + FormatSpeed(snap.network.downBytesPerSec, true);
        }
        break;
    }
    case MetricKind::Battery: {
        out.progress01 = static_cast<float>(std::clamp(snap.battery.percentage / 100.0, 0.0, 1.0));
        out.historyCount = snap.history.batteryPct.CopyRecent(out.historyBuf.data(), 30);
        out.historyMax = 100.0f;
        out.chargingFlag = (snap.battery.state == BatteryChargeState::Charging);
        if (snap.battery.percentage <= 20.0 && !snap.battery.acOnline) {
            out.metricColor = theme.palette.statusCritical;
        } else if (out.chargingFlag) {
            out.metricColor = theme.palette.statusGood;
        }
        out.line1 = FormatPercent(snap.battery.percentage, 0);
        if (!minimal && !iconPercent && (mod.showSecondary || detailed)) {
            if (out.chargingFlag) out.line1 += L" ⚡";
            else if (snap.battery.state == BatteryChargeState::FullOnAC) out.line1 += L" AC";
        }
        if ((mod.showTertiary || detailed) && snap.battery.estimatedRemainingSeconds && *snap.battery.estimatedRemainingSeconds > 0) {
            out.line2 = FormatDuration(*snap.battery.estimatedRemainingSeconds);
        }
        break;
    }
    case MetricKind::Power: {
        out.historyCount = snap.history.totalPowerW.CopyRecent(out.historyBuf.data(), 30);
        float maxW = 25.0f;
        for (size_t hi = 0; hi < out.historyCount; ++hi) maxW = std::max(maxW, out.historyBuf[hi] * 1.25f);
        out.historyMax = maxW;
        out.progress01 = snap.power.totalSystemWatts
            ? std::clamp(static_cast<float>(*snap.power.totalSystemWatts) / maxW, 0.0f, 1.0f)
            : 0.0f;

        if (iconPercent || minimal) {
            out.line1 = snap.power.totalSystemWatts ? FormatWatts(*snap.power.totalSystemWatts, 0) : L"N/A";
        } else {
            if (mod.showPrimary && snap.power.totalSystemWatts) {
                out.line1 = FormatWatts(*snap.power.totalSystemWatts, 1);
            }
            std::wstring sub;
            if ((mod.showSecondary || detailed) && snap.power.cpuPackageWatts) {
                sub = L"CPU " + FormatWatts(*snap.power.cpuPackageWatts, 1);
            }
            if ((mod.showTertiary || detailed) && snap.power.gpuWatts) {
                if (!sub.empty()) sub += L" ";
                sub += L"GPU " + FormatWatts(*snap.power.gpuWatts, 1);
            }
            if (!sub.empty()) {
                if (out.line1.empty()) {
                    out.line1 = sub;
                } else if (layout == TaskbarLayoutType::Horizontal || layout == TaskbarLayoutType::TextOnly) {
                    out.line1 += L" (" + sub + L")";
                } else {
                    out.line2 = sub;
                }
            }
            if (out.line1.empty()) {
                out.line1 = snap.power.totalSystemWatts ? FormatWatts(*snap.power.totalSystemWatts, 1) : L"N/A";
            }
        }
        break;
    }
    case MetricKind::Storage:
    default: {
        out.progress01 = static_cast<float>(std::clamp(snap.storage.activeTimePct / 100.0, 0.0, 1.0));
        out.historyCount = snap.history.diskActivePct.CopyRecent(out.historyBuf.data(), 30);
        out.historyMax = 100.0f;
        if (iconPercent || minimal) {
            out.line1 = FormatPercent(snap.storage.activeTimePct, 0);
        } else {
            out.line1 = FormatPercent(snap.storage.activeTimePct, 0);
            if (mod.showSecondary || detailed) {
                out.line2 = L"R " + FormatSpeed(snap.storage.readBytesPerSec, true) +
                            L" W " + FormatSpeed(snap.storage.writeBytesPerSec, true);
            }
        }
        break;
    }
    }
    return out;
}

DWRITE_TEXT_ALIGNMENT ToDWriteAlign(NumberAlignment a) {
    switch (a) {
    case NumberAlignment::Left: return DWRITE_TEXT_ALIGNMENT_LEADING;
    case NumberAlignment::Center: return DWRITE_TEXT_ALIGNMENT_CENTER;
    case NumberAlignment::Right:
    default:
        return DWRITE_TEXT_ALIGNMENT_TRAILING;
    }
}

ColorRGBA EnsureReadableOnTaskbar(ColorRGBA c, bool isLightBackdrop) {
    const float luma = (0.299f * c.r + 0.587f * c.g + 0.114f * c.b) / 255.0f;
    if (isLightBackdrop && luma > 0.54f) {
        return ColorRGBA(
            static_cast<uint8_t>(std::clamp(c.r * 0.58f, 0.0f, 255.0f)),
            static_cast<uint8_t>(std::clamp(c.g * 0.58f, 0.0f, 255.0f)),
            static_cast<uint8_t>(std::clamp(c.b * 0.58f, 0.0f, 255.0f)),
            c.a);
    }
    if (!isLightBackdrop && luma < 0.44f) {
        return ColorRGBA(
            static_cast<uint8_t>(std::clamp(c.r + (255.0f - c.r) * 0.42f, 0.0f, 255.0f)),
            static_cast<uint8_t>(std::clamp(c.g + (255.0f - c.g) * 0.42f, 0.0f, 255.0f)),
            static_cast<uint8_t>(std::clamp(c.b + (255.0f - c.b) * 0.42f, 0.0f, 255.0f)),
            c.a);
    }
    return c;
}

TaskbarGraphStyle ResolveEffectiveGraphStyle(TaskbarLayoutType layout, const TaskbarConfig& tb) {
    if (layout == TaskbarLayoutType::IconOnly || layout == TaskbarLayoutType::Minimal) {
        return TaskbarGraphStyle::None;
    }
    if (layout == TaskbarLayoutType::IconValueGraph && tb.graphStyle == TaskbarGraphStyle::None) {
        return TaskbarGraphStyle::SparklineArea;
    }
    if (tb.graphStyle != TaskbarGraphStyle::None) {
        return tb.graphStyle;
    }
    return tb.showMiniGraph ? TaskbarGraphStyle::SparklineArea : TaskbarGraphStyle::None;
}

} // namespace

std::vector<TaskbarModuleConfig> TaskbarRenderer::ActiveModules(
    const TaskbarConfig& tbCfg,
    const SystemSnapshot& snap) {
    std::vector<TaskbarModuleConfig> out;
    for (const auto& m : tbCfg.modules) {
        if (!m.enabled) continue;
        // Desktop systems without a battery never display irrelevant battery indicator
        if (m.kind == MetricKind::Battery && !snap.battery.present) continue;
        out.push_back(m);
    }
    return out;
}

TaskbarLayoutMetrics TaskbarRenderer::Measure(
    float heightDip,
    const SystemSnapshot& snap,
    const AppConfig& cfg) {
    ThemeDefinition dummy;
    return Render(nullptr, 4096.0f, heightDip, snap, cfg, dummy, nullptr, false);
}

TaskbarLayoutMetrics TaskbarRenderer::Render(
    ID2D1RenderTarget* rt,
    float availableWidthDip,
    float heightDip,
    const SystemSnapshot& snap,
    const AppConfig& cfg,
    const ThemeDefinition& theme,
    const HoverEngine* hoverEngine,
    bool drawBackgroundPanel) {
    TaskbarLayoutMetrics metrics;
    metrics.heightDip = std::max(24.0f, heightDip);

    const auto& tb = cfg.taskbar;
    const auto activeMods = ActiveModules(tb, snap);
    if (activeMods.empty()) {
        metrics.widthDip = 36.0f;
        return metrics;
    }

    const TaskbarLayoutType layout = tb.layout;
    const bool showIcons = (layout == TaskbarLayoutType::TextOnly) ? false
                         : (layout == TaskbarLayoutType::IconOnly || layout == TaskbarLayoutType::IconPercent ||
                            layout == TaskbarLayoutType::IconValueGraph) ? true
                         : tb.showIcons;
    const bool showLabels = (layout == TaskbarLayoutType::IconOnly || layout == TaskbarLayoutType::IconPercent ||
                             layout == TaskbarLayoutType::Minimal) ? false
                          : (layout == TaskbarLayoutType::TextOnly) ? true
                          : tb.showLabels;
    const TaskbarGraphStyle effGraph = ResolveEffectiveGraphStyle(layout, tb);
    const bool showSideGraph = (effGraph == TaskbarGraphStyle::SparklineArea ||
                                effGraph == TaskbarGraphStyle::SparklineLine ||
                                effGraph == TaskbarGraphStyle::MiniBars);

    const float padX = static_cast<float>(tb.paddingPx);
    const float modGap = static_cast<float>(tb.spacingPx);
    const float sepExtra = (tb.separator == TaskbarSeparatorStyle::Pipe || tb.separator == TaskbarSeparatorStyle::Dot)
                         ? 10.0f : 0.0f;
    const float iconSize = std::clamp(metrics.heightDip * 0.42f, 13.0f, 18.0f);
    const float graphW = showSideGraph ? static_cast<float>(cfg.graphs.taskbarGraphWidth) : 0.0f;

    struct ComputedModule {
        TaskbarModuleConfig cfg;
        ModuleTextContent content;
        FontSpec font;
        float w = 0.0f;
        float textW = 0.0f;
        float labelW = 0.0f;
        bool twoLine = false;
    };

    std::vector<ComputedModule> items;
    items.reserve(activeMods.size());

    float totalModulesW = 0.0f;
    for (const auto& mod : activeMods) {
        ComputedModule cm;
        cm.cfg = mod;
        cm.content = BuildModuleContent(mod, layout, snap, cfg, theme);
        cm.font = cfg.typography.ResolveFor(TypographyConfig::TargetFromMetric(mod.kind));
        cm.twoLine = (!cm.content.line2.empty()) ||
                     (layout == TaskbarLayoutType::Vertical && showLabels && layout != TaskbarLayoutType::IconOnly);

        if (layout == TaskbarLayoutType::IconOnly) {
            cm.w = std::max(28.0f, iconSize + 14.0f);
        } else {
            float labelW = 0.0f;
            if (showLabels && !cm.twoLine && layout != TaskbarLayoutType::Vertical) {
                std::wstring lblText = (layout == TaskbarLayoutType::TextOnly)
                    ? (cm.content.label + L":") : cm.content.label;
                labelW = TypographyEngine::Instance().MeasureText(lblText, cm.font, cm.font.sizePt * cm.font.textScale * 0.85f, 600).width;
            } else if (showLabels && cm.twoLine && cm.content.line2.empty()) {
                labelW = TypographyEngine::Instance().MeasureText(cm.content.label, cm.font, cm.font.sizePt * cm.font.textScale * 0.78f, 600).width;
            }
            cm.labelW = labelW;

            float valPt = cm.twoLine ? (cm.font.sizePt * cm.font.textScale * 0.84f) : (cm.font.sizePt * cm.font.textScale);
            float w1 = TypographyEngine::Instance().MeasureText(cm.content.line1, cm.font, valPt, cm.font.weight).width;
            float w2 = cm.content.line2.empty() ? 0.0f
                : TypographyEngine::Instance().MeasureText(cm.content.line2, cm.font, valPt * 0.92f, cm.font.weight).width;
            cm.textW = std::max(w1, w2);

            float innerW = 10.0f; // internal left+right margin
            if (showIcons) innerW += iconSize + 5.0f;
            if (cm.twoLine) {
                innerW += std::max(cm.labelW, cm.textW) + 4.0f;
            } else {
                if (showLabels && cm.labelW > 0.0f) innerW += cm.labelW + 5.0f;
                innerW += cm.textW + 4.0f;
            }
            if (showSideGraph) innerW += graphW + 6.0f;

            cm.w = (mod.customWidthPx > 0) ? static_cast<float>(mod.customWidthPx) : std::ceil(innerW);
        }

        totalModulesW += cm.w;
        items.push_back(std::move(cm));
    }

    const float totalGapsW = (items.size() > 1)
        ? static_cast<float>(items.size() - 1) * (modGap + sepExtra)
        : 0.0f;
    const float desiredW = padX * 2.0f + totalModulesW + totalGapsW;
    metrics.widthDip = std::min(desiredW, availableWidthDip);

    float startX = padX;
    const float contentSpan = totalModulesW + totalGapsW;
    if (rt && contentSpan + padX * 2.0f <= metrics.widthDip + 0.5f) {
        if (tb.alignment == TaskbarAlignment::Center) {
            startX = (metrics.widthDip - contentSpan) * 0.5f;
        } else if (tb.alignment == TaskbarAlignment::Right) {
            startX = metrics.widthDip - padX - contentSpan;
        }
    }

    // Draw outer taskbar panel background / blend mode
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    if (rt) {
        rt->CreateSolidColorBrush(ToD2D(theme.palette.background), &br);
        if (drawBackgroundPanel && br) {
            D2D1_RECT_F outer = D2D1::RectF(0.5f, 1.5f, metrics.widthDip - 0.5f, metrics.heightDip - 1.5f);
            float rad = std::min(theme.style.cornerRadius, (metrics.heightDip - 4.0f) * 0.5f);
            if (tb.surfaceStyle == TaskbarSurfaceStyle::SeamlessBlend || tb.surfaceStyle == TaskbarSurfaceStyle::AccentBar) {
                // Alpha = 1/255 keeps layered window 100% hit-testable while visually blending onto Windows taskbar
                br->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 1.0f / 255.0f));
                rt->FillRectangle(D2D1::RectF(0.0f, 0.0f, metrics.widthDip, metrics.heightDip), br.Get());
            } else if (tb.surfaceStyle == TaskbarSurfaceStyle::FrostedPill) {
                const float glassAlpha = theme.style.isDark ? 0.68f : 0.74f;
                br->SetColor(ToD2D(theme.palette.surface.WithOpacity(glassAlpha)));
                rt->FillRoundedRectangle(D2D1::RoundedRect(outer, rad, rad), br.Get());
                br->SetColor(ToD2D(theme.palette.border.WithOpacity(0.45f)));
                rt->DrawRoundedRectangle(D2D1::RoundedRect(outer, rad, rad), br.Get(), 1.0f);
            } else {
                br->SetColor(ToD2D(theme.palette.background.WithOpacity(theme.style.backgroundOpacity)));
                rt->FillRoundedRectangle(D2D1::RoundedRect(outer, rad, rad), br.Get());
                if (theme.style.borderThickness > 0.0f) {
                    br->SetColor(ToD2D(theme.palette.border.WithOpacity(0.75f)));
                    rt->DrawRoundedRectangle(D2D1::RoundedRect(outer, rad, rad), br.Get(), theme.style.borderThickness);
                }
            }
        }
    }

    const bool lightBackdrop = !theme.style.isDark;
    const ColorRGBA adaptiveFg = lightBackdrop ? ColorRGBA(18, 24, 38, 255) : ColorRGBA(244, 248, 255, 255);
    const ColorRGBA adaptiveLbl = lightBackdrop ? ColorRGBA(58, 70, 90, 235) : ColorRGBA(186, 198, 218, 235);

    float curX = startX;
    const float modTop = 3.0f;
    const float modBot = metrics.heightDip - 3.0f;
    const float modH = std::max(18.0f, modBot - modTop);

    for (size_t i = 0; i < items.size(); ++i) {
        const auto& cm = items[i];
        D2D1_RECT_F modRect = D2D1::RectF(curX, modTop, curX + cm.w, modBot);
        metrics.hitBoxes.push_back({cm.cfg.kind, modRect});

        if (rt && br) {
            const HoverEffectType hovEff = cfg.hover.ResolveFor(cm.cfg.kind);
            const float hovProg = hoverEngine ? hoverEngine->ProgressFor(cm.cfg.kind) : 0.0f;

            if (hoverEngine && hovProg > 0.01f) {
                hoverEngine->DrawHoverBackground(rt, modRect, cm.cfg.kind, hovEff, hovProg, theme, cfg.hover);
            }

            const float itemOpacity = hoverEngine ? hoverEngine->ModulateItemOpacity(hovEff, hovProg) : 1.0f;
            ColorRGBA readableMetric = EnsureReadableOnTaskbar(cm.content.metricColor, lightBackdrop);
            ColorRGBA textCol = theme.palette.foreground;
            ColorRGBA labelCol = theme.palette.secondaryText;
            ColorRGBA iconCol = readableMetric;
            ColorRGBA netUpCol = EnsureReadableOnTaskbar(theme.palette.netUpGraph, lightBackdrop);

            if (tb.colorMode == TaskbarColorMode::MetricColored) {
                textCol = readableMetric;
                labelCol = adaptiveLbl;
                iconCol = readableMetric;
            } else if (tb.colorMode == TaskbarColorMode::AdaptiveTaskbar) {
                textCol = adaptiveFg;
                labelCol = adaptiveLbl;
                iconCol = adaptiveFg;
                netUpCol = adaptiveFg;
            } else if (tb.colorMode == TaskbarColorMode::ThresholdHeatmap) {
                ColorRGBA heat = (cm.content.progress01 < 0.50f) ? theme.palette.statusGood
                    : (cm.content.progress01 < 0.80f ? theme.palette.statusWarn : theme.palette.statusCritical);
                heat = EnsureReadableOnTaskbar(heat, lightBackdrop);
                textCol = heat;
                labelCol = adaptiveLbl;
                iconCol = heat;
                netUpCol = heat;
            }

            if (hoverEngine && hovProg > 0.01f) {
                textCol = hoverEngine->ModulateTextColor(textCol, hovEff, hovProg, theme, cfg.hover);
                iconCol = hoverEngine->ModulateIconColor(iconCol, hovEff, hovProg, theme, cfg.hover);
            }
            textCol = textCol.WithOpacity(itemOpacity);
            labelCol = labelCol.WithOpacity(itemOpacity);
            iconCol = iconCol.WithOpacity(itemOpacity);
            netUpCol = netUpCol.WithOpacity(itemOpacity);

            // Backdrop fill / bar chart variations behind numbers (0px extra horizontal width)
            if (effGraph == TaskbarGraphStyle::BackdropGraph && cm.content.historyCount > 0) {
                D2D1_RECT_F bgRc = D2D1::RectF(modRect.left + 2.0f, modRect.top + 3.0f, modRect.right - 2.0f, modRect.bottom - 2.0f);
                GraphRenderConfig bgCfg = cfg.graphs;
                bgCfg.style = GraphVisualStyle::Area;
                bgCfg.showGrid = false;
                bgCfg.fillOpacity = 0.24f;
                bgCfg.lineThickness = 1.1f;
                bgCfg.bgOpacity = 0.0f;
                if (cfg.monitoring.lowEndMode) {
                    bgCfg.smoothCurves = false;
                    bgCfg.gradientFill = false;
                }
                std::vector<float> vals(cm.content.historyBuf.begin(), cm.content.historyBuf.begin() + cm.content.historyCount);
                GraphRenderer::Draw(rt, bgRc, {{std::move(vals), iconCol}}, 0.0f, cm.content.historyMax, bgCfg, theme, true);
            } else if (effGraph == TaskbarGraphStyle::BackdropBars && cm.content.historyCount > 0) {
                const float bgLeft = (showIcons && layout != TaskbarLayoutType::IconOnly)
                    ? (modRect.left + iconSize + 9.0f) : (modRect.left + 3.0f);
                const float bgRight = std::max(bgLeft + 10.0f, modRect.right - 3.0f);
                const float availW = bgRight - bgLeft;
                const size_t kBars = std::clamp<size_t>(static_cast<size_t>(availW / 4.2f), 8, 16);
                const float gapPx = 1.5f;
                const float barW = std::max(1.8f, (availW - gapPx * static_cast<float>(kBars - 1)) / static_cast<float>(kBars));
                const float barBottom = modRect.bottom - 1.5f;
                const float maxBarH = std::max(5.0f, modH * 0.46f);

                const size_t nHist = cm.content.historyCount;
                std::array<float, 16> win{};
                float minV = cm.content.historyBuf[0];
                float maxV = cm.content.historyBuf[0];
                size_t maxIdx = 0;
                for (size_t bi = 0; bi < kBars; ++bi) {
                    size_t histIdx = (nHist >= kBars) ? (nHist - kBars + bi) : (bi * nHist / kBars);
                    float v = std::max(0.0f, cm.content.historyBuf[histIdx]);
                    win[bi] = v;
                    if (bi == 0 || v < minV) minV = v;
                    if (bi == 0 || v > maxV) {
                        maxV = v;
                        maxIdx = bi;
                    }
                }

                const float hMax = std::max(0.01f, cm.content.historyMax);
                const float span = std::max(maxV - minV, hMax * 0.14f);
                const float baseLow = std::max(0.0f, minV - span * 0.10f);

                for (size_t bi = 0; bi < kBars; ++bi) {
                    const float v = win[bi];
                    const float absNorm = std::clamp(v / hMax, 0.0f, 1.0f);
                    const float relNorm = std::clamp((v - baseLow) / span, 0.0f, 1.0f);
                    const float barNorm = (maxV <= 0.01f) ? 0.06f
                        : std::clamp(0.22f * absNorm + 0.78f * relNorm, 0.07f, 1.0f);
                    const float bx = bgLeft + static_cast<float>(bi) * (barW + gapPx);
                    const float bh = std::max(2.0f, maxBarH * barNorm);

                    ColorRGBA barCol = iconCol;
                    float op = lightBackdrop ? 0.14f : 0.16f;
                    if (absNorm >= 0.75f) {
                        barCol = (absNorm >= 0.88f) ? EnsureReadableOnTaskbar(theme.palette.statusCritical, lightBackdrop)
                                                    : EnsureReadableOnTaskbar(theme.palette.statusWarn, lightBackdrop);
                        op = lightBackdrop ? 0.30f : 0.34f;
                    } else if (relNorm >= 0.72f) {
                        op = lightBackdrop ? 0.28f : 0.32f;
                    } else if (relNorm >= 0.38f) {
                        op = lightBackdrop ? 0.20f : 0.23f;
                    }

                    br->SetColor(ToD2D(barCol.WithOpacity(op)));
                    rt->FillRoundedRectangle(D2D1::RoundedRect(
                        D2D1::RectF(bx, barBottom - bh, bx + barW, barBottom), 1.0f, 1.0f), br.Get());

                    if (bi == maxIdx && maxV > minV + 0.5f) {
                        br->SetColor(ToD2D(barCol.WithOpacity(0.70f)));
                        rt->FillRectangle(D2D1::RectF(bx, barBottom - bh, bx + barW, barBottom - bh + 1.2f), br.Get());
                    }
                }
            }

            float ix = modRect.left + 5.0f;

            if (layout == TaskbarLayoutType::IconOnly) {
                float icoX = modRect.left + (cm.w - iconSize) * 0.5f;
                float icoY = modRect.top + (modH - iconSize) * 0.5f - 2.0f;
                VectorIcons::DrawMetricIcon(rt, cm.cfg.kind,
                    D2D1::RectF(icoX, icoY, icoX + iconSize, icoY + iconSize),
                    iconCol, cm.content.progress01, cm.content.chargingFlag);
                // Tiny utilization indicator bar beneath icon
                br->SetColor(ToD2D(theme.palette.border.WithOpacity(0.55f)));
                D2D1_RECT_F barBg = D2D1::RectF(modRect.left + 5.0f, modRect.bottom - 4.5f, modRect.right - 5.0f, modRect.bottom - 2.0f);
                rt->FillRoundedRectangle(D2D1::RoundedRect(barBg, 1.0f, 1.0f), br.Get());
                br->SetColor(ToD2D(iconCol));
                float fillW = (barBg.right - barBg.left) * cm.content.progress01;
                if (fillW > 1.0f) {
                    rt->FillRoundedRectangle(D2D1::RoundedRect(
                        D2D1::RectF(barBg.left, barBg.top, barBg.left + fillW, barBg.bottom), 1.0f, 1.0f), br.Get());
                }
            } else {
                if (showIcons) {
                    float iy = modRect.top + (modH - iconSize) * 0.5f;
                    VectorIcons::DrawMetricIcon(rt, cm.cfg.kind,
                        D2D1::RectF(ix, iy, ix + iconSize, iy + iconSize),
                        iconCol, cm.content.progress01, cm.content.chargingFlag);
                    ix += iconSize + 5.0f;
                }

                const float textAreaW = std::max(10.0f, cm.w - (ix - modRect.left) - 5.0f - (showSideGraph ? (graphW + 6.0f) : 0.0f));
                if (cm.twoLine) {
                    const float rowH = modH * 0.5f;
                    const float pt = cm.font.sizePt * cm.font.textScale * 0.84f;
                    if (!cm.content.line2.empty()) {
                        if (auto tl1 = TypographyEngine::Instance().CreateLayout(
                                cm.content.line1, cm.font, textAreaW, rowH,
                                ToDWriteAlign(cm.font.numberAlign), DWRITE_PARAGRAPH_ALIGNMENT_CENTER, pt, cm.font.weight)) {
                            br->SetColor(ToD2D(textCol));
                            rt->DrawTextLayout(D2D1::Point2F(ix, modRect.top), tl1.Get(), br.Get());
                        }
                        if (auto tl2 = TypographyEngine::Instance().CreateLayout(
                                cm.content.line2, cm.font, textAreaW, rowH,
                                ToDWriteAlign(cm.font.numberAlign), DWRITE_PARAGRAPH_ALIGNMENT_CENTER, pt * 0.92f, cm.font.weight)) {
                            br->SetColor(ToD2D(cm.cfg.kind == MetricKind::Network ? netUpCol : labelCol));
                            rt->DrawTextLayout(D2D1::Point2F(ix, modRect.top + rowH), tl2.Get(), br.Get());
                        }
                    } else {
                        // Top row = label, bottom row = value
                        if (auto ll = TypographyEngine::Instance().CreateLayout(
                                cm.content.label, cm.font, textAreaW, rowH,
                                DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, pt * 0.88f, 600)) {
                            br->SetColor(ToD2D(labelCol));
                            rt->DrawTextLayout(D2D1::Point2F(ix, modRect.top), ll.Get(), br.Get());
                        }
                        if (auto tl = TypographyEngine::Instance().CreateLayout(
                                cm.content.line1, cm.font, textAreaW, rowH,
                                ToDWriteAlign(cm.font.numberAlign), DWRITE_PARAGRAPH_ALIGNMENT_CENTER, pt, cm.font.weight)) {
                            br->SetColor(ToD2D(textCol));
                            rt->DrawTextLayout(D2D1::Point2F(ix, modRect.top + rowH), tl.Get(), br.Get());
                        }
                    }
                } else {
                    float vx = ix;
                    float vw = textAreaW;
                    if (showLabels && cm.labelW > 0.0f) {
                        std::wstring lblText = (layout == TaskbarLayoutType::TextOnly)
                            ? (cm.content.label + L":") : cm.content.label;
                        if (auto ll = TypographyEngine::Instance().CreateLayout(
                                lblText, cm.font, cm.labelW + 2.0f, modH,
                                DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
                                cm.font.sizePt * cm.font.textScale * 0.85f, 600)) {
                            br->SetColor(ToD2D(labelCol));
                            rt->DrawTextLayout(D2D1::Point2F(ix, modRect.top), ll.Get(), br.Get());
                        }
                        vx += cm.labelW + 5.0f;
                        vw = std::max(8.0f, textAreaW - cm.labelW - 5.0f);
                    }
                    if (auto tl = TypographyEngine::Instance().CreateLayout(
                            cm.content.line1, cm.font, vw, modH,
                            ToDWriteAlign(cm.font.numberAlign), DWRITE_PARAGRAPH_ALIGNMENT_CENTER)) {
                        br->SetColor(ToD2D(textCol));
                        rt->DrawTextLayout(D2D1::Point2F(vx, modRect.top), tl.Get(), br.Get());
                    }
                }

                if (showSideGraph) {
                    float gx = modRect.right - 5.0f - graphW;
                    D2D1_RECT_F gRect = D2D1::RectF(gx, modRect.top + 3.0f, gx + graphW, modRect.bottom - 3.0f);
                    if (effGraph == TaskbarGraphStyle::MiniBars) {
                        // Draw 8 rounded vertical equalizer bars from most recent history samples
                        const size_t barCount = 8;
                        const float gapPx = 1.5f;
                        const float innerPad = 2.0f;
                        const float availW = std::max(8.0f, (gRect.right - gRect.left) - innerPad * 2.0f);
                        const float barW = std::max(2.0f, (availW - gapPx * (barCount - 1)) / static_cast<float>(barCount));
                        const float maxBarH = std::max(4.0f, (gRect.bottom - gRect.top) - 4.0f);
                        const float hMax = std::max(0.01f, cm.content.historyMax);
                        const size_t nHist = cm.content.historyCount;
                        for (size_t bi = 0; bi < barCount; ++bi) {
                            float valNorm = 0.05f;
                            if (nHist > 0) {
                                size_t histIdx = (nHist >= barCount) ? (nHist - barCount + bi)
                                                                     : (bi * nHist / barCount);
                                valNorm = std::clamp(cm.content.historyBuf[histIdx] / hMax, 0.0f, 1.0f);
                            }
                            const float bx = gRect.left + innerPad + static_cast<float>(bi) * (barW + gapPx);
                            br->SetColor(ToD2D(theme.palette.border.WithOpacity(0.24f)));
                            rt->FillRoundedRectangle(D2D1::RoundedRect(
                                D2D1::RectF(bx, gRect.top + 2.0f, bx + barW, gRect.bottom - 2.0f), 1.0f, 1.0f), br.Get());
                            const float bh = std::max(2.0f, maxBarH * valNorm);
                            br->SetColor(ToD2D(iconCol));
                            rt->FillRoundedRectangle(D2D1::RoundedRect(
                                D2D1::RectF(bx, (gRect.bottom - 2.0f) - bh, bx + barW, gRect.bottom - 2.0f), 1.0f, 1.0f), br.Get());
                        }
                    } else {
                        GraphRenderConfig miniCfg = cfg.graphs;
                        miniCfg.style = (effGraph == TaskbarGraphStyle::SparklineLine)
                            ? GraphVisualStyle::Line : GraphVisualStyle::Mini;
                        miniCfg.showGrid = false;
                        if (effGraph == TaskbarGraphStyle::SparklineLine) {
                            miniCfg.fillOpacity = 0.0f;
                        }
                        if (cfg.monitoring.lowEndMode) {
                            miniCfg.smoothCurves = false;
                            miniCfg.gradientFill = false;
                        }
                        std::vector<float> vals(cm.content.historyBuf.begin(), cm.content.historyBuf.begin() + cm.content.historyCount);
                        GraphRenderer::Draw(rt, gRect, {{std::move(vals), iconCol}}, 0.0f, cm.content.historyMax, miniCfg, theme, true);
                    }
                }

                // Inline meter (0px extra width) or AccentBar surface underline
                if (effGraph == TaskbarGraphStyle::InlineMeter) {
                    D2D1_RECT_F trk = D2D1::RectF(modRect.left + 5.0f, modRect.bottom - 3.0f, modRect.right - 5.0f, modRect.bottom - 0.6f);
                    br->SetColor(ToD2D(theme.palette.border.WithOpacity(0.32f)));
                    rt->FillRoundedRectangle(D2D1::RoundedRect(trk, 1.2f, 1.2f), br.Get());
                    float fw = (trk.right - trk.left) * cm.content.progress01;
                    if (fw > 1.5f) {
                        br->SetColor(ToD2D(iconCol.WithOpacity(0.92f)));
                        rt->FillRoundedRectangle(D2D1::RoundedRect(
                            D2D1::RectF(trk.left, trk.top, trk.left + fw, trk.bottom), 1.2f, 1.2f), br.Get());
                    }
                } else if (tb.surfaceStyle == TaskbarSurfaceStyle::AccentBar) {
                    D2D1_RECT_F acc = D2D1::RectF(modRect.left + 6.0f, modRect.bottom - 2.2f, modRect.right - 6.0f, modRect.bottom - 0.4f);
                    br->SetColor(ToD2D(iconCol.WithOpacity(0.88f)));
                    rt->FillRoundedRectangle(D2D1::RoundedRect(acc, 1.0f, 1.0f), br.Get());
                }
            }
        }

        curX += cm.w;
        if (i + 1 < items.size()) {
            if (rt && br && (tb.separator == TaskbarSeparatorStyle::Pipe || tb.separator == TaskbarSeparatorStyle::Dot)) {
                const float sepX = curX + (modGap + sepExtra) * 0.5f;
                br->SetColor(ToD2D(theme.palette.border.WithOpacity(0.8f)));
                if (tb.separator == TaskbarSeparatorStyle::Pipe) {
                    rt->DrawLine(D2D1::Point2F(sepX, modTop + 5.0f), D2D1::Point2F(sepX, modBot - 5.0f), br.Get(), 1.0f);
                } else {
                    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sepX, (modTop + modBot) * 0.5f), 1.5f, 1.5f), br.Get());
                }
            }
            curX += modGap + sepExtra;
        }
    }

    return metrics;
}

uint64_t TaskbarRenderer::ComputeRenderSignature(
    float heightDip,
    const SystemSnapshot& snap,
    const AppConfig& cfg,
    const ThemeDefinition& theme,
    const HoverEngine* hoverEngine) {
    uint64_t h = 14695981039346656037ULL;
    auto mix = [&](uint64_t v) {
        h ^= v;
        h *= 1099511628211ULL;
    };
    auto mixStr = [&](const std::wstring& s) {
        for (wchar_t c : s) mix(static_cast<uint64_t>(c));
        mix(0xFF01ULL);
    };
    for (char c : theme.id) mix(static_cast<uint64_t>(c));
    mix(theme.style.isDark ? 1ULL : 0ULL);
    mix(static_cast<uint64_t>(std::round(heightDip * 10.0f)));
    mix(static_cast<uint64_t>(cfg.taskbar.layout));
    mix(static_cast<uint64_t>(cfg.taskbar.surfaceStyle));
    mix(static_cast<uint64_t>(cfg.taskbar.colorMode));
    mix(static_cast<uint64_t>(cfg.taskbar.graphStyle));
    mix(static_cast<uint64_t>(cfg.taskbar.separator));
    mix(static_cast<uint64_t>(cfg.taskbar.alignment));
    mix(static_cast<uint64_t>(cfg.taskbar.spacingPx));
    mix(static_cast<uint64_t>(cfg.taskbar.paddingPx));
    mix((cfg.taskbar.showIcons ? 1ULL : 0ULL) | (cfg.taskbar.showLabels ? 2ULL : 0ULL) |
        (cfg.taskbar.showMiniGraph ? 4ULL : 0ULL) | (cfg.monitoring.lowEndMode ? 8ULL : 0ULL) |
        (snap.alertActive ? 16ULL : 0ULL));

    const auto mods = ActiveModules(cfg.taskbar, snap);
    mix(mods.size());
    for (const auto& m : mods) {
        mix(static_cast<uint64_t>(m.kind));
        auto content = BuildModuleContent(m, cfg.taskbar.layout, snap, cfg, theme);
        mixStr(content.line1);
        mixStr(content.line2);
        mix(static_cast<uint64_t>(content.progress01 * 255.0f));
        mix(content.chargingFlag ? 1ULL : 0ULL);
        for (size_t hi = 0; hi < content.historyCount; ++hi) {
            mix(static_cast<uint64_t>(content.historyBuf[hi] * 10.0f));
        }
        if (hoverEngine) {
            mix(static_cast<uint64_t>(hoverEngine->ProgressFor(m.kind) * 255.0f));
        }
    }
    return h;
}

} // namespace byteon
