#pragma once

#include <d2d1_1.h>
#include <cstddef>
#include <deque>
#include <string>
#include <unordered_map>
#include <wrl/client.h>

namespace byteon {

class ProcessIconCache {
public:
    static ProcessIconCache& Instance();

    void BeginFrame(ID2D1RenderTarget* rt, int maxNewExtractions = 6, size_t maxEntries = 192);
    ID2D1Bitmap* GetIcon(ID2D1RenderTarget* rt, const std::wstring& exePath);
    void Clear();

    size_t CachedCount() const { return cache_.size(); }

private:
    ProcessIconCache() = default;

    ID2D1RenderTarget* ownerRt_ = nullptr;
    int extractionsThisFrame_ = 0;
    int maxNewExtractions_ = 6;
    size_t maxEntries_ = 192;
    std::unordered_map<std::wstring, Microsoft::WRL::ComPtr<ID2D1Bitmap>> cache_;
    std::deque<std::wstring> fifoOrder_;
};

} // namespace byteon
