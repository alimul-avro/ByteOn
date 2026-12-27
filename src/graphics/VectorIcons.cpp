#include "VectorIcons.h"
#include "D2DContext.h"
#include <wrl/client.h>
#include <algorithm>
#include <cmath>

namespace byteon {

namespace {
void FillPoly(ID2D1RenderTarget* rt, ID2D1Brush* brush, const D2D1_POINT_2F* pts, UINT32 count) {
    ID2D1Factory* fac = D2DContext::Instance().Factory();
    if (!fac || !rt || !brush || count < 3) return;
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
    if (FAILED(fac->CreatePathGeometry(&geo))) return;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(&sink))) return;
    sink->BeginFigure(pts[0], D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLines(pts + 1, count - 1);
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    rt->FillGeometry(geo.Get(), brush);
}
} // namespace

void VectorIcons::DrawByteOnMark(ID2D1RenderTarget* rt, const D2D1_RECT_F& rect, bool withBadge, bool darkBadge) {
    if (!rt) return;
    const float w = rect.right - rect.left;
    const float h = rect.bottom - rect.top;
    const float s = std::min(w, h);
    const float ox = rect.left + (w - s) * 0.5f;
    const float oy = rect.top + (h - s) * 0.5f;
    const float u = s / 100.0f;
    auto pt = [&](float x, float y) -> D2D1_POINT_2F { return D2D1::Point2F(ox + x * u, oy + y * u); };

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
    if (withBadge) {
        D2D1_ROUNDED_RECT rr{
            D2D1::RectF(ox + 4 * u, oy + 4 * u, ox + 96 * u, oy + 96 * u),
            21 * u, 21 * u
        };
        rt->CreateSolidColorBrush(
            ToD2D(darkBadge ? ColorRGBA(15, 23, 42, 255) : ColorRGBA(248, 250, 252, 255)), &brush);
        rt->FillRoundedRectangle(rr, brush.Get());
        brush->SetColor(ToD2D(darkBadge ? ColorRGBA(51, 65, 85, 255) : ColorRGBA(203, 213, 225, 255)));
        rt->DrawRoundedRectangle(rr, brush.Get(), std::max(1.0f, 2.2f * u));
    } else {
        rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &brush);
    }

    const float x0 = withBadge ? 24.0f : 14.0f;
    const float y0 = withBadge ? 19.0f : 12.0f;
    const float bw = withBadge ? 54.0f : 72.0f;
    const float bh = withBadge ? 62.0f : 76.0f;
    const float spineW = bw * 0.25f;
    const float gap = bw * 0.06f;
    const float lx = x0 + spineW + gap;
    const float tr = x0 + bw * 0.90f;
    const float br = x0 + bw;
    const float midY = y0 + bh * 0.48f;
    const float beamH = bh * 0.145f;
    const float ch = bw * 0.16f;

    // Spine
    brush->SetColor(ToD2D(darkBadge ? ColorRGBA(34, 211, 238, 255) : ColorRGBA(37, 99, 235, 255)));
    D2D1_POINT_2F spine[] = {
        pt(x0 + ch * 0.45f, y0), pt(x0 + spineW, y0),
        pt(x0 + spineW, y0 + bh), pt(x0 + ch * 0.45f, y0 + bh),
        pt(x0, y0 + bh - ch * 0.45f), pt(x0, y0 + ch * 0.45f)
    };
    FillPoly(rt, brush.Get(), spine, 6);

    // Upper and lower B lobes
    ColorRGBA lobeCol = darkBadge ? ColorRGBA(255, 255, 255, 255) : ColorRGBA(15, 23, 42, 255);
    ColorRGBA cutCol = withBadge
        ? (darkBadge ? ColorRGBA(15, 23, 42, 255) : ColorRGBA(248, 250, 252, 255))
        : ColorRGBA(15, 23, 42, 0);

    brush->SetColor(ToD2D(lobeCol));
    D2D1_POINT_2F upOut[] = {
        pt(lx, y0), pt(tr - ch, y0), pt(tr, y0 + ch),
        pt(tr, midY - beamH * 0.45f - ch * 0.65f),
        pt(tr - ch * 0.75f, midY - beamH * 0.10f), pt(lx, midY - beamH * 0.10f)
    };
    FillPoly(rt, brush.Get(), upOut, 6);

    D2D1_POINT_2F loOut[] = {
        pt(lx, midY + beamH * 0.10f), pt(br - ch * 1.05f, midY + beamH * 0.10f),
        pt(br, midY + beamH * 0.10f + ch * 1.05f), pt(br, y0 + bh - ch),
        pt(br - ch, y0 + bh), pt(lx, y0 + bh)
    };
    FillPoly(rt, brush.Get(), loOut, 6);

    if (withBadge) {
        const float inY = beamH * 0.92f;
        const float inR = bw * 0.18f;
        brush->SetColor(ToD2D(cutCol));
        D2D1_POINT_2F upIn[] = {
            pt(lx + bw * 0.03f, y0 + inY), pt(tr - inR, y0 + inY),
            pt(tr - inR * 0.72f, y0 + inY + (midY - y0 - inY * 1.45f) * 0.35f),
            pt(tr - inR, midY - beamH * 0.65f), pt(lx + bw * 0.03f, midY - beamH * 0.65f)
        };
        FillPoly(rt, brush.Get(), upIn, 5);
        D2D1_POINT_2F loIn[] = {
            pt(lx + bw * 0.03f, midY + beamH * 0.68f), pt(br - inR, midY + beamH * 0.68f),
            pt(br - inR * 0.72f, y0 + bh - inY - (y0 + bh - midY - inY * 1.45f) * 0.35f),
            pt(br - inR, y0 + bh - inY), pt(lx + bw * 0.03f, y0 + bh - inY)
        };
        FillPoly(rt, brush.Get(), loIn, 5);
    }

    // Signal bridge & node
    const float sx0 = x0 + spineW * 0.50f;
    const float sx1 = tr - ch * 0.55f;
    brush->SetColor(ToD2D(darkBadge ? ColorRGBA(6, 182, 212, 255) : ColorRGBA(37, 99, 235, 255)));
    rt->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(ox + sx0 * u, oy + (midY - beamH * 0.36f) * u, ox + sx1 * u, oy + (midY + beamH * 0.36f) * u),
            beamH * 0.34f * u, beamH * 0.34f * u),
        brush.Get());

    const float dr = bw * 0.072f;
    const float dcx = sx1 + dr * 0.55f;
    brush->SetColor(ToD2D(darkBadge ? ColorRGBA(255, 255, 255, 255) : ColorRGBA(6, 182, 212, 255)));
    rt->FillEllipse(D2D1::Ellipse(pt(dcx, midY), dr * u, dr * u), brush.Get());
}

