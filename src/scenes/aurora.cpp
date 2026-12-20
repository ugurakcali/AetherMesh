#include "scenes/aurora.h"
#include "core/diag.h"

void AuroraScene::ReleaseBrushes()
{
    SafeRelease(auSky_);
    for (auto& b : auRib_) SafeRelease(b);
    SafeRelease(auGlow_);
    baked_.Release();
}

void AuroraScene::OnEnter(RenderContext&)
{
    stars_.Reset(Diag::Now());
}

void AuroraScene::OnExit()
{
    ReleaseBrushes();
    stars_.ReleaseAll();
    mb_.ReleaseAll();
    rb_.ReleaseAll();
    trees_.ReleaseAll();
}

void AuroraScene::OnResize(RenderContext&)
{
    ReleaseBrushes();
    stars_.ReleaseAll();
    mb_.ReleaseAll();
    rb_.ReleaseAll();
    trees_.ReleaseAll();
}

void AuroraScene::OnDeviceLost()
{
    ReleaseBrushes();
    stars_.ReleaseRealization();
    mb_.ReleaseRealization();
    rb_.ReleaseRealization();
    trees_.ReleaseRealization();
}

void AuroraScene::AuroraAt(const RenderContext& rc, const FrameState& fs, float x, int r, float& yb, float& hh) const
{
    float ft = static_cast<float>(fs.t);
    float n1 = sinf(x * 0.0032f + ft * 0.10f + r * 1.7f) * 0.55f +
               sinf(x * 0.0087f - ft * 0.16f + r * 0.9f) * 0.30f +
               sinf(x * 0.019f + ft * 0.27f + r) * 0.15f;
    yb = rc.H * (0.40f + 0.06f * r) + n1 * rc.H * 0.07f;

    float n2 = 0.55f +
               0.30f * sinf(x * 0.0052f - ft * 0.08f + r * 2.3f) +
               0.15f * sinf(x * 0.013f + ft * 0.21f + r * 4.1f);
    if (fs.mAct > 0.f)
    {
        float d = (x - fs.mx) / 220.f;
        n2 += 0.45f * fs.mAct * expf(-d * d); // fare yakınında perde parlar
    }
    n2 *= 1.f + static_cast<float>(fs.bass) * 0.6f;
    hh = rc.H * (0.24f - 0.04f * r) * Clampf(n2, 0.12f, 1.5f);
}

void AuroraScene::BuildTrees(RenderContext& rc, float gy)
{
    RngScope rng(0x7EE5u);
    ID2D1GeometrySink* s = nullptr;
    ID2D1PathGeometry* g = rc.NewPath(&s);
    if (!g) return;

    s->SetFillMode(D2D1_FILL_MODE_WINDING);
    s->BeginFigure(Point2F(-10.f, rc.H + 10.f), D2D1_FIGURE_BEGIN_FILLED);
    for (int i = 0; i <= 40; i++)
        s->AddLine(Point2F(-10.f + (rc.W + 20.f) * i / 40.f, gy + sinf(i * 0.7f) * 6.f + sinf(i * 1.9f) * 3.f));
    s->AddLine(Point2F(rc.W + 10.f, rc.H + 10.f));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);

    for (float x = -10.f; x < rc.W + 10.f; x += 6.f + Rnd() * 14.f)
    {
        float u = x / rc.W;
        float edge = powf(fabsf(2.f * u - 1.f), 2.f);
        float th = (14.f + Rnd() * 30.f) * (0.6f + 1.6f * edge);
        float tw = th * (0.28f + Rnd() * 0.08f);
        float by = gy + 10.f;

        for (int k = 0; k < 3; k++) // üst üste üç üçgen: köknar
        {
            float y0 = by - th * (0.15f + 0.28f * k);
            float y1 = y0 - th * 0.55f;
            float hw = tw * (1.f - 0.25f * k);
            s->BeginFigure(Point2F(x - hw, y0), D2D1_FIGURE_BEGIN_FILLED);
            s->AddLine(Point2F(x, y1));
            s->AddLine(Point2F(x + hw, y0));
            s->EndFigure(D2D1_FIGURE_END_CLOSED);
        }
        s->BeginFigure(Point2F(x - 1.f, by), D2D1_FIGURE_BEGIN_FILLED);
        s->AddLine(Point2F(x - 1.f, by - th * 0.2f));
        s->AddLine(Point2F(x + 1.f, by - th * 0.2f));
        s->AddLine(Point2F(x + 1.f, by));
        s->EndFigure(D2D1_FIGURE_END_CLOSED);
    }

    s->Close();
    s->Release();
    trees_.ReleaseAll();
    trees_.geo = g;
    trees_.filled = true;
}

