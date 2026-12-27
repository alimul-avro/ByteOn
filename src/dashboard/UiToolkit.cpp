#include "UiToolkit.h"
#include "../core/WinUtils.h"
#include "../graphics/D2DContext.h"
#include "../typography/TypographyEngine.h"

#include <commdlg.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace byteon {

namespace {
bool PointInRect(float x, float y, const D2D1_RECT_F& r) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}
} // namespace

void UiToolkit::DrawLabel(
    ID2D1RenderTarget* rt,
    const std::wstring& text,
    const D2D1_RECT_F& rect,
    ColorRGBA color,
    const FontSpec& spec,
    float overridePt,
    int overrideWeight,
    DWRITE_TEXT_ALIGNMENT hAlign,
    DWRITE_PARAGRAPH_ALIGNMENT vAlign,
    bool wrap) {
    if (!rt || text.empty()) return;
    const float w = std::max(1.0f, rect.right - rect.left);
    const float h = std::max(1.0f, rect.bottom - rect.top);
    auto layout = TypographyEngine::Instance().CreateLayout(
        text, spec, w, h, hAlign, vAlign, overridePt, overrideWeight, wrap);
    if (!layout) return;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt->CreateSolidColorBrush(ToD2D(color), &br);
    if (br) rt->DrawTextLayout(D2D1::Point2F(rect.left, rect.top), layout.Get(), br.Get());
}

void UiToolkit::DrawCard(
    ID2D1RenderTarget* rt,
    const D2D1_RECT_F& rect,
    const ThemeDefinition& theme,
    bool altSurface,
    bool highlighted) {
    if (!rt) return;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    const float rad = std::max(6.0f, theme.style.cornerRadius);
    ColorRGBA bg = altSurface ? theme.palette.surfaceAlt : theme.palette.surface;
    rt->CreateSolidColorBrush(ToD2D(bg), &br);
    rt->FillRoundedRectangle(D2D1::RoundedRect(rect, rad, rad), br.Get());

    ColorRGBA borderCol = highlighted ? theme.palette.accent : theme.palette.border;
    float bw = highlighted ? 1.5f : std::max(1.0f, theme.style.borderThickness);
    rt->CreateSolidColorBrush(ToD2D(borderCol.WithOpacity(highlighted ? 0.95f : 0.7f)), &br);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(rect, rad, rad), br.Get(), bw);
}

void UiToolkit::DrawProgressBar(
    ID2D1RenderTarget* rt,
    const D2D1_RECT_F& rect,
    float progress01,
    ColorRGBA fillColor,
    const ThemeDefinition& theme) {
    if (!rt) return;
    progress01 = std::clamp(progress01, 0.0f, 1.0f);
    const float h = rect.bottom - rect.top;
    const float r = std::min(4.0f, h * 0.5f);
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt->CreateSolidColorBrush(ToD2D(theme.palette.surfaceAlt), &br);
    rt->FillRoundedRectangle(D2D1::RoundedRect(rect, r, r), br.Get());
    rt->CreateSolidColorBrush(ToD2D(theme.palette.border.WithOpacity(0.5f)), &br);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(rect, r, r), br.Get(), 0.75f);

    const float fillW = (rect.right - rect.left) * progress01;
    if (fillW > 1.0f) {
        rt->CreateSolidColorBrush(ToD2D(fillColor), &br);
        rt->FillRoundedRectangle(D2D1::RoundedRect(
            D2D1::RectF(rect.left, rect.top, rect.left + fillW, rect.bottom), r, r), br.Get());
    }
}