void VectorIcons::DrawMetricIcon(
    ID2D1RenderTarget* rt,
    MetricKind kind,
    const D2D1_RECT_F& rect,
    ColorRGBA color,
    float secondaryValue,
    bool flag) {
    if (!rt) return;
    const float w = rect.right - rect.left;
    const float h = rect.bottom - rect.top;
    const float s = std::min(w, h);
    const float ox = rect.left + (w - s) * 0.5f;
    const float oy = rect.top + (h - s) * 0.5f;
    const float u = s / 16.0f;
    const float stroke = std::max(1.1f, 1.35f * u);

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt->CreateSolidColorBrush(ToD2D(color), &br);
    if (!br) return;

    auto p = [&](float x, float y) { return D2D1::Point2F(ox + x * u, oy + y * u); };

    switch (kind) {
    case MetricKind::Cpu: {
        // Chip body + core square + pins
        rt->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(ox + 3.5f * u, oy + 3.5f * u, ox + 12.5f * u, oy + 12.5f * u), 1.5f * u, 1.5f * u),
            br.Get(), stroke);
        rt->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(ox + 5.8f * u, oy + 5.8f * u, ox + 10.2f * u, oy + 10.2f * u), 0.7f * u, 0.7f * u),
            br.Get());
        for (float t : {5.5f, 8.0f, 10.5f}) {
            rt->DrawLine(p(t, 1.5f), p(t, 3.2f), br.Get(), stroke);
            rt->DrawLine(p(t, 12.8f), p(t, 14.5f), br.Get(), stroke);
            rt->DrawLine(p(1.5f, t), p(3.2f, t), br.Get(), stroke);
            rt->DrawLine(p(12.8f, t), p(14.5f, t), br.Get(), stroke);
        }
        break;
    }
    case MetricKind::Ram: {
        // Memory module with 3 chips & bottom pins
        rt->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(ox + 1.8f * u, oy + 4.2f * u, ox + 14.2f * u, oy + 10.8f * u), 1.2f * u, 1.2f * u),
            br.Get(), stroke);
        for (float x : {3.5f, 6.8f, 10.1f}) {
            rt->FillRectangle(D2D1::RectF(ox + x * u, oy + 5.8f * u, ox + (x + 2.2f) * u, oy + 9.0f * u), br.Get());
        }
        for (float x : {3.5f, 6.0f, 9.0f, 11.5f}) {
            rt->DrawLine(p(x, 11.0f), p(x, 12.8f), br.Get(), stroke);
        }
        break;
    }
    case MetricKind::Gpu: {
        // Graphics card frame + cooling fan circle
        rt->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(ox + 1.8f * u, oy + 3.5f * u, ox + 14.2f * u, oy + 12.0f * u), 1.6f * u, 1.6f * u),
            br.Get(), stroke);
        rt->DrawEllipse(D2D1::Ellipse(p(6.4f, 7.75f), 2.5f * u, 2.5f * u), br.Get(), stroke);
        rt->FillEllipse(D2D1::Ellipse(p(6.4f, 7.75f), 0.9f * u, 0.9f * u), br.Get());
        rt->DrawLine(p(10.8f, 5.5f), p(12.5f, 5.5f), br.Get(), stroke);
        rt->DrawLine(p(10.8f, 7.8f), p(12.5f, 7.8f), br.Get(), stroke);
        rt->DrawLine(p(10.8f, 10.0f), p(12.5f, 10.0f), br.Get(), stroke);
        break;
    }
    case MetricKind::Network: {
        // Dual directional arrows (down left, up right)
        rt->DrawLine(p(5.0f, 2.5f), p(5.0f, 13.0f), br.Get(), stroke);
        rt->DrawLine(p(2.6f, 10.3f), p(5.0f, 13.2f), br.Get(), stroke);
        rt->DrawLine(p(7.4f, 10.3f), p(5.0f, 13.2f), br.Get(), stroke);

        rt->DrawLine(p(11.0f, 3.0f), p(11.0f, 13.5f), br.Get(), stroke);
        rt->DrawLine(p(8.6f, 5.7f), p(11.0f, 2.8f), br.Get(), stroke);
        rt->DrawLine(p(13.4f, 5.7f), p(11.0f, 2.8f), br.Get(), stroke);
        break;
    }
    case MetricKind::Battery: {
        // Horizontal battery outline + nub + dynamic fill level
        rt->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(ox + 1.5f * u, oy + 4.2f * u, ox + 12.8f * u, oy + 11.8f * u), 1.4f * u, 1.4f * u),
            br.Get(), stroke);
        rt->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(ox + 13.1f * u, oy + 6.2f * u, ox + 14.7f * u, oy + 9.8f * u), 0.6f * u, 0.6f * u),
            br.Get());
        float pct = std::clamp(secondaryValue, 0.0f, 1.0f);
        float fillW = 8.6f * pct;
        if (fillW > 0.5f) {
            rt->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(ox + 2.8f * u, oy + 5.5f * u, ox + (2.8f + fillW) * u, oy + 10.5f * u), 0.6f * u, 0.6f * u),
                br.Get());
        }
        if (flag) {
            // Subtle charging indicator notch
            br->SetColor(D2D1::ColorF(1.0f, 0.85f, 0.25f, 1.0f));
            D2D1_POINT_2F bolt[] = {
                p(8.0f, 3.2f), p(5.6f, 8.0f), p(7.6f, 8.0f),
                p(6.4f, 12.8f), p(9.8f, 7.3f), p(7.8f, 7.3f)
            };
            FillPoly(rt, br.Get(), bolt, 6);
        }
        break;
    }
    case MetricKind::Power: {
        // Lightning bolt icon for system power consumption
        D2D1_POINT_2F bolt[] = {
            p(9.2f, 1.8f), p(4.0f, 8.8f), p(8.0f, 8.8f),
            p(6.8f, 14.2f), p(12.2f, 7.0f), p(8.2f, 7.0f)
        };
        FillPoly(rt, br.Get(), bolt, 6);
        break;
    }
    case MetricKind::Storage:
    default: {
        // Drive enclosure + activity LED dot
        rt->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(ox + 2.5f * u, oy + 2.8f * u, ox + 13.5f * u, oy + 13.2f * u), 1.6f * u, 1.6f * u),
            br.Get(), stroke);
        rt->DrawLine(p(2.8f, 9.6f), p(13.2f, 9.6f), br.Get(), stroke);
        rt->FillEllipse(D2D1::Ellipse(p(11.0f, 11.4f), 0.9f * u, 0.9f * u), br.Get());
        break;
    }
    }
}

