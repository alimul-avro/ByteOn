#include "ProcessIconCache.h"
#include "D2DContext.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <wincodec.h>
#include <cwchar>

namespace byteon {

namespace {
std::wstring NormalizeKey(const std::wstring& s) {
    std::wstring out = s;
    for (auto& c : out) c = static_cast<wchar_t>(towlower(c));
    return out;
}
} // namespace

ProcessIconCache& ProcessIconCache::Instance() {
    static ProcessIconCache inst;
    return inst;
}

void ProcessIconCache::BeginFrame(ID2D1RenderTarget* rt, int maxNewExtractions, size_t maxEntries) {
    if (ownerRt_ != rt) {
        Clear();
        ownerRt_ = rt;
    }
    extractionsThisFrame_ = 0;
    maxNewExtractions_ = maxNewExtractions > 0 ? maxNewExtractions : 1;
    maxEntries_ = maxEntries >= 16 ? maxEntries : 16;
}

void ProcessIconCache::Clear() {
    cache_.clear();
    fifoOrder_.clear();
    ownerRt_ = nullptr;
    extractionsThisFrame_ = 0;
}

ID2D1Bitmap* ProcessIconCache::GetIcon(ID2D1RenderTarget* rt, const std::wstring& exePath) {
    if (!rt || exePath.empty()) return nullptr;
    if (ownerRt_ != rt) {
        Clear();
        ownerRt_ = rt;
    }

    const std::wstring key = NormalizeKey(exePath);
    auto it = cache_.find(key);
    if (it != cache_.end()) {
        return it->second.Get();
    }

    if (extractionsThisFrame_ >= maxNewExtractions_) {
        return nullptr;
    }
    ++extractionsThisFrame_;

    Microsoft::WRL::ComPtr<ID2D1Bitmap> bmp;
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW(exePath.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON) && sfi.hIcon) {
        IWICImagingFactory* wic = D2DContext::Instance().Wic();
        if (wic) {
            Microsoft::WRL::ComPtr<IWICBitmap> wicBmp;
            if (SUCCEEDED(wic->CreateBitmapFromHICON(sfi.hIcon, &wicBmp)) && wicBmp) {
                Microsoft::WRL::ComPtr<IWICFormatConverter> conv;
                if (SUCCEEDED(wic->CreateFormatConverter(&conv)) && conv &&
                    SUCCEEDED(conv->Initialize(
                        wicBmp.Get(),
                        GUID_WICPixelFormat32bppPBGRA,
                        WICBitmapDitherTypeNone,
                        nullptr,
                        0.0f,
                        WICBitmapPaletteTypeMedianCut))) {
                    rt->CreateBitmapFromWicBitmap(conv.Get(), nullptr, &bmp);
                }
            }
        }
        DestroyIcon(sfi.hIcon);
    }

    while (cache_.size() >= maxEntries_ && !fifoOrder_.empty()) {
        cache_.erase(fifoOrder_.front());
        fifoOrder_.pop_front();
    }

    fifoOrder_.push_back(key);
    auto [insIt, _] = cache_.emplace(key, std::move(bmp));
    return insIt->second.Get();
}

} // namespace byteon