bool UiToolkit::DrawButton(
    ID2D1RenderTarget* rt,
    const D2D1_RECT_F& rect,
    const std::wstring& label,
    const ThemeDefinition& theme,
    const TypographyConfig& typo,
    UiInputState& input,
    bool primary,
    bool active,
    bool danger,
    float fontPt) {
    const bool hovered = !input.consumed && PointInRect(input.mouseX, input.mouseY, rect);
    const bool clicked = hovered && input.mouseJustReleased;
    if (clicked) input.consumed = true;

    ColorRGBA bg = theme.palette.surfaceAlt;
    ColorRGBA fg = theme.palette.foreground;
    ColorRGBA brd = theme.palette.border;

    if (danger) {
        bg = hovered ? theme.palette.statusCritical : theme.palette.statusCritical.WithOpacity(0.18f);
        fg = hovered ? ColorRGBA(255, 255, 255, 255) : theme.palette.statusCritical;
        brd = theme.palette.statusCritical.WithOpacity(0.6f);
    } else if (primary) {
        bg = hovered ? theme.palette.accentHover : theme.palette.accent;
        fg = ColorRGBA(255, 255, 255, 255);
        brd = bg;
    } else if (active) {
        bg = theme.palette.active;
        brd = theme.palette.accent;
    } else if (hovered) {
        bg = theme.palette.hover;
    }

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    const float rad = std::min(6.0f, (rect.bottom - rect.top) * 0.45f);
    rt->CreateSolidColorBrush(ToD2D(bg), &br);
    rt->FillRoundedRectangle(D2D1::RoundedRect(rect, rad, rad), br.Get());
    rt->CreateSolidColorBrush(ToD2D(brd), &br);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(rect, rad, rad), br.Get(), 1.0f);

    DrawLabel(rt, label, D2D1::RectF(rect.left + 8, rect.top, rect.right - 8, rect.bottom),
        fg, typo.ResolveFor(FontTarget::Dashboard), fontPt, primary || active ? 600 : 500,
        DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    return clicked;
}

bool UiToolkit::DrawToggle(
    ID2D1RenderTarget* rt,
    const D2D1_RECT_F& rowRect,
    const std::wstring& label,
    const std::wstring& desc,
    bool& value,
    const ThemeDefinition& theme,
    const TypographyConfig& typo,
    UiInputState& input) {
    const float pillW = 42.0f;
    const float pillH = 22.0f;
    const float cy = (rowRect.top + rowRect.bottom) * 0.5f;
    D2D1_RECT_F pill = D2D1::RectF(rowRect.right - pillW, cy - pillH * 0.5f, rowRect.right, cy + pillH * 0.5f);

    const bool hovered = !input.consumed && PointInRect(input.mouseX, input.mouseY, rowRect);
    bool changed = false;
    if (hovered && input.mouseJustReleased) {
        value = !value;
        changed = true;
        input.consumed = true;
    }

    const FontSpec& ds = typo.ResolveFor(FontTarget::Dashboard);
    if (desc.empty()) {
        DrawLabel(rt, label, D2D1::RectF(rowRect.left, rowRect.top, pill.left - 12, rowRect.bottom),
            theme.palette.foreground, ds, 10.0f, 500);
    } else {
        DrawLabel(rt, label, D2D1::RectF(rowRect.left, rowRect.top + 2, pill.left - 12, cy + 2),
            theme.palette.foreground, ds, 10.0f, 500);
        DrawLabel(rt, desc, D2D1::RectF(rowRect.left, cy + 1, pill.left - 12, rowRect.bottom),
            theme.palette.secondaryText, ds, 8.5f, 400);
    }

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    ColorRGBA trackCol = value ? theme.palette.accent : theme.palette.surfaceAlt;
    if (hovered) trackCol = value ? theme.palette.accentHover : theme.palette.hover;
    rt->CreateSolidColorBrush(ToD2D(trackCol), &br);
    rt->FillRoundedRectangle(D2D1::RoundedRect(pill, pillH * 0.5f, pillH * 0.5f), br.Get());

    if (!value) {
        rt->CreateSolidColorBrush(ToD2D(theme.palette.border), &br);
        rt->DrawRoundedRectangle(D2D1::RoundedRect(pill, pillH * 0.5f, pillH * 0.5f), br.Get(), 1.2f);
    }

    const float thumbR = 7.5f;
    const float thumbX = value ? (pill.right - 11.0f) : (pill.left + 11.0f);
    rt->CreateSolidColorBrush(ToD2D(value ? ColorRGBA(255, 255, 255, 255) : theme.palette.secondaryText), &br);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(thumbX, cy), thumbR, thumbR), br.Get());

    return changed;
}

