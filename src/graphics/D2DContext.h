#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1_1.h>
#include <dwrite_3.h>
#include <wincodec.h>
#include <wrl/client.h>

#include "../theme/ThemeTypes.h"

namespace byteon {

inline D2D1_COLOR_F ToD2D(ColorRGBA c, float extraAlpha = 1.0f) {
    return D2D1::ColorF(
        static_cast<float>(c.r) / 255.0f,
        static_cast<float>(c.g) / 255.0f,
        static_cast<float>(c.b) / 255.0f,
        (static_cast<float>(c.a) / 255.0f) * extraAlpha);
}

class D2DContext {
public:
    static D2DContext& Instance();

    bool EnsureInitialized();
    ID2D1Factory1* Factory() const { return d2dFactory_.Get(); }
    IDWriteFactory* DWrite() const { return dwriteFactory_.Get(); }
    IDWriteFactory3* DWrite3() const { return dwriteFactory3_.Get(); }
    IWICImagingFactory* Wic() const { return wicFactory_.Get(); }

    Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> CreateDCRenderTarget(bool premultiplied = true) const;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> CreateHwndRenderTarget(HWND hwnd, UINT width, UINT height) const;

private:
    D2DContext() = default;
    Microsoft::WRL::ComPtr<ID2D1Factory1> d2dFactory_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwriteFactory_;
    Microsoft::WRL::ComPtr<IDWriteFactory3> dwriteFactory3_;
    Microsoft::WRL::ComPtr<IWICImagingFactory> wicFactory_;
    bool initialized_ = false;
};

// Per-pixel alpha DIB + ID2D1DCRenderTarget wrapper for crisp layered windows (Taskbar, Floating, Tooltip).
class LayeredSurface {
public:
    LayeredSurface() = default;
    ~LayeredSurface();

    LayeredSurface(const LayeredSurface&) = delete;
    LayeredSurface& operator=(const LayeredSurface&) = delete;

    bool Resize(int width, int height, float dpi = 96.0f);
    ID2D1DCRenderTarget* BeginDraw();
    bool EndDraw();
    bool Present(HWND hwnd, int screenX, int screenY, BYTE masterAlpha = 255);

    int Width() const { return width_; }
    int Height() const { return height_; }
    HDC MemDC() const { return memDc_; }

private:
    void ReleaseDib();

    int width_ = 0;
    int height_ = 0;
    float dpi_ = 96.0f;
    HDC memDc_ = nullptr;
    HBITMAP dib_ = nullptr;
    HGDIOBJ oldBmp_ = nullptr;
    void* bits_ = nullptr;
    Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> target_;
};

} // namespace byteon
