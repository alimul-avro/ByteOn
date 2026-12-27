#include "TypographyEngine.h"
#include "../graphics/D2DContext.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace byteon {

namespace {
constexpr const wchar_t* kPopularFonts[] = {
    L"Segoe UI Variable Text",
    L"Segoe UI Variable Display",
    L"Segoe UI",
    L"Aptos",
    L"Inter",
    L"Roboto",
    L"Cascadia Code",
    L"Cascadia Mono",
    L"Consolas",
    L"Bahnschrift",
    L"Arial"
};
} // namespace

TypographyEngine& TypographyEngine::Instance() {
    static TypographyEngine inst;
    return inst;
}

void TypographyEngine::EnsureFontListLoaded() {
    if (fontsLoaded_) return;
    fontsLoaded_ = true;

    D2DContext::Instance().EnsureInitialized();
    IDWriteFactory* dw = D2DContext::Instance().DWrite();
    if (!dw) return;

    Microsoft::WRL::ComPtr<IDWriteFontCollection> coll;
    if (FAILED(dw->GetSystemFontCollection(&coll, FALSE)) || !coll) return;

    std::vector<std::wstring> all;
    UINT32 count = coll->GetFontFamilyCount();
    all.reserve(count);
    for (UINT32 i = 0; i < count; ++i) {
        Microsoft::WRL::ComPtr<IDWriteFontFamily> fam;
        if (FAILED(coll->GetFontFamily(i, &fam)) || !fam) continue;
        Microsoft::WRL::ComPtr<IDWriteLocalizedStrings> names;
        if (FAILED(fam->GetFamilyNames(&names)) || !names) continue;

        UINT32 idx = 0;
        BOOL exists = FALSE;
        names->FindLocaleName(L"en-us", &idx, &exists);
        if (!exists) idx = 0;

        UINT32 len = 0;
        if (SUCCEEDED(names->GetStringLength(idx, &len)) && len > 0) {
            std::wstring str(len + 1, L'\0');
            if (SUCCEEDED(names->GetString(idx, str.data(), len + 1))) {
                str.resize(len);
                all.push_back(std::move(str));
            }
        }
    }

    std::sort(all.begin(), all.end());
    all.erase(std::unique(all.begin(), all.end()), all.end());

    // Place curated popular fonts (when installed) first, followed by remaining system fonts alphabetically
    std::unordered_set<std::wstring> placed;
    for (const wchar_t* pop : kPopularFonts) {
        if (std::binary_search(all.begin(), all.end(), pop)) {
            fonts_.emplace_back(pop);
            placed.insert(pop);
        }
    }
    for (auto& f : all) {
        if (placed.find(f) == placed.end()) {
            fonts_.push_back(std::move(f));
        }
    }
}

void TypographyEngine::EnsureTabularTypography() {
    if (tabularTypography_) return;
    IDWriteFactory* dw = D2DContext::Instance().DWrite();
    if (!dw) return;
    if (SUCCEEDED(dw->CreateTypography(&tabularTypography_)) && tabularTypography_) {
        DWRITE_FONT_FEATURE feat{};
        feat.nameTag = DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES;
        feat.parameter = 1;
        tabularTypography_->AddFontFeature(feat);
    }
}

const std::vector<std::wstring>& TypographyEngine::GetInstalledFonts() {
    std::lock_guard<std::mutex> lock(mutex_);
    EnsureFontListLoaded();
    return fonts_;
}

bool TypographyEngine::IsFontInstalled(const std::wstring& family) {
    const auto& list = GetInstalledFonts();
    return std::find(list.begin(), list.end(), family) != list.end();
}

std::wstring TypographyEngine::ResolveAvailableFamily(const std::wstring& preferred) {
    if (IsFontInstalled(preferred)) return preferred;
    if (IsFontInstalled(L"Segoe UI")) return L"Segoe UI";
    if (IsFontInstalled(L"Arial")) return L"Arial";
    const auto& list = GetInstalledFonts();
    return list.empty() ? L"Segoe UI" : list.front();
}

Microsoft::WRL::ComPtr<IDWriteTextFormat> TypographyEngine::GetTextFormat(
    const FontSpec& spec,
    DWRITE_TEXT_ALIGNMENT hAlign,
    DWRITE_PARAGRAPH_ALIGNMENT vAlign,
    float overridePt,
    int overrideWeight) {
    D2DContext::Instance().EnsureInitialized();
    IDWriteFactory* dw = D2DContext::Instance().DWrite();
    if (!dw) return nullptr;

    const float pt = (overridePt > 0.0f) ? overridePt : (spec.sizePt * spec.textScale);
    const float dipSize = pt * (96.0f / 72.0f);
    const int weight = (overrideWeight > 0) ? overrideWeight : spec.weight;
    const std::wstring family = ResolveAvailableFamily(spec.family);

    const std::wstring key = family + L"|" + std::to_wstring(static_cast<int>(dipSize * 10.0f)) +
        L"|" + std::to_wstring(weight) + L"|" + (spec.italic ? L"1" : L"0") +
        L"|" + std::to_wstring(static_cast<int>(hAlign)) +
        L"|" + std::to_wstring(static_cast<int>(vAlign));

    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = cache_.find(key);
        if (it != cache_.end()) return it->second;
    }

    Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt;
    HRESULT hr = dw->CreateTextFormat(
        family.c_str(),
        nullptr,
        static_cast<DWRITE_FONT_WEIGHT>(std::clamp(weight, 100, 950)),
        spec.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL,
        dipSize,
        L"en-us",
        &fmt);

    if (FAILED(hr) || !fmt) return nullptr;

    fmt->SetTextAlignment(hAlign);
    fmt->SetParagraphAlignment(vAlign);
    fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    Microsoft::WRL::ComPtr<IDWriteInlineObject> ellipsis;
    if (SUCCEEDED(dw->CreateEllipsisTrimmingSign(fmt.Get(), &ellipsis))) {
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        fmt->SetTrimming(&trim, ellipsis.Get());
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (cache_.size() > 256) cache_.clear();
    cache_[key] = fmt;
    return fmt;
}