bool UiToolkit::DrawSlider(
    ID2D1RenderTarget* rt,
    int id,
    const D2D1_RECT_F& rowRect,
    const std::wstring& label,
    float& value,
    float minVal,
    float maxVal,
    const std::wstring& suffix,
    int decimals,
    const ThemeDefinition& theme,
    const TypographyConfig& typo,
    UiInputState& input) {
    const float labelW = std::min(190.0f, (rowRect.right - rowRect.left) * 0.42f);
    const float valW = 68.0f;
    D2D1_RECT_F trackHit = D2D1::RectF(rowRect.left + labelW + 8, rowRect.top, rowRect.right - valW - 8, rowRect.bottom);
    const float trackW = std::max(40.0f, trackHit.right - trackHit.left);
    const float cy = (rowRect.top + rowRect.bottom) * 0.5f;

    bool changed = false;
    if (!input.consumed && input.mouseJustPressed && PointInRect(input.mouseX, input.mouseY, trackHit)) {
        input.activeSliderId = id;
        input.consumed = true;
    }
    if (input.activeSliderId == id && input.mouseDown) {
        float t = std::clamp((input.mouseX - trackHit.left) / trackW, 0.0f, 1.0f);
        float nv = minVal + t * (maxVal - minVal);
        if (decimals == 0) nv = std::round(nv);
        if (nv != value) {
            value = nv;
            changed = true;
        }
        input.consumed = true;
    }
    if (input.activeSliderId == id && input.mouseJustReleased) {
        input.activeSliderId = 0;
    }

    const FontSpec& ds = typo.ResolveFor(FontTarget::Dashboard);
    DrawLabel(rt, label, D2D1::RectF(rowRect.left, rowRect.top, rowRect.left + labelW, rowRect.bottom),
        theme.palette.foreground, ds, 9.5f, 500);

    float t = (maxVal > minVal) ? std::clamp((value - minVal) / (maxVal - minVal), 0.0f, 1.0f) : 0.0f;
    D2D1_RECT_F bar = D2D1::RectF(trackHit.left, cy - 2.5f, trackHit.right, cy + 2.5f);
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt->CreateSolidColorBrush(ToD2D(theme.palette.border), &br);
    rt->FillRoundedRectangle(D2D1::RoundedRect(bar, 2.5f, 2.5f), br.Get());

    float thumbX = trackHit.left + t * trackW;
    rt->CreateSolidColorBrush(ToD2D(theme.palette.accent), &br);
    rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(bar.left, bar.top, thumbX, bar.bottom), 2.5f, 2.5f), br.Get());

    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(thumbX, cy), 7.5f, 7.5f), br.Get());
    rt->CreateSolidColorBrush(ToD2D(ColorRGBA(255, 255, 255, 255)), &br);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(thumbX, cy), 4.0f, 4.0f), br.Get());

    wchar_t buf[64];
    std::swprintf(buf, std::size(buf), L"%.*f%s", decimals, value, suffix.c_str());
    DrawLabel(rt, buf, D2D1::RectF(trackHit.right + 8, rowRect.top, rowRect.right, rowRect.bottom),
        theme.palette.secondaryText, ds, 9.5f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);

    return changed;
}

static UiToolkit::DropdownPopupState g_activeDropdown;

namespace {
struct PopupLayout {
    D2D1_RECT_F popRect{};
    float itemH = 28.0f;
    int maxVisible = 1;
    int startIdx = 0;
};

PopupLayout ComputeDropdownLayout(
    float viewportW,
    float viewportH,
    const UiToolkit::DropdownPopupState& st) {
    PopupLayout pl;
    const int count = static_cast<int>(st.options.size());
    const float maxPopupH = std::min(260.0f, std::max(80.0f, viewportH - 48.0f));
    const float popH = std::min(maxPopupH, static_cast<float>(count) * pl.itemH + 8.0f);
    const float popW = std::max(180.0f, st.anchorRect.right - st.anchorRect.left);

    float top = st.anchorRect.bottom + 4.0f;
    if (top + popH > viewportH - 12.0f) {
        top = std::max(12.0f, st.anchorRect.top - popH - 4.0f);
    }
    float left = std::clamp(st.anchorRect.left, 8.0f, std::max(8.0f, viewportW - popW - 8.0f));
    pl.popRect = D2D1::RectF(left, top, left + popW, top + popH);
    pl.maxVisible = std::max(1, static_cast<int>((popH - 8.0f) / pl.itemH));
    if (count > pl.maxVisible) {
        if (st.scrollOffset < 0) {
            pl.startIdx = std::clamp(st.selectedIndex - pl.maxVisible / 2, 0, count - pl.maxVisible);
        } else {
            pl.startIdx = std::clamp(st.scrollOffset, 0, count - pl.maxVisible);
        }
    }
    return pl;
}
} // namespace

