#pragma once

#include "sdk/aether_plugin_helpers.h"
#include <vector>

namespace AetherSdk
{
    struct TwinkleStar
    {
        float x, y, ph, sp, r;
    };

    struct Starfield
    {
        Shape staticStars;
        std::vector<TwinkleStar> twinkles;
        double shootT = -100.0;
        double shootNext = 0.0;
        float shX = 0.f, shY = 0.f, shDX = 0.f, shDY = 0.f;
        Rng shootRng{ 0x57A85u };

        void Reset(double now)
        {
            ReleaseAll();
            shootT = -100.0;
            shootNext = now + 4.0;
        }

        void ReleaseRealization() { staticStars.ReleaseRealization(); }

        void ReleaseAll()
        {
            staticStars.ReleaseAll();
            twinkles.clear();
        }

        void Build(const AetherHostApi* h, int count, float ymax, unsigned seed)
        {
            Rng rng(seed);
            std::vector<ID2D1Geometry*> parts;
            parts.reserve(static_cast<size_t>(count));
            for (int i = 0; i < count; i++)
            {
                float x = rng.Next() * h->W;
                float y = ymax * powf(rng.Next(), 1.3f);
                float r = 0.45f + rng.Next() * rng.Next() * 1.1f;
                ID2D1EllipseGeometry* e = nullptr;
                if (SUCCEEDED(h->factory->CreateEllipseGeometry(D2D1::Ellipse(Point2F(x, y), r, r), &e)))
                    parts.push_back(e);
            }
            twinkles.clear();
            for (int i = 0; i < 18; i++)
            {
                twinkles.push_back({
                    rng.Next() * h->W,
                    ymax * powf(rng.Next(), 1.2f),
                    rng.Next() * 6.283f,
                    0.5f + rng.Next() * 1.5f,
                    0.9f + rng.Next() * 0.8f
                });
            }
            Group(h, parts, staticStars);
        }

        void Draw(const AetherHostApi* h, double t, float dx, int part = 3)
        {
            if (part & 1)
            {
                h->solid->SetColor(D2D1::ColorF(0.85f, 0.9f, 1.f, 0.55f));
                DrawShape(h, staticStars, h->solid, D2D1::Matrix3x2F::Translation(dx, 0));
            }
            if (part & 2)
            {
                for (const auto& s : twinkles)
                {
                    float b = powf(0.5f + 0.5f * sinf(static_cast<float>(t * s.sp) + s.ph), 3.f);
                    h->solid->SetColor(D2D1::ColorF(1, 1, 1, 0.15f + 0.85f * b));
                    h->rt->FillEllipse(D2D1::Ellipse(Point2F(s.x + dx, s.y), s.r, s.r), h->solid);
                    if (b > 0.6f)
                    {
                        h->solid->SetColor(D2D1::ColorF(1, 1, 1, (b - 0.6f) * 0.9f));
                        float L = s.r * 5.f * b;
                        h->rt->DrawLine(Point2F(s.x + dx - L, s.y), Point2F(s.x + dx + L, s.y), h->solid, 0.6f);
                        h->rt->DrawLine(Point2F(s.x + dx, s.y - L), Point2F(s.x + dx, s.y + L), h->solid, 0.6f);
                    }
                }
            }
        }

        void DrawShootingStar(const AetherHostApi* h, double t)
        {
            if (t > shootNext)
            {
                shootT = t;
                shootNext = t + 8.0 + shootRng.Next() * 14.0;
                shX = h->W * (0.15f + shootRng.Next() * 0.7f);
                shY = h->H * (0.05f + shootRng.Next() * 0.22f);
                float a = 0.3f + shootRng.Next() * 0.35f;
                if (shootRng.Next() < 0.5f) a = 3.14159f - a;
                shDX = cosf(a);
                shDY = sinf(a);
            }
            float p = static_cast<float>((t - shootT) / 0.9);
            if (p < 0.f || p > 1.f) return;

            float d = p * h->W * 0.32f;
            float hx = shX + shDX * d;
            float hy = shY + shDY * d;
            float fade = sinf(p * 3.14159f);

            for (int k = 0; k < 6; k++)
            {
                float a0 = k * 20.f;
                float a1 = (k + 1) * 20.f;
                h->solid->SetColor(D2D1::ColorF(1, 1, 1, fade * (1.f - k / 6.f) * 0.85f));
                h->rt->DrawLine(
                    Point2F(hx - shDX * a0, hy - shDY * a0),
                    Point2F(hx - shDX * a1, hy - shDY * a1),
                    h->solid, 1.6f - k * 0.2f, h->roundCap);
            }
        }
    };

    inline void BuildRidge(const AetherHostApi* h, Shape& fillDst, Shape* rimDst,
                           float baseY, float maxH, unsigned seed, bool valley, float rimW)
    {
        constexpr int N = 128;
        float hv[N + 1];
        {
            Rng rng(seed);
            hv[0] = 0.3f + 0.4f * rng.Next();
            hv[N] = 0.3f + 0.4f * rng.Next();
            float amp = 0.7f;
            for (int step = N; step > 1; step /= 2, amp *= 0.56f)
            {
                for (int i = 0; i < N; i += step)
                    hv[i + step / 2] = (hv[i] + hv[i + step]) * 0.5f + (rng.Next() - 0.5f) * amp;
            }
        }

        std::vector<D2D1_POINT_2F> pts;
        pts.reserve(N + 1);
        for (int i = 0; i <= N; i++)
        {
            float u = static_cast<float>(i) / N;
            float x = -60.f + u * (h->W + 120.f);
            float env = valley ? 0.12f + 0.88f * powf(fabsf(2.f * u - 1.f), 1.2f) : 1.f;
            pts.push_back(Point2F(x, baseY - Clampf(hv[i], 0.04f, 1.f) * env * maxH));
        }

        ID2D1GeometrySink* s = nullptr;
        ID2D1PathGeometry* g = NewPath(h, &s);
        if (!g) return;
        s->BeginFigure(Point2F(-60.f, h->H + 10.f), D2D1_FIGURE_BEGIN_FILLED);
        s->AddLines(pts.data(), static_cast<UINT32>(pts.size()));
        s->AddLine(Point2F(h->W + 60.f, h->H + 10.f));
        s->EndFigure(D2D1_FIGURE_END_CLOSED);
        s->Close();
        s->Release();

        fillDst.ReleaseAll();
        fillDst.geo = g;
        fillDst.filled = true;

        if (!rimDst) return;
        g = NewPath(h, &s);
        if (!g) return;
        s->BeginFigure(pts[0], D2D1_FIGURE_BEGIN_HOLLOW);
        s->AddLines(pts.data() + 1, static_cast<UINT32>(pts.size()) - 1);
        s->EndFigure(D2D1_FIGURE_END_OPEN);
        s->Close();
        s->Release();

        rimDst->ReleaseAll();
        rimDst->geo = g;
        rimDst->filled = false;
        rimDst->stroke = rimW;
    }

    inline void AddRect(const AetherHostApi* h, std::vector<ID2D1Geometry*>& v,
                        float x0, float y0, float x1, float y1)
    {
        ID2D1RectangleGeometry* r = nullptr;
        if (SUCCEEDED(h->factory->CreateRectangleGeometry(D2D1::RectF(x0, y0, x1, y1), &r)))
            v.push_back(r);
    }
}
