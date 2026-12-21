#include "render/renderer.h"
#include "core/diag.h"

#include <wincodec.h>

bool RenderContext::Init()
{
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1),
                                 reinterpret_cast<void**>(&factory1))))
    {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &factory))) return false;
    }
    else
    {
        factory = factory1;
    }
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&dw)))) return false;

    D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(
        D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND);
    factory->CreateStrokeStyle(sp, nullptr, 0, &roundCap);
    return true;
}

void RenderContext::Shutdown()
{
    ReleaseDevice();
    SafeRelease(roundCap);
    SafeRelease(dw);
    if (factory1) { SafeRelease(factory1); factory = nullptr; }
    else { SafeRelease(factory); }
}

void RenderContext::ReleaseThemeRes()
{
    SafeRelease(bg);
    SafeRelease(spec);
    SafeRelease(aur1);
    SafeRelease(aur2);
    SafeRelease(glow1);
    SafeRelease(glow2);
    SafeRelease(vign);
    SafeRelease(aur1Bmp);
    SafeRelease(aur2Bmp);
    SafeRelease(vignBmp);
    bakedW = bakedH = 0.f;
    bakedA1 = { -1, -1, -1 };
    bakedA2 = { -1, -1, -1 };
}

void RenderContext::ReleaseDevice()
{
    SafeRelease(dc1);
    ReleaseThemeRes();
    SafeRelease(solid);
    if (dc) dc->SetTarget(nullptr);
    SafeRelease(swapBmp);
    SafeRelease(swap);
    SafeRelease(dc);
    SafeRelease(d2dDev);
    SafeRelease(d3d);
    if (!usingFlip) SafeRelease(rt);
    else rt = nullptr;
    hrt = nullptr;
    usingFlip = false;
}

bool RenderContext::BindSwapBackBuffer()
{
    if (!swap || !dc) return false;
    SafeRelease(swapBmp);
    IDXGISurface* surf = nullptr;
    if (FAILED(swap->GetBuffer(0, __uuidof(IDXGISurface), reinterpret_cast<void**>(&surf))))
        return false;

    D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
        96.f * scale * renderK, 96.f * scale * renderK);
    HRESULT hr = dc->CreateBitmapFromDxgiSurface(surf, &bp, &swapBmp);
    surf->Release();
    if (FAILED(hr) || !swapBmp) return false;

    dc->SetTarget(swapBmp);
    dc->SetDpi(96.f * scale * renderK, 96.f * scale * renderK);
    return true;
}

bool RenderContext::CreateFlipTarget()
{
    if (!factory1 || !hwnd || pxW <= 0 || pxH <= 0) return false;

    static const D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
    };
    D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                   D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                   levels, 4, D3D11_SDK_VERSION, &d3d, &got, nullptr);
    if (FAILED(hr) || !d3d) return false;

    IDXGIDevice1* dxgiDev = nullptr;
    IDXGIAdapter* adapter = nullptr;
    IDXGIFactory2* dxgiFac = nullptr;
    bool ok = false;

    do
    {
        if (FAILED(d3d->QueryInterface(__uuidof(IDXGIDevice1), reinterpret_cast<void**>(&dxgiDev)))) break;
        dxgiDev->SetMaximumFrameLatency(1);

        if (FAILED(factory1->CreateDevice(dxgiDev, &d2dDev))) break;
        if (FAILED(d2dDev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc))) break;

        if (FAILED(dxgiDev->GetAdapter(&adapter))) break;
        if (FAILED(adapter->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&dxgiFac)))) break;

        DXGI_SWAP_CHAIN_DESC1 sd = {};
        sd.Width = static_cast<UINT>(fmaxf(1.f, pxW * renderK));
        sd.Height = static_cast<UINT>(fmaxf(1.f, pxH * renderK));
        sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = 2;
        sd.Scaling = DXGI_SCALING_STRETCH;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

        if (FAILED(dxgiFac->CreateSwapChainForHwnd(d3d, hwnd, &sd, nullptr, nullptr, &swap))) break;
        dxgiFac->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
        if (!BindSwapBackBuffer()) break;

        ok = true;
    } while (false);

    SafeRelease(dxgiFac);
    SafeRelease(adapter);
    SafeRelease(dxgiDev);

    if (!ok)
    {
        if (dc) dc->SetTarget(nullptr);
        SafeRelease(swapBmp);
        SafeRelease(swap);
        SafeRelease(dc);
        SafeRelease(d2dDev);
        SafeRelease(d3d);
        return false;
    }

    rt = dc;
    usingFlip = true;
    InitTargetRes();
    Diag::Log(L"DXGI Flip-Model (D3D11 + ID2D1DeviceContext) etkin");
    Diag::LogMem(L"render target sonrası");
    return true;
}