void UiToolkit::ClearActiveDropdown() {
    g_activeDropdown = DropdownPopupState{};
}

bool UiToolkit::HandleActiveDropdownInput(
    float viewportW,
    float viewportH,
    UiInputState& input,
    int wheelDelta) {
    if (input.openDropdownId == 0 || g_activeDropdown.id != input.openDropdownId || g_activeDropdown.options.empty()) {
        return false;
    }

    PopupLayout pl = ComputeDropdownLayout(viewportW, viewportH, g_activeDropdown);
    g_activeDropdown.popupRect = pl.popRect;
    const int count = static_cast<int>(g_activeDropdown.options.size());

    if (wheelDelta != 0 && PointInRect(input.mouseX, input.mouseY, pl.popRect)) {
        if (count > pl.maxVisible) {
            int cur = (g_activeDropdown.scrollOffset < 0) ? pl.startIdx : g_activeDropdown.scrollOffset;
            int step = (wheelDelta > 0) ? -2 : 2;
            g_activeDropdown.scrollOffset = std::clamp(cur + step, 0, count - pl.maxVisible);
        }
        return true;
    }

    const bool insidePop = PointInRect(input.mouseX, input.mouseY, pl.popRect);
    const bool insideAnchor = PointInRect(input.mouseX, input.mouseY, g_activeDropdown.anchorRect);

    if (insidePop) {
        if (input.mouseJustReleased) {
            int relIdx = static_cast<int>((input.mouseY - (pl.popRect.top + 4.0f)) / pl.itemH);
            int idx = pl.startIdx + relIdx;
            if (idx >= 0 && idx < count && idx < pl.startIdx + pl.maxVisible) {
                auto cb = g_activeDropdown.onSelect;
                g_activeDropdown.id = 0;
                input.openDropdownId = 0;
                input.consumed = true;
                if (cb) cb(idx);
                return true;
            }
            input.openDropdownId = 0;
            g_activeDropdown.id = 0;
            input.consumed = true;
            return true;
        }
        if (input.mouseJustPressed || input.mouseDown) {
            input.consumed = true;
        }
        return true;
    }

    if (input.mouseJustReleased && !insideAnchor) {
        input.openDropdownId = 0;
        g_activeDropdown.id = 0;
    }
    return false;
}

