#pragma once

#include "TypographyTypes.h"

#include <d2d1.h>
#include <dwrite_3.h>
#include <wrl/client.h>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace byteon {

class TypographyEngine {
public:
    static TypographyEngine& Instance();

    const std::vector<std::wstring>& GetInstalledFonts();
    bool IsFontInstalled(const std::wstring& family);
    std::wstring ResolveAvailableFamily(const std::wstring& preferred);

    Microsoft::WRL::ComPtr<IDWriteTextFormat> GetTextFormat(
        const FontSpec& spec,
        DWRITE_TEXT_ALIGNMENT hAlign = DWRITE_TEXT_ALIGNMENT_LEADING,
        DWRITE_PARAGRAPH_ALIGNMENT vAlign = DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        float overridePt = -1.0f,
        int overrideWeight = -1);

    Microsoft::WRL::ComPtr<IDWriteTextLayout> CreateLayout(
        const std::wstring& text,
        const FontSpec& spec,
        float maxWidth,
        float maxHeight,
        DWRITE_TEXT_ALIGNMENT hAlign = DWRITE_TEXT_ALIGNMENT_LEADING,
        DWRITE_PARAGRAPH_ALIGNMENT vAlign = DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        float overridePt = -1.0f,
        int overrideWeight = -1,
        bool allowWrap = false);

    D2D1_SIZE_F MeasureText(
        const std::wstring& text,
        const FontSpec& spec,
        float overridePt = -1.0f,
        int overrideWeight = -1);

    size_t LayoutCacheSize() const;
    size_t MeasureCacheSize() const;
    void ClearCaches();

private:
    TypographyEngine() = default;
    void EnsureFontListLoaded();
    void EnsureTabularTypography();

    mutable std::mutex mutex_;
    std::vector<std::wstring> fonts_;
    bool fontsLoaded_ = false;
    Microsoft::WRL::ComPtr<IDWriteTypography> tabularTypography_;
    std::unordered_map<std::wstring, Microsoft::WRL::ComPtr<IDWriteTextFormat>> cache_;
    std::unordered_map<std::wstring, Microsoft::WRL::ComPtr<IDWriteTextLayout>> layoutCache_;
    std::unordered_map<std::wstring, D2D1_SIZE_F> measureCache_;
};

} // namespace byteon
