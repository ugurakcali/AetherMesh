#include "scenes/sky_helpers.h"

namespace SkyHelpers
{
    void Starfield::Reset(double now)
    {
        ReleaseAll();
        shootT = -100.0;
        shootNext = now + 4.0;
    }

    void Starfield::ReleaseAll()
    {
        staticStars.ReleaseAll();
        twinkles.clear();
    }

    void Starfield::Build(RenderContext& rc, int count, float ymax, unsigned seed)
    {
        RngScope rng(seed);
        std::vector<ID2D1Geometry*> parts;
        parts.reserve(static_cast<size_t>(count));
        for (int i = 0; i < count; i++)
        {
            float x = Rnd() * rc.W;
            float y = ymax * powf(Rnd(), 1.3f);
            float r = 0.45f + Rnd() * Rnd() * 1.1f;
            ID2D1EllipseGeometry* e = nullptr;
            if (SUCCEEDED(rc.factory->CreateEllipseGeometry(D2D1::Ellipse(Point2F(x, y), r, r), &e)))
                parts.push_back(e);
        }
        twinkles.clear();
        for (int i = 0; i < 18; i++)
        {
            twinkles.push_back({
                Rnd() * rc.W,
                ymax * powf(Rnd(), 1.2f),
                Rnd() * 6.283f,
                0.5f + Rnd() * 1.5f,
                0.9f + Rnd() * 0.8f
            });
        }
        rc.Group(parts, staticStars);
    }

    void Starfield::Draw(RenderContext& rc, double t, float dx, int part)
    {
        if (part & 1)
        {
            rc.solid->SetColor(D2D1::ColorF(0.85f, 0.9f, 1.f, 0.55f));
            rc.DrawShape(staticStars, rc.solid, D2D1::Matrix3x2F::Translation(dx, 0));
        }
        if (part & 2)
        {
            for (const auto& s : twinkles)
            {
                float b = powf(0.5f + 0.5f * sinf(static_cast<float>(t * s.sp) + s.ph), 3.f);
                rc.solid->SetColor(D2D1::ColorF(1, 1, 1, 0.15f + 0.85f * b));
                rc.rt->FillEllipse(D2D1::Ellipse(Point2F(s.x + dx, s.y), s.r, s.r), rc.solid);
                if (b > 0.6f) // küçük ışık haçı
                {
                    rc.solid->SetColor(D2D1::ColorF(1, 1, 1, (b - 0.6f) * 0.9f));
                    float L = s.r * 5.f * b;
                    rc.rt->DrawLine(Point2F(s.x + dx - L, s.y), Point2F(s.x + dx + L, s.y), rc.solid, 0.6f);
                    rc.rt->DrawLine(Point2F(s.x + dx, s.y - L), Point2F(s.x + dx, s.y + L), rc.solid, 0.6f);
                }
            }
        }
    }

    void Starfield::DrawShootingStar(RenderContext& rc, double t)
    {
        if (t > shootNext)
        {
            shootT = t;
            shootNext = t + 8.0 + Rnd() * 14.0;
            shX = rc.W * (0.15f + Rnd() * 0.7f);
            shY = rc.H * (0.05f + Rnd() * 0.22f);
            float a = 0.3f + Rnd() * 0.35f;
            if (Rnd() < 0.5f) a = 3.14159f - a;
            shDX = cosf(a);
            shDY = sinf(a);
        }
        float p = static_cast<float>((t - shootT) / 0.9);
        if (p < 0.f || p > 1.f) return;

        float d = p * rc.W * 0.32f;
        float hx = shX + shDX * d;
        float hy = shY + shDY * d;
        float fade = sinf(p * 3.14159f);

        for (int k = 0; k < 6; k++)
        {
            float a0 = k * 20.f;
            float a1 = (k + 1) * 20.f;
            rc.solid->SetColor(D2D1::ColorF(1, 1, 1, fade * (1.f - k / 6.f) * 0.85f));
            rc.rt->DrawLine(
                Point2F(hx - shDX * a0, hy - shDY * a0),
                Point2F(hx - shDX * a1, hy - shDY * a1),
                rc.solid, 1.6f - k * 0.2f, rc.roundCap);
        }
    }

    void BuildRidge(RenderContext& rc, Shape& fillDst, Shape* rimDst,
                    float baseY, float maxH, unsigned seed, bool valley, float rimW)
    {
        constexpr int N = 128;
        float h[N + 1];
        {
            RngScope rng(seed);
            h[0] = 0.3f + 0.4f * Rnd();
            h[N] = 0.3f + 0.4f * Rnd();
            float amp = 0.7f;
            for (int step = N; step > 1; step /= 2, amp *= 0.56f)
            {
                for (int i = 0; i < N; i += step)
                    h[i + step / 2] = (h[i] + h[i + step]) * 0.5f + (Rnd() - 0.5f) * amp;
            }
        }

        std::vector<D2D1_POINT_2F> pts;
        pts.reserve(N + 1);
        for (int i = 0; i <= N; i++)
        {
            float u = static_cast<float>(i) / N;
            float x = -60.f + u * (rc.W + 120.f);
            float env = valley ? 0.12f + 0.88f * powf(fabsf(2.f * u - 1.f), 1.2f) : 1.f;
            pts.push_back(Point2F(x, baseY - Clampf(h[i], 0.04f, 1.f) * env * maxH));
        }

        ID2D1GeometrySink* s = nullptr;
        ID2D1PathGeometry* g = rc.NewPath(&s);
        if (!g) return;
        s->BeginFigure(Point2F(-60.f, rc.H + 10.f), D2D1_FIGURE_BEGIN_FILLED);
        s->AddLines(pts.data(), static_cast<UINT32>(pts.size()));
        s->AddLine(Point2F(rc.W + 60.f, rc.H + 10.f));
        s->EndFigure(D2D1_FIGURE_END_CLOSED);
        s->Close();
        s->Release();

        fillDst.ReleaseAll();
        fillDst.geo = g;
        fillDst.filled = true;

        if (!rimDst) return;
        g = rc.NewPath(&s);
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
}