void UiToolkit::DrawDropdown(
    ID2D1RenderTarget* rt,
    int id,
    const D2D1_RECT_F& rect,
    const std::vector<std::wstring>& options,
    int selectedIndex,
    const ThemeDefinition& theme,
    const TypographyConfig& typo,
    UiInputState& input,
    std::function<void(int)> onSelect) {
    const bool hovered = !input.consumed && PointInRect(input.mouseX, input.mouseY, rect);
    const bool wasOpen = (input.openDropdownId == id);
    if (hovered && input.mouseJustReleased) {
        if (wasOpen) {
            input.openDropdownId = 0;
            g_activeDropdown.id = 0;
        } else {
            input.openDropdownId = id;
            g_activeDropdown.scrollOffset = -1;
        }
        input.consumed = true;
    }

    const bool isOpen = (input.openDropdownId == id);
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt->CreateSolidColorBrush(ToD2D(hovered ? theme.palette.hover : theme.palette.surfaceAlt), &br);
    rt->FillRoundedRectangle(D2D1::RoundedRect(rect, 6.0f, 6.0f), br.Get());
    rt->CreateSolidColorBrush(ToD2D(isOpen ? theme.palette.accent : theme.palette.border), &br);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(rect, 6.0f, 6.0f), br.Get(), isOpen ? 1.5f : 1.0f);

    std::wstring curText = (selectedIndex >= 0 && selectedIndex < static_cast<int>(options.size()))
        ? options[static_cast<size_t>(selectedIndex)] : L"Select...";
    DrawLabel(rt, curText, D2D1::RectF(rect.left + 10, rect.top, rect.right - 24, rect.bottom),
        theme.palette.foreground, typo.ResolveFor(FontTarget::Dashboard), 9.5f, 500);

    // Chevron
    const float cx = rect.right - 14.0f;
    const float cy = (rect.top + rect.bottom) * 0.5f;
    rt->CreateSolidColorBrush(ToD2D(theme.palette.secondaryText), &br);
    rt->DrawLine(D2D1::Point2F(cx - 4, cy - 2), D2D1::Point2F(cx, cy + 2), br.Get(), 1.5f);
    rt->DrawLine(D2D1::Point2F(cx, cy + 2), D2D1::Point2F(cx + 4, cy - 2), br.Get(), 1.5f);

    if (isOpen) {
        if (g_activeDropdown.id != id) {
            g_activeDropdown.scrollOffset = -1;
        }
        g_activeDropdown.id = id;
        g_activeDropdown.anchorRect = rect;
        g_activeDropdown.options = options;
        g_activeDropdown.selectedIndex = selectedIndex;
        g_activeDropdown.onSelect = std::move(onSelect);
    }
}

void UiToolkit::DrawOpenDropdownPopup(
    ID2D1RenderTarget* rt,
    float viewportW,
    float viewportH,
    DropdownPopupState& /*popup*/,
    const ThemeDefinition& theme,
    const TypographyConfig& typo,
    UiInputState& input) {
    if (input.openDropdownId == 0 || g_activeDropdown.id != input.openDropdownId) return;

    const auto& opts = g_activeDropdown.options;
    if (opts.empty()) {
        input.openDropdownId = 0;
        g_activeDropdown.id = 0;
        return;
    }

    PopupLayout pl = ComputeDropdownLayout(viewportW, viewportH, g_activeDropdown);
    g_activeDropdown.popupRect = pl.popRect;
    if (g_activeDropdown.scrollOffset < 0) {
        g_activeDropdown.scrollOffset = pl.startIdx;
    }

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt->CreateSolidColorBrush(ToD2D(theme.palette.surface), &br);
    rt->FillRoundedRectangle(D2D1::RoundedRect(pl.popRect, 8.0f, 8.0f), br.Get());
    rt->CreateSolidColorBrush(ToD2D(theme.palette.accent.WithOpacity(0.85f)), &br);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(pl.popRect, 8.0f, 8.0f), br.Get(), 1.25f);

    rt->PushAxisAlignedClip(pl.popRect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    float y = pl.popRect.top + 4.0f;
    for (int i = pl.startIdx; i < static_cast<int>(opts.size()) && i < pl.startIdx + pl.maxVisible; ++i) {
        D2D1_RECT_F ir = D2D1::RectF(pl.popRect.left + 4.0f, y, pl.popRect.right - 4.0f, y + pl.itemH);
        const bool hov = PointInRect(input.mouseX, input.mouseY, ir);
        const bool sel = (i == g_activeDropdown.selectedIndex);
        if (hov || sel) {
            br->SetColor(ToD2D(hov ? theme.palette.hover : theme.palette.selection));
            rt->FillRoundedRectangle(D2D1::RoundedRect(ir, 5.0f, 5.0f), br.Get());
        }
        DrawLabel(rt, opts[static_cast<size_t>(i)], D2D1::RectF(ir.left + 8, ir.top, ir.right - 8, ir.bottom),
            sel ? theme.palette.accent : theme.palette.foreground,
            typo.ResolveFor(FontTarget::Dashboard), 9.5f, sel ? 600 : 400);

        if (hov && input.mouseJustReleased) {
            auto cb = g_activeDropdown.onSelect;
            input.openDropdownId = 0;
            g_activeDropdown.id = 0;
            input.consumed = true;
            if (cb) cb(i);
            break;
        }
        y += pl.itemH;
    }
    rt->PopAxisAlignedClip();

    if (static_cast<int>(opts.size()) > pl.maxVisible) {
        // Subtle scroll indicator bar on right edge of popup
        const float trackH = (pl.popRect.bottom - pl.popRect.top) - 12.0f;
        const float thumbH = std::max(18.0f, trackH * (static_cast<float>(pl.maxVisible) / static_cast<float>(opts.size())));
        const float maxOff = static_cast<float>(opts.size() - pl.maxVisible);
        const float frac = (maxOff > 0.0f) ? (static_cast<float>(pl.startIdx) / maxOff) : 0.0f;
        const float ty = pl.popRect.top + 6.0f + (trackH - thumbH) * frac;
        br->SetColor(ToD2D(theme.palette.border.WithOpacity(0.85f)));
        rt->FillRoundedRectangle(D2D1::RoundedRect(
            D2D1::RectF(pl.popRect.right - 5.0f, ty, pl.popRect.right - 2.0f, ty + thumbH), 1.5f, 1.5f), br.Get());
    }
}