void VectorIcons::DrawNavIcon(ID2D1RenderTarget* rt, NavIconKind kind, const D2D1_RECT_F& rect, ColorRGBA color) {
    switch (kind) {
    case NavIconKind::Cpu: DrawMetricIcon(rt, MetricKind::Cpu, rect, color); return;
    case NavIconKind::Memory: DrawMetricIcon(rt, MetricKind::Ram, rect, color); return;
    case NavIconKind::Gpu: DrawMetricIcon(rt, MetricKind::Gpu, rect, color); return;
    case NavIconKind::Network: DrawMetricIcon(rt, MetricKind::Network, rect, color); return;
    case NavIconKind::Storage: DrawMetricIcon(rt, MetricKind::Storage, rect, color); return;
    case NavIconKind::Battery: DrawMetricIcon(rt, MetricKind::Battery, rect, color, 0.75f, false); return;
    case NavIconKind::Power: DrawMetricIcon(rt, MetricKind::Power, rect, color); return;
    case NavIconKind::Analyzer: break;
    default: break;
    }

    if (!rt) return;
    const float w = rect.right - rect.left;
    const float h = rect.bottom - rect.top;
    const float s = std::min(w, h);
    const float ox = rect.left + (w - s) * 0.5f;
    const float oy = rect.top + (h - s) * 0.5f;
    const float u = s / 16.0f;
    const float stroke = std::max(1.1f, 1.35f * u);

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt->CreateSolidColorBrush(ToD2D(color), &br);
    if (!br) return;
    auto p = [&](float x, float y) { return D2D1::Point2F(ox + x * u, oy + y * u); };

    switch (kind) {
    case NavIconKind::Overview: {
        // 4-tile grid
        rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(ox + 2.2f * u, oy + 2.2f * u, ox + 7.0f * u, oy + 7.0f * u), u, u), br.Get(), stroke);
        rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(ox + 9.0f * u, oy + 2.2f * u, ox + 13.8f * u, oy + 7.0f * u), u, u), br.Get(), stroke);
        rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(ox + 2.2f * u, oy + 9.0f * u, ox + 7.0f * u, oy + 13.8f * u), u, u), br.Get(), stroke);
        rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(ox + 9.0f * u, oy + 9.0f * u, ox + 13.8f * u, oy + 13.8f * u), u, u), br.Get(), stroke);
        break;
    }
    case NavIconKind::Processes: {
        // Task list / process bars
        for (float ry : {3.6f, 8.0f, 12.4f}) {
            rt->FillEllipse(D2D1::Ellipse(p(3.0f, ry), 1.0f * u, 1.0f * u), br.Get());
            rt->DrawLine(p(5.4f, ry), p(13.8f, ry), br.Get(), stroke);
        }
        break;
    }
    case NavIconKind::Taskbar: {
        // Screen + bottom bar highlight
        rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(ox + 1.8f * u, oy + 2.8f * u, ox + 14.2f * u, oy + 13.2f * u), 1.4f * u, 1.4f * u), br.Get(), stroke);
        rt->FillRectangle(D2D1::RectF(ox + 2.4f * u, oy + 10.2f * u, ox + 13.6f * u, oy + 12.6f * u), br.Get());
        break;
    }
    case NavIconKind::Floating: {
        // Overlapping window cards
        rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(ox + 2.0f * u, oy + 2.4f * u, ox + 10.8f * u, oy + 9.8f * u), 1.2f * u, 1.2f * u), br.Get(), stroke);
        rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(ox + 5.6f * u, oy + 6.4f * u, ox + 14.0f * u, oy + 13.6f * u), 1.2f * u, 1.2f * u), br.Get());
        break;
    }
    case NavIconKind::Themes: {
        // Color palette circle + swatches
        rt->DrawEllipse(D2D1::Ellipse(p(8.0f, 8.0f), 5.6f * u, 5.6f * u), br.Get(), stroke);
        rt->FillEllipse(D2D1::Ellipse(p(6.0f, 6.2f), 1.0f * u, 1.0f * u), br.Get());
        rt->FillEllipse(D2D1::Ellipse(p(9.8f, 6.0f), 1.0f * u, 1.0f * u), br.Get());
        rt->FillEllipse(D2D1::Ellipse(p(10.5f, 9.5f), 1.0f * u, 1.0f * u), br.Get());
        break;
    }
    case NavIconKind::Settings: {
        // Gear ring + spokes
        rt->DrawEllipse(D2D1::Ellipse(p(8.0f, 8.0f), 2.4f * u, 2.4f * u), br.Get(), stroke);
        rt->DrawEllipse(D2D1::Ellipse(p(8.0f, 8.0f), 5.0f * u, 5.0f * u), br.Get(), stroke);
        for (int i = 0; i < 4; ++i) {
            float ang = i * 3.1415926f * 0.25f;
            float dx = std::cos(ang) * 6.3f;
            float dy = std::sin(ang) * 6.3f;
            rt->DrawLine(p(8.0f + dx * 0.78f, 8.0f + dy * 0.78f), p(8.0f + dx, 8.0f + dy), br.Get(), stroke);
            rt->DrawLine(p(8.0f - dx * 0.78f, 8.0f - dy * 0.78f), p(8.0f - dx, 8.0f - dy), br.Get(), stroke);
        }
        break;
    }
    case NavIconKind::Analyzer: {
        // Folder tree: root bar with two indented child bars
        rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(ox + 1.6f * u, oy + 2.4f * u, ox + 9.0f * u, oy + 5.2f * u), 0.8f * u, 0.8f * u), br.Get());
        rt->DrawLine(p(4.0f, 5.4f), p(4.0f, 12.0f), br.Get(), stroke);
        rt->DrawLine(p(4.0f, 8.0f), p(6.4f, 8.0f), br.Get(), stroke);
        rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(ox + 6.4f * u, oy + 6.8f * u, ox + 14.4f * u, oy + 9.4f * u), 0.8f * u, 0.8f * u), br.Get());
        rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(ox + 6.4f * u, oy + 10.8f * u, ox + 11.2f * u, oy + 13.4f * u), 0.8f * u, 0.8f * u), br.Get());
        break;
    }
    case NavIconKind::About:
    default: {
        // Info circle + i
        rt->DrawEllipse(D2D1::Ellipse(p(8.0f, 8.0f), 5.6f * u, 5.6f * u), br.Get(), stroke);
        rt->FillEllipse(D2D1::Ellipse(p(8.0f, 5.2f), 0.85f * u, 0.85f * u), br.Get());
        rt->DrawLine(p(8.0f, 7.4f), p(8.0f, 11.4f), br.Get(), stroke * 1.1f);
        break;
    }
    }
}

} // namespace byteon