bool RenderContext::EnsureTarget()
{
    if (rt) return true;
    if (!hwnd || pxW <= 0) return false;

    if (allowFlip && CreateFlipTarget())
        return true;

    D2D1_RENDER_TARGET_PROPERTIES rp = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
        96.f * scale * renderK, 96.f * scale * renderK);
    D2D1_HWND_RENDER_TARGET_PROPERTIES hp = D2D1::HwndRenderTargetProperties(
        hwnd,
        D2D1::SizeU(static_cast<UINT32>(pxW * renderK), static_cast<UINT32>(pxH * renderK)),
        D2D1_PRESENT_OPTIONS_IMMEDIATELY);

    if (FAILED(factory->CreateHwndRenderTarget(rp, hp, &hrt)))
    {
        Diag::Log(L"render target oluşturulamadı");
        return false;
    }
    rt = hrt;
    usingFlip = false;
    InitTargetRes();
    Diag::Log(L"HwndRenderTarget (yedek yol) etkin");
    Diag::LogMem(L"render target sonrası");
    return true;
}

HRESULT RenderContext::PresentFrame()
{
    if (!usingFlip || !swap) return S_OK;
    HRESULT hr = swap->Present(0, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
        return static_cast<HRESULT>(D2DERR_RECREATE_TARGET);
    return hr;
}

void RenderContext::InitTargetRes()
{
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &solid);
    if (FAILED(rt->QueryInterface(__uuidof(ID2D1DeviceContext1), reinterpret_cast<void**>(&dc1))))
    {
        dc1 = nullptr;
        Diag::Log(L"DeviceContext1 yok, doğrudan çizim");
    }
}

void RenderContext::Resize(int w, int h, float s)
{
    pxW = w;
    pxH = h;
    scale = s;
    if (usingFlip && swap && dc)
    {
        dc->SetTarget(nullptr);
        SafeRelease(swapBmp);
        UINT32 uw = static_cast<UINT32>(fmaxf(1.f, w * renderK));
        UINT32 uh = static_cast<UINT32>(fmaxf(1.f, h * renderK));
        if (SUCCEEDED(swap->ResizeBuffers(0, uw, uh, DXGI_FORMAT_UNKNOWN, 0)))
            BindSwapBackBuffer();
        else
            ReleaseDevice();
    }
    else if (hrt)
    {
        hrt->Resize(D2D1::SizeU(static_cast<UINT32>(w * renderK), static_cast<UINT32>(h * renderK)));
        hrt->SetDpi(96.f * s * renderK, 96.f * s * renderK);
    }
}