bool UiToolkit::DrawColorRow(
    ID2D1RenderTarget* rt,
    HWND parentHwnd,
    const D2D1_RECT_F& rect,
    const std::wstring& label,
    ColorRGBA& color,
    const ThemeDefinition& theme,
    const TypographyConfig& typo,
    UiInputState& input) {
    DrawLabel(rt, label, D2D1::RectF(rect.left, rect.top, rect.right - 130, rect.bottom),
        theme.palette.foreground, typo.ResolveFor(FontTarget::Dashboard), 9.5f, 500);

    D2D1_RECT_F swatch = D2D1::RectF(rect.right - 120, rect.top + 4, rect.right - 88, rect.bottom - 4);
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt->CreateSolidColorBrush(ToD2D(color), &br);
    rt->FillRoundedRectangle(D2D1::RoundedRect(swatch, 4.0f, 4.0f), br.Get());
    rt->CreateSolidColorBrush(ToD2D(theme.palette.border), &br);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(swatch, 4.0f, 4.0f), br.Get(), 1.0f);

    std::wstring hexW = Utf8ToWide(color.ToHex(false));
    D2D1_RECT_F btnRect = D2D1::RectF(rect.right - 82, rect.top + 2, rect.right, rect.bottom - 2);
    if (DrawButton(rt, btnRect, hexW, theme, typo, input, false, false, false, 8.5f)) {
        static COLORREF customCols[16]{
            RGB(37, 99, 235), RGB(6, 182, 212), RGB(34, 211, 238), RGB(16, 185, 129),
            RGB(168, 85, 247), RGB(249, 115, 22), RGB(239, 68, 68), RGB(15, 23, 42),
            RGB(255, 255, 255), RGB(0, 0, 0), RGB(34, 197, 94), RGB(236, 72, 153),
            RGB(250, 204, 21), RGB(56, 189, 248), RGB(148, 163, 184), RGB(51, 65, 85)
        };
        CHOOSECOLORW cc{};
        cc.lStructSize = sizeof(cc);
        cc.hwndOwner = parentHwnd;
        cc.rgbResult = RGB(color.r, color.g, color.b);
        cc.lpCustColors = customCols;
        cc.Flags = CC_FULLOPEN | CC_RGBINIT;
        if (ChooseColorW(&cc)) {
            color.r = GetRValue(cc.rgbResult);
            color.g = GetGValue(cc.rgbResult);
            color.b = GetBValue(cc.rgbResult);
            return true;
        }
    }
    return false;
}

