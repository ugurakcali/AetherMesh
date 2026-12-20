#pragma once

#include "core/common.h"

#include <d2d1_2.h>
#include <dwrite.h>
#include <functional>
#include <initializer_list>
#include <vector>

// Bir kez kurulan, GPU'da hazır tutulan şekil (geometry realization destekli)
struct Shape
{
    ID2D1Geometry* geo = nullptr;
    ID2D1GeometryRealization* real = nullptr;
    bool filled = false;
    float stroke = 1.f;

    void ReleaseRealization() { SafeRelease(real); }
    void ReleaseAll() { SafeRelease(real); SafeRelease(geo); }
};

struct RenderContext
{
    // cihazdan bağımsız
    ID2D1Factory* factory = nullptr;
    IDWriteFactory* dw = nullptr;
    ID2D1StrokeStyle* roundCap = nullptr;

    // cihaza bağlı
    ID2D1RenderTarget* rt = nullptr;      // etkin hedef (pencere ya da tanı için WIC)
    ID2D1HwndRenderTarget* hrt = nullptr; // pencere hedefi (rt ile aynı nesne, ayrı referans tutmaz)
    ID2D1DeviceContext1* dc1 = nullptr;   // geometry realization için (Windows 8.1+)
    ID2D1SolidColorBrush* solid = nullptr;

    // zamana bağlı ortak tema fırçaları
    ID2D1LinearGradientBrush* bg = nullptr;
    ID2D1LinearGradientBrush* spec = nullptr;
    ID2D1RadialGradientBrush* aur1 = nullptr;
    ID2D1RadialGradientBrush* aur2 = nullptr;
    ID2D1RadialGradientBrush* glow1 = nullptr;
    ID2D1RadialGradientBrush* glow2 = nullptr;
    ID2D1RadialGradientBrush* vign = nullptr;

    HWND hwnd = nullptr;
    int pxW = 0, pxH = 0, originX = 0, originY = 0;
    float scale = 1.f, W = 0.f, H = 0.f;
    float renderK = 1.f; // çizim çözünürlüğü çarpanı (1 = tam, 0.5 = yarım çözünürlükte çiz, ekranda büyüt)
    Theme th = DefaultTheme();

    bool Init();
    void Shutdown();
    bool EnsureTarget();
    void InitTargetRes();
    void Resize(int w, int h, float s);
    void ReleaseThemeRes();
    void ReleaseDevice();
    void UpdateTheme();

    bool SnapshotPng(const wchar_t* path,
                     const std::function<void()>& onDeviceLost,
                     const std::function<void()>& renderFrame);

    // Fırça ve geometri yardımcıları
    static D2D1_GRADIENT_STOP GS(float p, unsigned hex, float a) { return { p, CF(Hex(hex), a) }; }

    ID2D1GradientStopCollection* Stops(C3 a, float aa, C3 b, float ba, float p0 = 0.f, float p1 = 1.f);
    ID2D1RadialGradientBrush* Radial(C3 c, float a);
    ID2D1LinearGradientBrush* LinBrush(float x0, float y0, float x1, float y1,
                                       std::initializer_list<D2D1_GRADIENT_STOP> stops);

    void FillGlow(ID2D1RadialGradientBrush* b, float x, float y, float rx, float ry);
    ID2D1PathGeometry* NewPath(ID2D1GeometrySink** sink);
    void AddRect(std::vector<ID2D1Geometry*>& v, float x0, float y0, float x1, float y1);
    void Group(std::vector<ID2D1Geometry*>& v, Shape& dst);
    void DrawShape(Shape& s, ID2D1Brush* b, const D2D1::Matrix3x2F& m);
};

// Durağan katmanları bir kez ekran dışı bir yüzeye çizer; sonra her kare tek bir kopyayla basılır
// (binlerce pencere/ağaç/yıldız yerine tek doku: CPU ve GPU için en ucuz yol).
struct BakedLayer
{
    ID2D1BitmapRenderTarget* bakeRT = nullptr;
    ID2D1Bitmap* baked = nullptr;

    void Release()
    {
        SafeRelease(baked);
        SafeRelease(bakeRT);
    }

    template <class F>
    void Bake(RenderContext& rc, F draw)
    {
        // DIP başına en çok 1 piksel: yüksek DPI ekranda bellek 4 kat azalır (durağan arka planda fark edilmez)
        float k = fminf(1.f, rc.scale * rc.renderK);
        if (baked || FAILED(rc.rt->CreateCompatibleRenderTarget(
                D2D1::SizeF(rc.W, rc.H),
                D2D1::SizeU(static_cast<UINT32>(rc.W * k + 0.5f), static_cast<UINT32>(rc.H * k + 0.5f)),
                &bakeRT)))
            return;

        ID2D1RenderTarget* mainRT = rc.rt;
        ID2D1DeviceContext1* mainDC1 = rc.dc1;
        rc.rt = bakeRT;
        rc.dc1 = nullptr; // bu tek seferlik çizimde doğrudan geometri kullan
        bakeRT->BeginDraw();
        bakeRT->Clear(D2D1::ColorF(0, 0, 0, 1));
        draw();
        HRESULT hr = bakeRT->EndDraw();
        rc.rt = mainRT;
        rc.dc1 = mainDC1;

        if (SUCCEEDED(hr)) bakeRT->GetBitmap(&baked);
        if (!baked) SafeRelease(bakeRT);
    }

    bool Draw(RenderContext& rc) const
    {
        if (!baked) return false;
        rc.rt->DrawBitmap(baked, D2D1::RectF(0, 0, rc.W, rc.H), 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        return true;
    }
};