static ID2D1Bitmap* BakeGlowBmp(ID2D1RenderTarget* rt, C3 col, float alpha, UINT32 px)
{
    if (!rt) return nullptr;
    ID2D1BitmapRenderTarget* brt = nullptr;
    if (FAILED(rt->CreateCompatibleRenderTarget(
            D2D1::SizeF(static_cast<float>(px), static_cast<float>(px)),
            D2D1::SizeU(px, px), &brt)))
        return nullptr;

    float half = px * 0.5f;
    float rad = half - 1.f;
    D2D1_GRADIENT_STOP st[2] = { { 0.f, CF(col, alpha) }, { 1.f, CF(col, 0.f) } };
    ID2D1GradientStopCollection* sc = nullptr;
    ID2D1RadialGradientBrush* rb = nullptr;
    if (SUCCEEDED(brt->CreateGradientStopCollection(st, 2, &sc)))
    {
        brt->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(Point2F(half, half), Point2F(0, 0), rad, rad), sc, &rb);
        sc->Release();
    }

    ID2D1Bitmap* out = nullptr;
    brt->BeginDraw();
    brt->Clear(D2D1::ColorF(0.f, 0.f, 0.f, 0.f));
    if (rb)
    {
        brt->FillEllipse(D2D1::Ellipse(Point2F(half, half), rad, rad), rb);
        rb->Release();
    }
    if (SUCCEEDED(brt->EndDraw())) brt->GetBitmap(&out);
    brt->Release();
    return out;
}

void RenderContext::BakeThemeBitmaps()
{
    if (!rt || W <= 0.f || H <= 0.f) return;
    bool colorChanged = fabsf(th.a1.r - bakedA1.r) + fabsf(th.a1.g - bakedA1.g) + fabsf(th.a1.b - bakedA1.b) +
                        fabsf(th.a2.r - bakedA2.r) + fabsf(th.a2.g - bakedA2.g) + fabsf(th.a2.b - bakedA2.b) > 0.004f;
    if (colorChanged || !aur1Bmp || !aur2Bmp)
    {
        SafeRelease(aur1Bmp);
        SafeRelease(aur2Bmp);
        aur1Bmp = BakeGlowBmp(rt, th.a1, 0.15f, 128);
        aur2Bmp = BakeGlowBmp(rt, th.a2, 0.10f, 128);
        bakedA1 = th.a1;
        bakedA2 = th.a2;
    }
    if (!vignBmp || fabsf(bakedW - W) > 1.f || fabsf(bakedH - H) > 1.f)
    {
        SafeRelease(vignBmp);
        bakedW = W;
        bakedH = H;
        UINT32 vw = static_cast<UINT32>(fmaxf(64.f, W * 0.5f));
        UINT32 vh = static_cast<UINT32>(fmaxf(64.f, H * 0.5f));
        ID2D1BitmapRenderTarget* vrt = nullptr;
        if (SUCCEEDED(rt->CreateCompatibleRenderTarget(D2D1::SizeF(W, H), D2D1::SizeU(vw, vh), &vrt)))
        {
            D2D1_GRADIENT_STOP st[2] = { { 0.45f, CF({ 0, 0, 0 }, 0.f) }, { 1.f, CF({ 0, 0, 0 }, 150.f / 255.f) } };
            ID2D1GradientStopCollection* sc = nullptr;
            ID2D1RadialGradientBrush* vb = nullptr;
            if (SUCCEEDED(vrt->CreateGradientStopCollection(st, 2, &sc)))
            {
                vrt->CreateRadialGradientBrush(
                    D2D1::RadialGradientBrushProperties(Point2F(W * 0.5f, H * 0.5f), Point2F(0, 0), W * 0.75f, H * 0.75f),
                    sc, &vb);
                sc->Release();
            }
            vrt->BeginDraw();
            vrt->Clear(D2D1::ColorF(0.f, 0.f, 0.f, 0.f));
            if (vb)
            {
                vrt->FillRectangle(D2D1::RectF(0, 0, W, H), vb);
                vb->Release();
            }
            if (SUCCEEDED(vrt->EndDraw())) vrt->GetBitmap(&vignBmp);
            vrt->Release();
        }
    }
}