size_t TypographyEngine::LayoutCacheSize() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return layoutCache_.size();
}

size_t TypographyEngine::MeasureCacheSize() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return measureCache_.size();
}

void TypographyEngine::ClearCaches() {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.clear();
    layoutCache_.clear();
    measureCache_.clear();
}

Microsoft::WRL::ComPtr<IDWriteTextLayout> TypographyEngine::CreateLayout(
    const std::wstring& text,
    const FontSpec& spec,
    float maxWidth,
    float maxHeight,
    DWRITE_TEXT_ALIGNMENT hAlign,
    DWRITE_PARAGRAPH_ALIGNMENT vAlign,
    float overridePt,
    int overrideWeight,
    bool allowWrap) {
    const float pt = (overridePt > 0.0f) ? overridePt : (spec.sizePt * spec.textScale);
    const int weight = (overrideWeight > 0) ? overrideWeight : spec.weight;
    const float qw = std::max(1.0f, std::round(maxWidth * 2.0f) * 0.5f);
    const float qh = std::max(1.0f, std::round(maxHeight * 2.0f) * 0.5f);

    std::wstring lKey;
    if (!allowWrap && text.size() <= 96) {
        lKey = text + L"#" + spec.family + L"|" + std::to_wstring(static_cast<int>(pt * 10.0f)) +
            L"|" + std::to_wstring(weight) + L"|" + (spec.italic ? L"1" : L"0") +
            (spec.tabularNumbers ? L"1" : L"0") + L"|" +
            std::to_wstring(static_cast<int>(spec.letterSpacing * 10.0f)) + L"|" +
            std::to_wstring(static_cast<int>(hAlign)) + L"|" + std::to_wstring(static_cast<int>(vAlign)) +
            L"|" + std::to_wstring(static_cast<int>(qw * 2.0f)) + L"x" + std::to_wstring(static_cast<int>(qh * 2.0f));
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = layoutCache_.find(lKey);
        if (it != layoutCache_.end()) return it->second;
    }

    IDWriteFactory* dw = D2DContext::Instance().DWrite();
    auto fmt = GetTextFormat(spec, hAlign, vAlign, overridePt, overrideWeight);
    if (!dw || !fmt) return nullptr;

    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    HRESULT hr = dw->CreateTextLayout(
        text.c_str(),
        static_cast<UINT32>(text.size()),
        fmt.Get(),
        std::max(1.0f, maxWidth),
        std::max(1.0f, maxHeight),
        &layout);
    if (FAILED(hr) || !layout) return nullptr;

    if (allowWrap) {
        layout->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    }

    DWRITE_TEXT_RANGE allRange{0, static_cast<UINT32>(text.size())};
    if (spec.tabularNumbers) {
        std::lock_guard<std::mutex> lock(mutex_);
        EnsureTabularTypography();
        if (tabularTypography_) {
            layout->SetTypography(tabularTypography_.Get(), allRange);
        }
    }

    if (spec.letterSpacing != 0.0f) {
        Microsoft::WRL::ComPtr<IDWriteTextLayout1> layout1;
        if (SUCCEEDED(layout.As(&layout1)) && layout1) {
            layout1->SetCharacterSpacing(spec.letterSpacing, spec.letterSpacing, 0.0f, allRange);
        }
    }

    if (!lKey.empty()) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (layoutCache_.size() >= 384) layoutCache_.clear();
        layoutCache_.emplace(std::move(lKey), layout);
    }
    return layout;
}

D2D1_SIZE_F TypographyEngine::MeasureText(
    const std::wstring& text,
    const FontSpec& spec,
    float overridePt,
    int overrideWeight) {
    const float pt = (overridePt > 0.0f) ? overridePt : (spec.sizePt * spec.textScale);
    const int weight = (overrideWeight > 0) ? overrideWeight : spec.weight;
    std::wstring mKey;
    if (text.size() <= 96) {
        mKey = text + L"#" + spec.family + L"|" + std::to_wstring(static_cast<int>(pt * 10.0f)) +
            L"|" + std::to_wstring(weight) + L"|" + (spec.italic ? L"1" : L"0") +
            (spec.tabularNumbers ? L"1" : L"0") + L"|" +
            std::to_wstring(static_cast<int>(spec.letterSpacing * 10.0f));
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = measureCache_.find(mKey);
        if (it != measureCache_.end()) return it->second;
    }

    auto layout = CreateLayout(text, spec, 4096.0f, 1024.0f,
        DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, overridePt, overrideWeight, false);
    if (!layout) return D2D1::SizeF(0.0f, 0.0f);
    DWRITE_TEXT_METRICS tm{};
    layout->GetMetrics(&tm);
    D2D1_SIZE_F sz = D2D1::SizeF(tm.widthIncludingTrailingWhitespace, tm.height);
    if (!mKey.empty()) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (measureCache_.size() >= 512) measureCache_.clear();
        measureCache_.emplace(std::move(mKey), sz);
    }
    return sz;
}

} // namespace byteon