bool UiToolkit::DrawSearchBox(
    ID2D1RenderTarget* rt,
    int id,
    const D2D1_RECT_F& rect,
    std::wstring& text,
    const std::wstring& placeholder,
    const ThemeDefinition& theme,
    const TypographyConfig& typo,
    UiInputState& input) {
    bool textChanged = false;
    const bool hovered = !input.consumed && PointInRect(input.mouseX, input.mouseY, rect);
    const D2D1_RECT_F clearRc = D2D1::RectF(rect.right - 28.0f, rect.top + 3.0f, rect.right - 4.0f, rect.bottom - 3.0f);
    const bool overClear = !text.empty() && !input.consumed && PointInRect(input.mouseX, input.mouseY, clearRc);

    if (input.mouseJustReleased) {
        if (overClear) {
            text.clear();
            textChanged = true;
            input.focusedTextId = id;
            input.consumed = true;
        } else if (hovered) {
            input.focusedTextId = id;
            input.consumed = true;
        } else if (input.focusedTextId == id) {
            input.focusedTextId = 0;
        }
    }

    const bool focused = (input.focusedTextId == id);
    if (focused) {
        if (input.keyEscape) {
            if (!text.empty()) {
                text.clear();
                textChanged = true;
            } else {
                input.focusedTextId = 0;
            }
            input.keyEscape = false;
        }
        if (input.keyBackspace && !text.empty()) {
            text.pop_back();
            textChanged = true;
            input.keyBackspace = false;
        }
        if (!input.typedChars.empty()) {
            for (wchar_t ch : input.typedChars) {
                if (ch >= 0x20 && text.size() < 64) {
                    text.push_back(ch);
                    textChanged = true;
                }
            }
            input.typedChars.clear();
        }
    }

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    const float rad = std::clamp(theme.style.cornerRadius * 0.7f, 4.0f, 8.0f);
    rt->CreateSolidColorBrush(ToD2D(theme.palette.surfaceAlt), &br);
    rt->FillRoundedRectangle(D2D1::RoundedRect(rect, rad, rad), br.Get());

    ColorRGBA brdCol = focused ? theme.palette.accent : (hovered ? theme.palette.border.WithOpacity(0.95f) : theme.palette.border);
    rt->CreateSolidColorBrush(ToD2D(brdCol), &br);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(rect, rad, rad), br.Get(), focused ? 1.5f : 1.0f);

    // Search magnifying glass glyph on left
    const float cy = (rect.top + rect.bottom) * 0.5f;
    const float gx = rect.left + 14.0f;
    rt->CreateSolidColorBrush(ToD2D(focused ? theme.palette.accent : theme.palette.secondaryText), &br);
    rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(gx, cy - 1.0f), 4.5f, 4.5f), br.Get(), 1.35f);
    rt->DrawLine(D2D1::Point2F(gx + 3.2f, cy + 2.2f), D2D1::Point2F(gx + 6.4f, cy + 5.4f), br.Get(), 1.45f);

    const float textLeft = rect.left + 28.0f;
    const float textRight = text.empty() ? (rect.right - 10.0f) : (clearRc.left - 4.0f);
    const FontSpec& ds = typo.ResolveFor(FontTarget::Dashboard);

    if (text.empty()) {
        DrawLabel(rt, placeholder, D2D1::RectF(textLeft, rect.top, textRight, rect.bottom),
            theme.palette.secondaryText.WithOpacity(0.8f), ds, 9.0f, 400);
        if (focused) {
            rt->CreateSolidColorBrush(ToD2D(theme.palette.accent), &br);
            rt->FillRectangle(D2D1::RectF(textLeft, rect.top + 6.0f, textLeft + 1.5f, rect.bottom - 6.0f), br.Get());
        }
    } else {
        std::wstring display = text;
        if (focused) display += L"|";
        DrawLabel(rt, display, D2D1::RectF(textLeft, rect.top, textRight, rect.bottom),
            theme.palette.foreground, ds, 9.2f, 500);

        if (overClear) {
            rt->CreateSolidColorBrush(ToD2D(theme.palette.hover), &br);
            rt->FillRoundedRectangle(D2D1::RoundedRect(clearRc, 4.0f, 4.0f), br.Get());
        }
        DrawLabel(rt, L"×", clearRc,
            overClear ? theme.palette.foreground : theme.palette.secondaryText,
            ds, 10.5f, 600, DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    return textChanged;
}

} // namespace byteon
