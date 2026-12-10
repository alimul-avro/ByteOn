#include "D2DContext.h"
#include "../core/Logger.h"

namespace byteon {

D2DContext& D2DContext::Instance() {
    static D2DContext inst;
    return inst;
}

bool D2DContext::EnsureInitialized() {
    if (initialized_) return true;

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    D2D1_FACTORY_OPTIONS opts{};
    HRESULT hr = D2D1CreateFactory(
        D2D1_FACTORY_TYPE_MULTI_THREADED,
        __uuidof(ID2D1Factory1),
        &opts,
        reinterpret_cast<void**>(d2dFactory_.GetAddressOf()));
    if (FAILED(hr)) {
        LOG_ERROR("D2DContext", "Failed to create ID2D1Factory1");
        return false;
    }

    hr = DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED,
        __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(dwriteFactory_.GetAddressOf()));
    if (FAILED(hr)) {
        LOG_ERROR("D2DContext", "Failed to create IDWriteFactory");
        return false;
    }

    dwriteFactory_.As(&dwriteFactory3_);

    CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&wicFactory_));

    initialized_ = true;
    return true;
}

Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> D2DContext::CreateDCRenderTarget(bool premultiplied) const {
    if (!d2dFactory_) return nullptr;
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
            premultiplied ? D2D1_ALPHA_MODE_PREMULTIPLIED : D2D1_ALPHA_MODE_IGNORE),
        96.0f, 96.0f,
        D2D1_RENDER_TARGET_USAGE_NONE,
        D2D1_FEATURE_LEVEL_DEFAULT);
    Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> rt;
    d2dFactory_->CreateDCRenderTarget(&props, &rt);
    return rt;
}

Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> D2DContext::CreateHwndRenderTarget(HWND hwnd, UINT width, UINT height) const {
    if (!d2dFactory_) return nullptr;
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
    D2D1_HWND_RENDER_TARGET_PROPERTIES hwndProps = D2D1::HwndRenderTargetProperties(
        hwnd,
        D2D1::SizeU(width > 0 ? width : 1, height > 0 ? height : 1),
        D2D1_PRESENT_OPTIONS_IMMEDIATELY);
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> rt;
    d2dFactory_->CreateHwndRenderTarget(props, hwndProps, &rt);
    return rt;
}

LayeredSurface::~LayeredSurface() {
    ReleaseDib();
}

void LayeredSurface::ReleaseDib() {
    if (memDc_) {
        if (oldBmp_) SelectObject(memDc_, oldBmp_);
        DeleteDC(memDc_);
        memDc_ = nullptr;
        oldBmp_ = nullptr;
    }
    if (dib_) {
        DeleteObject(dib_);
        dib_ = nullptr;
    }
    bits_ = nullptr;
}

bool LayeredSurface::Resize(int width, int height, float dpi) {
    if (width <= 0) width = 1;
    if (height <= 0) height = 1;
    if (!D2DContext::Instance().EnsureInitialized()) return false;

    if (!target_) {
        target_ = D2DContext::Instance().CreateDCRenderTarget(true);
        if (!target_) return false;
    }

    if (width == width_ && height == height_ && memDc_ && dib_) {
        if (dpi_ != dpi) {
            dpi_ = dpi;
            target_->SetDpi(dpi_, dpi_);
        }
        return true;
    }

    ReleaseDib();

    HDC screenDc = GetDC(nullptr);
    memDc_ = CreateCompatibleDC(screenDc);
    if (screenDc) ReleaseDC(nullptr, screenDc);
    if (!memDc_) return false;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height; // top-down DIB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    dib_ = CreateDIBSection(memDc_, &bmi, DIB_RGB_COLORS, &bits_, nullptr, 0);
    if (!dib_) {
        ReleaseDib();
        return false;
    }

    oldBmp_ = SelectObject(memDc_, dib_);
    width_ = width;
    height_ = height;
    dpi_ = dpi;

    RECT rc{0, 0, width_, height_};
    target_->BindDC(memDc_, &rc);
    target_->SetDpi(dpi_, dpi_);
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    return true;
}

ID2D1DCRenderTarget* LayeredSurface::BeginDraw() {
    if (!target_ || !memDc_) return nullptr;
    RECT rc{0, 0, width_, height_};
    target_->BindDC(memDc_, &rc);
    target_->BeginDraw();
    target_->Clear(D2D1::ColorF(0, 0, 0, 0));
    return target_.Get();
}

bool LayeredSurface::EndDraw() {
    if (!target_) return false;
    HRESULT hr = target_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        target_.Reset();
        return false;
    }
    return SUCCEEDED(hr);
}

bool LayeredSurface::Present(HWND hwnd, int screenX, int screenY, BYTE masterAlpha) {
    if (!hwnd || !IsWindow(hwnd) || !memDc_) return false;
    POINT ptDst{screenX, screenY};
    POINT ptSrc{0, 0};
    SIZE sz{width_, height_};
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = masterAlpha;
    bf.AlphaFormat = AC_SRC_ALPHA;
    return UpdateLayeredWindow(hwnd, nullptr, &ptDst, &sz, memDc_, &ptSrc, 0, &bf, ULW_ALPHA) != FALSE;
}

} // namespace byteon