void RenderContext::UpdateTheme()
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    th = ThemeAt(st.wHour + st.wMinute / 60.0 + st.wSecond / 3600.0);
    SafeRelease(bg);
    SafeRelease(spec);
    SafeRelease(aur1);
    SafeRelease(aur2);
    SafeRelease(glow1);
    SafeRelease(glow2);
    SafeRelease(vign);

    ID2D1GradientStopCollection* s = nullptr;
    if ((s = Stops(th.top, 1.f, th.bottom, 1.f)))
    {
        rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(Point2F(0, 0), Point2F(0, H)), s, &bg);
        s->Release();
    }
    if ((s = Stops(Lighten(th.a1, 0.1f), 1.f, Lighten(th.a2, 0.25f), 1.f)))
    {
        rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(Point2F(0, 1), Point2F(0, 0)), s, &spec);
        s->Release();
    }
    aur1 = Radial(th.a1, 0.15f);
    aur2 = Radial(th.a2, 0.10f);
    glow1 = Radial(th.a1, 0.45f);
    glow2 = Radial(th.a2, 0.45f);

    if ((s = Stops({ 0, 0, 0 }, 0.f, { 0, 0, 0 }, 150.f / 255.f, 0.45f, 1.f)))
    {
        rt->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(Point2F(W / 2, H / 2), Point2F(0, 0), W * 0.75f, H * 0.75f),
            s, &vign);
        s->Release();
    }
    BakeThemeBitmaps();
}

// Tanı: bir kareyi ekran dışı WIC yüzeyine çizip PNG kaydeder (pencere hedefi PrintWindow ile okunamıyor)
bool RenderContext::SnapshotPng(const wchar_t* path,
                                const std::function<void()>& onDeviceLost,
                                const std::function<void()>& renderFrame)
{
    static constexpr CLSID kWicFactory = { 0xcacaf262, 0x9370, 0x4615, { 0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a } };
    static constexpr GUID kPBGRA       = { 0x6fddc324, 0x4e03, 0x4bfe, { 0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x10 } };
    static constexpr GUID kPng         = { 0x1b7cfaf4, 0x713f, 0x473c, { 0xbb, 0xcd, 0x61, 0x37, 0x42, 0x5f, 0xae, 0xaf } };

    IWICImagingFactory* wic = nullptr;
    IWICBitmap* bmp = nullptr;
    IWICStream* st = nullptr;
    IWICBitmapEncoder* enc = nullptr;
    IWICBitmapFrameEncode* fr = nullptr;

    UINT w = static_cast<UINT>(pxW / scale);
    UINT h = static_cast<UINT>(pxH / scale);
    if (onDeviceLost) onDeviceLost();
    ReleaseDevice();

    bool ok = false;
    if (SUCCEEDED(CoCreateInstance(kWicFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), reinterpret_cast<void**>(&wic))) &&
        SUCCEEDED(wic->CreateBitmap(w, h, kPBGRA, WICBitmapCacheOnLoad, &bmp)) &&
        SUCCEEDED(factory->CreateWicBitmapRenderTarget(
            bmp,
            D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                         D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                                         96.f, 96.f),
            &rt)))
    {
        InitTargetRes();
        if (renderFrame) renderFrame(); // 96 DPI'lık yüzeyde 1 DIP = 1 piksel; sahne koordinatları aynen geçerli

        if (SUCCEEDED(wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(path, GENERIC_WRITE)) &&
            SUCCEEDED(wic->CreateEncoder(kPng, nullptr, &enc)) && SUCCEEDED(enc->Initialize(st, WICBitmapEncoderNoCache)) &&
            SUCCEEDED(enc->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) && SUCCEEDED(fr->SetSize(w, h)))
        {
            WICPixelFormatGUID pf = kPBGRA;
            fr->SetPixelFormat(&pf);
            ok = SUCCEEDED(fr->WriteSource(bmp, nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(enc->Commit());
        }
    }

    Diag::Log(L"kare PNG: %ls", ok ? L"kaydedildi" : L"başarısız");
    SafeRelease(fr);
    SafeRelease(enc);
    SafeRelease(st);
    SafeRelease(bmp);
    SafeRelease(wic);

    if (onDeviceLost) onDeviceLost();
    ReleaseDevice(); // sonraki karede pencere hedefi yeniden kurulur
    return ok;
}

ID2D1GradientStopCollection* RenderContext::Stops(C3 a, float aa, C3 b, float ba, float p0, float p1)
{
    D2D1_GRADIENT_STOP st[2] = { { p0, CF(a, aa) }, { p1, CF(b, ba) } };
    ID2D1GradientStopCollection* c = nullptr;
    rt->CreateGradientStopCollection(st, 2, &c);
    return c;
}

ID2D1RadialGradientBrush* RenderContext::Radial(C3 c, float a)
{
    ID2D1GradientStopCollection* s = Stops(c, a, c, 0.f);
    ID2D1RadialGradientBrush* b = nullptr;
    if (s)
    {
        rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(Point2F(0, 0), Point2F(0, 0), 1, 1), s, &b);
        s->Release();
    }
    return b;
}

