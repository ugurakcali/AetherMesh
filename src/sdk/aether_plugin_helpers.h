#pragma once

#include "sdk/aether_plugin.h"

#include <cmath>
#include <initializer_list>
#include <vector>

// Eklenti (.dll) yazarları için yalnızca başlık dosyasından oluşan Direct2D yardımcıları.
// Ana programa bağlantı gerektirmez; her eklenti tek başına ~25-40 KB olarak derlenir.
namespace AetherSdk
{
    using D2D1::Point2F;

    template <class T>
    inline void SafeRelease(T*& p)
    {
        if (p) { p->Release(); p = nullptr; }
    }

    inline float Clampf(float v, float a, float b)
    {
        return v < a ? a : (v > b ? b : v);
    }

    struct Rng
    {
        unsigned state = 0x9E3779B9u;
        explicit Rng(unsigned seed = 0x9E3779B9u) : state(seed) {}
        float Next()
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return (state & 0xFFFFFFu) / 16777216.f;
        }
    };

    inline AetherColor3 Hex(uint32_t v)
    {
        return { ((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f };
    }

    inline AetherColor3 Lerp(AetherColor3 a, AetherColor3 b, float f)
    {
        return { a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f };
    }

    inline AetherColor3 Lighten(AetherColor3 c, float f)
    {
        return Lerp(c, { 1.f, 1.f, 1.f }, f);
    }

    inline D2D1_COLOR_F CF(AetherColor3 c, float a)
    {
        return D2D1::ColorF(c.r, c.g, c.b, a);
    }

    inline D2D1_GRADIENT_STOP GS(float p, uint32_t hex, float a)
    {
        return { p, CF(Hex(hex), a) };
    }

    inline ID2D1GradientStopCollection* Stops(const AetherHostApi* h, AetherColor3 a, float aa,
                                              AetherColor3 b, float ba, float p0 = 0.f, float p1 = 1.f)
    {
        D2D1_GRADIENT_STOP st[2] = { { p0, CF(a, aa) }, { p1, CF(b, ba) } };
        ID2D1GradientStopCollection* c = nullptr;
        h->rt->CreateGradientStopCollection(st, 2, &c);
        return c;
    }

    inline ID2D1RadialGradientBrush* Radial(const AetherHostApi* h, AetherColor3 c, float a)
    {
        ID2D1GradientStopCollection* s = Stops(h, c, a, c, 0.f);
        ID2D1RadialGradientBrush* b = nullptr;
        if (s)
        {
            h->rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(Point2F(0, 0), Point2F(0, 0), 1, 1), s, &b);
            s->Release();
        }
        return b;
    }

    inline ID2D1RadialGradientBrush* RadialStops(const AetherHostApi* h,
                                                 std::initializer_list<D2D1_GRADIENT_STOP> stops)
    {
        ID2D1GradientStopCollection* s = nullptr;
        ID2D1RadialGradientBrush* b = nullptr;
        if (SUCCEEDED(h->rt->CreateGradientStopCollection(stops.begin(), static_cast<UINT32>(stops.size()), &s)))
        {
            h->rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(Point2F(0, 0), Point2F(0, 0), 1, 1), s, &b);
            s->Release();
        }
        return b;
    }

    inline ID2D1LinearGradientBrush* LinBrush(const AetherHostApi* h, float x0, float y0, float x1, float y1,
                                              std::initializer_list<D2D1_GRADIENT_STOP> stops)
    {
        ID2D1GradientStopCollection* c = nullptr;
        ID2D1LinearGradientBrush* b = nullptr;
        if (SUCCEEDED(h->rt->CreateGradientStopCollection(stops.begin(), static_cast<UINT32>(stops.size()), &c)))
        {
            h->rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(Point2F(x0, y0), Point2F(x1, y1)), c, &b);
            c->Release();
        }
        return b;
    }

    inline void FillGlow(const AetherHostApi* h, ID2D1RadialGradientBrush* b, float x, float y, float rx, float ry)
    {
        if (!b) return;
        b->SetCenter(Point2F(x, y));
        b->SetRadiusX(rx);
        b->SetRadiusY(ry);
        h->rt->FillEllipse(D2D1::Ellipse(Point2F(x, y), rx, ry), b);
    }

    inline ID2D1PathGeometry* NewPath(const AetherHostApi* h, ID2D1GeometrySink** sink)
    {
        ID2D1PathGeometry* g = nullptr;
        if (FAILED(h->factory->CreatePathGeometry(&g))) return nullptr;
        if (FAILED(g->Open(sink))) { g->Release(); return nullptr; }
        return g;
    }

    struct Shape
    {
        ID2D1Geometry* geo = nullptr;
        ID2D1GeometryRealization* real = nullptr;
        bool filled = false;
        float stroke = 1.f;

        void ReleaseRealization() { SafeRelease(real); }
        void ReleaseAll() { SafeRelease(real); SafeRelease(geo); }
    };

    inline void Group(const AetherHostApi* h, std::vector<ID2D1Geometry*>& v, Shape& dst)
    {
        ID2D1GeometryGroup* g = nullptr;
        if (!v.empty())
            h->factory->CreateGeometryGroup(D2D1_FILL_MODE_WINDING, v.data(), static_cast<UINT32>(v.size()), &g);
        for (auto* p : v) p->Release();
        v.clear();
        dst.ReleaseAll();
        dst.geo = g;
        dst.filled = true;
    }

    inline void DrawShape(const AetherHostApi* h, Shape& s, ID2D1Brush* b, const D2D1::Matrix3x2F& m)
    {
        if (!s.geo || !b) return;
        h->rt->SetTransform(m);
        bool done = false;
        if (h->dc1)
        {
            if (!s.real)
            {
                float tol = 0.25f / (h->scale * h->renderK * 1.25f);
                if (s.filled) h->dc1->CreateFilledGeometryRealization(s.geo, tol, &s.real);
                else h->dc1->CreateStrokedGeometryRealization(s.geo, tol, s.stroke, nullptr, &s.real);
            }
            if (s.real)
            {
                h->dc1->DrawGeometryRealization(s.real, b);
                done = true;
            }
        }
        if (!done)
        {
            if (s.filled) h->rt->FillGeometry(s.geo, b);
            else h->rt->DrawGeometry(s.geo, b, s.stroke);
        }
        h->rt->SetTransform(D2D1::Matrix3x2F::Identity());
    }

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
        void Bake(const AetherHostApi* h, F draw)
        {
            // HiDPI ekranlarda (2560x1600 / 4K) keskinlik için doğal piksel çözünürlüğünde fırınla (en çok 2x)
            float k = Clampf(h->scale * h->renderK, 1.0f, 2.0f);
            if (baked || FAILED(h->rt->CreateCompatibleRenderTarget(
                    D2D1::SizeF(h->W, h->H),
                    D2D1::SizeU(static_cast<UINT32>(h->W * k + 0.5f), static_cast<UINT32>(h->H * k + 0.5f)),
                    &bakeRT)))
                return;

            AetherHostApi tmp = *h;
            tmp.rt = bakeRT;
            tmp.dc1 = nullptr;
            bakeRT->BeginDraw();
            bakeRT->Clear(D2D1::ColorF(0, 0, 0, 1));
            draw(&tmp);
            HRESULT hr = bakeRT->EndDraw();

            if (SUCCEEDED(hr)) bakeRT->GetBitmap(&baked);
            if (!baked) SafeRelease(bakeRT);
        }

        bool Draw(const AetherHostApi* h) const
        {
            if (!baked) return false;
            h->rt->DrawBitmap(baked, D2D1::RectF(0, 0, h->W, h->H), 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            return true;
        }
    };

    // Radyal gradyan parıltıyı bir kez kompakt bir bitmape fırınlar; her karede canlı shader
    // yerine DrawBitmap ile çizilerek GPU yükünü ciddi ölçüde düşürür (kalite kaybı olmadan).
    struct GlowSprite
    {
        ID2D1Bitmap* bmp = nullptr;

        void Release() { SafeRelease(bmp); }

        void Bake(const AetherHostApi* h, std::initializer_list<D2D1_GRADIENT_STOP> stops, UINT32 px = 128)
        {
            if (bmp || !h || !h->rt) return;
            ID2D1BitmapRenderTarget* rt = nullptr;
            if (FAILED(h->rt->CreateCompatibleRenderTarget(
                    D2D1::SizeF(static_cast<float>(px), static_cast<float>(px)),
                    D2D1::SizeU(px, px),
                    &rt)))
                return;

            ID2D1GradientStopCollection* sc = nullptr;
            ID2D1RadialGradientBrush* rb = nullptr;
            float half = px * 0.5f;
            float rad = half - 1.f;
            if (SUCCEEDED(rt->CreateGradientStopCollection(stops.begin(), static_cast<UINT32>(stops.size()), &sc)))
            {
                rt->CreateRadialGradientBrush(
                    D2D1::RadialGradientBrushProperties(Point2F(half, half), Point2F(0, 0), rad, rad),
                    sc, &rb);
                sc->Release();
            }

            rt->BeginDraw();
            rt->Clear(D2D1::ColorF(0.f, 0.f, 0.f, 0.f));
            if (rb)
            {
                rt->FillEllipse(D2D1::Ellipse(Point2F(half, half), rad, rad), rb);
                rb->Release();
            }
            if (SUCCEEDED(rt->EndDraw()))
                rt->GetBitmap(&bmp);
            rt->Release();
        }

        void BakeRadial(const AetherHostApi* h, AetherColor3 c, float alpha, UINT32 px = 64)
        {
            Bake(h, { { 0.f, CF(c, alpha) }, { 1.f, CF(c, 0.f) } }, px);
        }

        void Draw(const AetherHostApi* h, float cx, float cy, float rx, float ry, float opacity = 1.f) const
        {
            if (!bmp || opacity <= 0.002f) return;
            h->rt->DrawBitmap(
                bmp,
                D2D1::RectF(cx - rx, cy - ry, cx + rx, cy + ry),
                opacity > 1.f ? 1.f : opacity,
                D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        }
    };
}
