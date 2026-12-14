#pragma once

#include "../theme/ThemeTypes.h"
#include "../typography/TypographyTypes.h"
#include <d2d1_1.h>
#include <dwrite.h>
#include <functional>
#include <string>
#include <vector>

namespace byteon {

struct UiInputState {
    float mouseX = -1.0f;
    float mouseY = -1.0f;
    bool mouseDown = false;
    bool mouseJustPressed = false;
    bool mouseJustReleased = false;
    int activeSliderId = 0;
    int openDropdownId = 0;
    int focusedTextId = 0;
    std::wstring typedChars;
    bool keyBackspace = false;
    bool keyEscape = false;
    bool consumed = false;
};

class UiToolkit {
public:
    static bool DrawButton(
        ID2D1RenderTarget* rt,
        const D2D1_RECT_F& rect,
        const std::wstring& label,
        const ThemeDefinition& theme,
        const TypographyConfig& typo,
        UiInputState& input,
        bool primary = false,
        bool active = false,
        bool danger = false,
        float fontPt = 9.5f);

    static bool DrawToggle(
        ID2D1RenderTarget* rt,
        const D2D1_RECT_F& rowRect,
        const std::wstring& label,
        const std::wstring& desc,
        bool& value,
        const ThemeDefinition& theme,
        const TypographyConfig& typo,
        UiInputState& input);

    static bool DrawSlider(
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
        UiInputState& input);

    // Draws the dropdown button; if open, registers popup items to render in DrawOpenDropdownPopup().
    static void DrawDropdown(
        ID2D1RenderTarget* rt,
        int id,
        const D2D1_RECT_F& rect,
        const std::vector<std::wstring>& options,
        int selectedIndex,
        const ThemeDefinition& theme,
        const TypographyConfig& typo,
        UiInputState& input,
        std::function<void(int)> onSelect);

    struct DropdownPopupState {
        int id = 0;
        D2D1_RECT_F anchorRect{};
        D2D1_RECT_F popupRect{};
        std::vector<std::wstring> options;
        int selectedIndex = 0;
        std::function<void(int)> onSelect;
        int scrollOffset = -1;
    };

    // Call before rendering page controls so open popups capture clicks/wheel cleanly
    static bool HandleActiveDropdownInput(
        float viewportW,
        float viewportH,
        UiInputState& input,
        int wheelDelta = 0);

    static void ClearActiveDropdown();

    static void DrawOpenDropdownPopup(
        ID2D1RenderTarget* rt,
        float viewportW,
        float viewportH,
        DropdownPopupState& popup,
        const ThemeDefinition& theme,
        const TypographyConfig& typo,
        UiInputState& input);

    static void DrawCard(
        ID2D1RenderTarget* rt,
        const D2D1_RECT_F& rect,
        const ThemeDefinition& theme,
        bool altSurface = false,
        bool highlighted = false);

    static void DrawProgressBar(
        ID2D1RenderTarget* rt,
        const D2D1_RECT_F& rect,
        float progress01,
        ColorRGBA fillColor,
        const ThemeDefinition& theme);

    static void DrawLabel(
        ID2D1RenderTarget* rt,
        const std::wstring& text,
        const D2D1_RECT_F& rect,
        ColorRGBA color,
        const FontSpec& spec,
        float overridePt = -1.0f,
        int overrideWeight = -1,
        DWRITE_TEXT_ALIGNMENT hAlign = DWRITE_TEXT_ALIGNMENT_LEADING,
        DWRITE_PARAGRAPH_ALIGNMENT vAlign = DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        bool wrap = false);

    static bool DrawColorRow(
        ID2D1RenderTarget* rt,
        HWND parentHwnd,
        const D2D1_RECT_F& rect,
        const std::wstring& label,
        ColorRGBA& color,
        const ThemeDefinition& theme,
        const TypographyConfig& typo,
        UiInputState& input);

    static bool DrawSearchBox(
        ID2D1RenderTarget* rt,
        int id,
        const D2D1_RECT_F& rect,
        std::wstring& text,
        const std::wstring& placeholder,
        const ThemeDefinition& theme,
        const TypographyConfig& typo,
        UiInputState& input);
};

} // namespace byteon