ID2D1LinearGradientBrush* RenderContext::LinBrush(float x0, float y0, float x1, float y1,
                                                  std::initializer_list<D2D1_GRADIENT_STOP> stops)
{
    ID2D1GradientStopCollection* c = nullptr;
    ID2D1LinearGradientBrush* b = nullptr;
    if (SUCCEEDED(rt->CreateGradientStopCollection(stops.begin(), static_cast<UINT32>(stops.size()), &c)))
    {
        rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(Point2F(x0, y0), Point2F(x1, y1)), c, &b);
        c->Release();
    }
    return b;
}

void RenderContext::FillGlow(ID2D1RadialGradientBrush* b, float x, float y, float rx, float ry)
{
    if (!b) return;
    b->SetCenter(Point2F(x, y));
    b->SetRadiusX(rx);
    b->SetRadiusY(ry);
    rt->FillEllipse(D2D1::Ellipse(Point2F(x, y), rx, ry), b);
}

ID2D1PathGeometry* RenderContext::NewPath(ID2D1GeometrySink** sink)
{
    ID2D1PathGeometry* g = nullptr;
    if (FAILED(factory->CreatePathGeometry(&g))) return nullptr;
    if (FAILED(g->Open(sink))) { g->Release(); return nullptr; }
    return g;
}

void RenderContext::AddRect(std::vector<ID2D1Geometry*>& v, float x0, float y0, float x1, float y1)
{
    ID2D1RectangleGeometry* r = nullptr;
    if (SUCCEEDED(factory->CreateRectangleGeometry(D2D1::RectF(x0, y0, x1, y1), &r)))
        v.push_back(r);
}

void RenderContext::Group(std::vector<ID2D1Geometry*>& v, Shape& dst)
{
    ID2D1GeometryGroup* g = nullptr;
    if (!v.empty())
        factory->CreateGeometryGroup(D2D1_FILL_MODE_WINDING, v.data(), static_cast<UINT32>(v.size()), &g);
    for (auto* p : v) p->Release();
    v.clear();
    dst.ReleaseAll();
    dst.geo = g;
    dst.filled = true;
}

void RenderContext::DrawShape(Shape& s, ID2D1Brush* b, const D2D1::Matrix3x2F& m)
{
    if (!s.geo || !b) return;
    rt->SetTransform(m);
    bool done = false;
    if (dc1)
    {
        if (!s.real)
        {
            float tol = 0.25f / (scale * renderK * 1.25f); // DPI ve hafif ölçek değişimi için yeterince ince
            double c0 = Diag::Now();
            HRESULT hr = s.filled
                ? dc1->CreateFilledGeometryRealization(s.geo, tol, &s.real)
                : dc1->CreateStrokedGeometryRealization(s.geo, tol, s.stroke, nullptr, &s.real);
            Diag::Log(L"realization %ls: hr=%08lx, %.1f ms",
                      s.filled ? L"dolu" : L"çizgi",
                      static_cast<unsigned long>(hr),
                      (Diag::Now() - c0) * 1000.0);
        }
        if (s.real)
        {
            dc1->DrawGeometryRealization(s.real, b);
            done = true;
        }
    }
    if (!done)
    {
        if (s.filled) rt->FillGeometry(s.geo, b);
        else rt->DrawGeometry(s.geo, b, s.stroke);
    }
    rt->SetTransform(D2D1::Matrix3x2F::Identity());
}
