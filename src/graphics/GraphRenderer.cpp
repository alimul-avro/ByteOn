#include "GraphRenderer.h"
#include "D2DContext.h"
#include <wrl/client.h>
#include <algorithm>
#include <cmath>

namespace byteon {

JsonValue GraphRenderConfig::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("visible", visible);
    v.Set("style", static_cast<int>(style));
    v.Set("lineThickness", static_cast<double>(lineThickness));
    v.Set("fillOpacity", static_cast<double>(fillOpacity));
    v.Set("gradientFill", gradientFill);
    v.Set("showGrid", showGrid);
    v.Set("smoothCurves", smoothCurves);
    v.Set("taskbarGraphWidth", taskbarGraphWidth);
    v.Set("historySeconds", historySeconds);
    v.Set("bgOpacity", static_cast<double>(bgOpacity));
    v.Set("overrideColors", overrideColors);
    v.Set("cpuColor", cpuColor.ToHex(true));
    v.Set("ramColor", ramColor.ToHex(true));
    v.Set("gpuColor", gpuColor.ToHex(true));
    v.Set("netDownColor", netDownColor.ToHex(true));
    v.Set("netUpColor", netUpColor.ToHex(true));
    v.Set("batteryColor", batteryColor.ToHex(true));
    v.Set("storageColor", storageColor.ToHex(true));
    v.Set("powerColor", powerColor.ToHex(true));
    return v;
}

GraphRenderConfig GraphRenderConfig::FromJson(const JsonValue& v) {
    GraphRenderConfig g;
    if (!v.IsObject()) return g;
    if (v.Has("visible")) g.visible = v.Get("visible").AsBool(true);
    if (v.Has("style")) g.style = static_cast<GraphVisualStyle>(std::clamp(v.Get("style").AsInt(1), 0, 3));
    if (v.Has("lineThickness")) g.lineThickness = std::clamp(static_cast<float>(v.Get("lineThickness").AsDouble(1.75)), 0.75f, 4.5f);
    if (v.Has("fillOpacity")) g.fillOpacity = std::clamp(static_cast<float>(v.Get("fillOpacity").AsDouble(0.28)), 0.0f, 0.90f);
    if (v.Has("gradientFill")) g.gradientFill = v.Get("gradientFill").AsBool(true);
    if (v.Has("showGrid")) g.showGrid = v.Get("showGrid").AsBool(true);
    if (v.Has("smoothCurves")) g.smoothCurves = v.Get("smoothCurves").AsBool(true);
    if (v.Has("taskbarGraphWidth")) g.taskbarGraphWidth = std::clamp(v.Get("taskbarGraphWidth").AsInt(42), 20, 120);
    if (v.Has("historySeconds")) g.historySeconds = std::clamp(v.Get("historySeconds").AsInt(60), 15, 300);
    if (v.Has("bgOpacity")) g.bgOpacity = std::clamp(static_cast<float>(v.Get("bgOpacity").AsDouble(0.16)), 0.0f, 1.0f);
    if (v.Has("overrideColors")) g.overrideColors = v.Get("overrideColors").AsBool(false);
    auto rd = [&](const char* k, ColorRGBA& c) {
        if (v.Has(k)) c = ColorRGBA::FromHex(v.Get(k).AsString(), c);
    };
    rd("cpuColor", g.cpuColor);
    rd("ramColor", g.ramColor);
    rd("gpuColor", g.gpuColor);
    rd("netDownColor", g.netDownColor);
    rd("netUpColor", g.netUpColor);
    rd("batteryColor", g.batteryColor);
    rd("storageColor", g.storageColor);
    rd("powerColor", g.powerColor);
    return g;
}