void AuroraScene::Draw(RenderContext& rc, const FrameState& fs)
{
    static constexpr unsigned c0[3] = { 0x58ffb4, 0x2de0d0, 0xa070ff };
    static constexpr unsigned c1[3] = { 0x2be0c8, 0x6a8cff, 0xff6ad5 };
    float hy = rc.H * 0.80f;

    if (!stars_.staticStars.geo)
    {
        stars_.Build(rc, 240, hy * 0.85f, 0xA11CEu);
        SkyHelpers::BuildRidge(rc, mb_, &rb_, hy, rc.H * 0.18f, 0x5EED5u, false, 1.1f); // zirveler perdelerin altında kalır
        BuildTrees(rc, hy + rc.H * 0.06f);
    }

    if (!auSky_)
    {
        auSky_ = rc.LinBrush(0, 0, 0, hy, {
            RenderContext::GS(0.f, 0x010309, 1.f),
            RenderContext::GS(0.55f, 0x03101f, 1.f),
            RenderContext::GS(1.f, 0x0a2836, 1.f)
        });
        for (int r = 0; r < 3; r++)
        {
            float mean = rc.H * (0.40f + 0.06f * r);
            float bot = mean + rc.H * 0.07f;
            float top = mean - rc.H * 0.07f - rc.H * (0.30f - 0.05f * r) * 1.2f;
            float k = (r == 2) ? 0.45f : 1.f; // mor perde daha silik
            auRib_[r] = rc.LinBrush(0, bot, 0, top, {
                RenderContext::GS(0.f, c0[r], 0.0f),
                RenderContext::GS(0.08f, c0[r], 0.30f * k),
                RenderContext::GS(0.35f, c1[r], 0.10f * k),
                RenderContext::GS(1.f, c1[r], 0.f)
            });
        }
        auGlow_ = rc.Radial(Hex(0x3dffb0), 0.10f);
    }
    if (!auSky_) return;

    // Gök, yıldızlar, dağ ve ağaçlar durağan: bir kez çizilip önbellekten basılır.
    auto drawStatic = [&] {
        rc.rt->FillRectangle(D2D1::RectF(0, 0, rc.W, hy + 1.f), auSky_);
        stars_.Draw(rc, fs.t, 0.f, 1);
        rc.FillGlow(auGlow_, rc.W * 0.5f, hy - rc.H * 0.05f, rc.W * 0.7f, rc.H * 0.2f);
        rc.solid->SetColor(CF(Hex(0x0a1626), 1.f)); rc.DrawShape(mb_, rc.solid, D2D1::Matrix3x2F::Identity());
        rc.solid->SetColor(CF(Hex(0xd8ecff), 0.30f)); rc.DrawShape(rb_, rc.solid, D2D1::Matrix3x2F::Identity());
        rc.solid->SetColor(CF(Hex(0x01040a), 1.f)); rc.DrawShape(trees_, rc.solid, D2D1::Matrix3x2F::Identity());
    };
    baked_.Bake(rc, drawStatic);
    if (!baked_.Draw(rc)) drawStatic();

    stars_.Draw(rc, fs.t, 0.f, 2);
    stars_.DrawShootingStar(rc, fs.t);

    constexpr int NP = 64;
    D2D1_POINT_2F bot[NP + 1], top[NP + 1];
    for (int r = 2; r >= 0; r--)
    {
        if (!auRib_[r]) continue;
        for (int i = 0; i <= NP; i++)
        {
            float x = -20.f + (rc.W + 40.f) * i / NP;
            float yb = 0.f, hh = 0.f;
            AuroraAt(rc, fs, x, r, yb, hh);
            bot[i] = Point2F(x, yb);
            top[NP - i] = Point2F(x, yb - hh);
        }

        ID2D1GeometrySink* s = nullptr;
        ID2D1PathGeometry* g = rc.NewPath(&s);
        if (!g) continue;
        s->BeginFigure(bot[0], D2D1_FIGURE_BEGIN_FILLED);
        s->AddLines(bot + 1, NP);
        s->AddLines(top, NP + 1);
        s->EndFigure(D2D1_FIGURE_END_CLOSED);
        s->Close();
        s->Release();
        if (!(Diag::g_skip & 1)) rc.rt->FillGeometry(g, auRib_[r]);
        g->Release();

        if (Diag::g_skip & 2) continue;

        // Perde ışınları: farklı parlaklıkta dikey dikdörtgenler
        int nr = (r == 0) ? 180 : ((r == 1) ? 120 : 0);
        for (int k = 0; k < 2; k++)
        {
            auRib_[r]->SetOpacity(k ? 1.f : 0.7f);
            for (int i = k; i < nr; i += 2)
            {
                float x = rc.W * (i + 0.5f) / nr + sinf(i * 12.9898f) * 3.f;
                float yb = 0.f, hh = 0.f;
                AuroraAt(rc, fs, x, r, yb, hh);
                float L = hh * (0.55f + 0.45f * (0.5f + 0.5f * sinf(i * 7.31f + static_cast<float>(fs.t) * 0.6f)));
                float w = 1.0f + (i % 3 == 0 ? 1.0f : 0.0f);
                rc.rt->FillRectangle(D2D1::RectF(x, yb - L, x + w, yb), auRib_[r]);
            }
        }
        auRib_[r]->SetOpacity(1.f);

        if (r < 2)
        {
            rc.solid->SetColor(CF(Hex(c0[r]), fminf(1.f, 0.28f * (1.f + static_cast<float>(fs.bass))))); // parlak alt kenar
            for (int i = 0; i < NP; i += 2)
                rc.rt->DrawLine(bot[i], bot[i + 2], rc.solid, 1.6f);
        }
    }
}