void GraphRenderer::Draw(
    ID2D1RenderTarget* rt,
    const D2D1_RECT_F& rect,
    const std::vector<Series>& seriesList,
    float minVal,
    float maxVal,
    const GraphRenderConfig& cfg,
    const ThemeDefinition& theme,
    bool compact) {
    if (!rt) return;
    const float w = rect.right - rect.left;
    const float h = rect.bottom - rect.top;
    if (w <= 4.0f || h <= 4.0f) return;

    ID2D1Factory* fac = D2DContext::Instance().Factory();
    if (!fac) return;

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt->CreateSolidColorBrush(ToD2D(theme.palette.surfaceAlt.WithOpacity(cfg.bgOpacity)), &br);
    if (!br) return;

    const float radius = compact ? 3.0f : 6.0f;
    D2D1_ROUNDED_RECT bgRr{rect, radius, radius};
    if (cfg.bgOpacity > 0.01f) {
        rt->FillRoundedRectangle(bgRr, br.Get());
    }

    if (cfg.showGrid && !compact) {
        br->SetColor(ToD2D(theme.palette.border.WithOpacity(0.35f)));
        for (int i = 1; i <= 3; ++i) {
            float gy = rect.top + h * (static_cast<float>(i) / 4.0f);
            rt->DrawLine(D2D1::Point2F(rect.left + 2.0f, gy), D2D1::Point2F(rect.right - 2.0f, gy), br.Get(), 0.75f);
        }
        for (int i = 1; i <= 5; ++i) {
            float gx = rect.left + w * (static_cast<float>(i) / 6.0f);
            rt->DrawLine(D2D1::Point2F(gx, rect.top + 2.0f), D2D1::Point2F(gx, rect.bottom - 2.0f), br.Get(), 0.75f);
        }
    }

    if (maxVal <= minVal) maxVal = minVal + 1.0f;
    const float pad = compact ? 1.5f : 3.0f;
    const float plotW = std::max(1.0f, w - pad * 2.0f);
    const float plotH = std::max(1.0f, h - pad * 2.0f);
    const float baseY = rect.bottom - pad;

    rt->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    for (const auto& s : seriesList) {
        if (s.values.empty()) continue;
        std::vector<D2D1_POINT_2F> pts;
        const size_t n = s.values.size();
        pts.reserve(n == 1 ? 2 : n);
        if (n == 1) {
            float norm = std::clamp((s.values[0] - minVal) / (maxVal - minVal), 0.0f, 1.0f);
            float y = baseY - norm * plotH;
            pts.push_back(D2D1::Point2F(rect.left + pad, y));
            pts.push_back(D2D1::Point2F(rect.right - pad, y));
        } else {
            for (size_t i = 0; i < n; ++i) {
                float tx = static_cast<float>(i) / static_cast<float>(n - 1);
                float norm = std::clamp((s.values[i] - minVal) / (maxVal - minVal), 0.0f, 1.0f);
                float x = rect.left + pad + tx * plotW;
                float y = baseY - norm * plotH;
                pts.push_back(D2D1::Point2F(x, y));
            }
        }

        auto buildStrokePath = [&](bool closeForFill) -> Microsoft::WRL::ComPtr<ID2D1PathGeometry> {
            Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
            if (FAILED(fac->CreatePathGeometry(&geo))) return nullptr;
            Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(geo->Open(&sink))) return nullptr;

            sink->BeginFigure(pts[0], closeForFill ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
            if (cfg.smoothCurves && pts.size() >= 3) {
                for (size_t i = 0; i + 1 < pts.size(); ++i) {
                    const D2D1_POINT_2F p0 = (i == 0) ? pts[0] : pts[i - 1];
                    const D2D1_POINT_2F p1 = pts[i];
                    const D2D1_POINT_2F p2 = pts[i + 1];
                    const D2D1_POINT_2F p3 = (i + 2 < pts.size()) ? pts[i + 2] : pts.back();
                    D2D1_POINT_2F c1{
                        p1.x + (p2.x - p0.x) / 6.0f,
                        std::clamp(p1.y + (p2.y - p0.y) / 6.0f, rect.top + pad, baseY)
                    };
                    D2D1_POINT_2F c2{
                        p2.x - (p3.x - p1.x) / 6.0f,
                        std::clamp(p2.y - (p3.y - p1.y) / 6.0f, rect.top + pad, baseY)
                    };
                    sink->AddBezier(D2D1::BezierSegment(c1, c2, p2));
                }
            } else {
                sink->AddLines(pts.data() + 1, static_cast<UINT32>(pts.size() - 1));
            }

            if (closeForFill) {
                sink->AddLine(D2D1::Point2F(pts.back().x, baseY));
                sink->AddLine(D2D1::Point2F(pts.front().x, baseY));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            } else {
                sink->EndFigure(D2D1_FIGURE_END_OPEN);
            }
            sink->Close();
            return geo;
        };

        const bool drawArea = (cfg.style == GraphVisualStyle::Area || cfg.style == GraphVisualStyle::Historical ||
                               cfg.style == GraphVisualStyle::Mini) && cfg.fillOpacity > 0.01f;
        if (drawArea) {
            if (auto fillGeo = buildStrokePath(true)) {
                if (cfg.gradientFill) {
                    D2D1_GRADIENT_STOP stops[2] = {
                        {0.0f, ToD2D(s.color.WithOpacity(cfg.fillOpacity))},
                        {1.0f, ToD2D(s.color.WithOpacity(0.02f))}
                    };
                    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> sc;
                    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> lgb;
                    if (SUCCEEDED(rt->CreateGradientStopCollection(stops, 2, &sc)) &&
                        SUCCEEDED(rt->CreateLinearGradientBrush(
                            D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, rect.top), D2D1::Point2F(0, baseY)),
                            sc.Get(), &lgb))) {
                        rt->FillGeometry(fillGeo.Get(), lgb.Get());
                    }
                } else {
                    br->SetColor(ToD2D(s.color.WithOpacity(cfg.fillOpacity)));
                    rt->FillGeometry(fillGeo.Get(), br.Get());
                }
            }
        }

        if (auto lineGeo = buildStrokePath(false)) {
            br->SetColor(ToD2D(s.color));
            float lw = compact ? std::min(1.5f, cfg.lineThickness) : cfg.lineThickness;
            rt->DrawGeometry(lineGeo.Get(), br.Get(), lw);
        }
    }

    rt->PopAxisAlignedClip();

    if (!compact && cfg.bgOpacity > 0.01f) {
        br->SetColor(ToD2D(theme.palette.border.WithOpacity(0.55f)));
        rt->DrawRoundedRectangle(bgRr, br.Get(), 0.75f);
    }
}

} // namespace byteon
