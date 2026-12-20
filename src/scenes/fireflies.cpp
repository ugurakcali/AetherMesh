#include "scenes/fireflies.h"

void FirefliesScene::OnExit()
{
    hill_[0].ReleaseAll();
    hill_[1].ReleaseAll();
    moon_.ReleaseAll();
    SafeRelease(warmGlow_);
    flies_.clear();
}

void FirefliesScene::OnResize(RenderContext&)
{
    OnExit();
}

void FirefliesScene::OnDeviceLost()
{
    hill_[0].ReleaseRealization();
    hill_[1].ReleaseRealization();
    moon_.ReleaseRealization();
    SafeRelease(warmGlow_);
}

void FirefliesScene::BuildHills(RenderContext& rc)
{
    for (int k = 0; k < 2; k++)
    {
        ID2D1GeometrySink* s = nullptr;
        ID2D1PathGeometry* g = rc.NewPath(&s);
        if (!g) return;

        float base = rc.H * (k == 0 ? 0.80f : 0.88f);
        float amp = rc.H * (k == 0 ? 0.06f : 0.04f);
        s->BeginFigure(Point2F(0, rc.H), D2D1_FIGURE_BEGIN_FILLED);
        s->AddLine(Point2F(0, base));

        constexpr int seg = 5;
        for (int i = 0; i < seg; i++)
        {
            float x0 = rc.W * i / seg;
            float x1 = rc.W * (i + 1) / seg;
            float y1 = base + amp * sinf(i * 1.7f + k * 2.3f + 1.0f);
            s->AddBezier(D2D1::BezierSegment(
                Point2F(x0 + (x1 - x0) * 0.4f, base - amp * (0.6f + 0.4f * sinf(i * 2.9f + k))),
                Point2F(x0 + (x1 - x0) * 0.6f, y1 - amp),
                Point2F(x1, y1)));
            base = y1;
        }
        s->AddLine(Point2F(rc.W, rc.H));
        s->EndFigure(D2D1_FIGURE_END_CLOSED);
        s->Close();
        s->Release();

        hill_[k].ReleaseAll();
        hill_[k].geo = g;
        hill_[k].filled = true;
    }

    // Hilal ay: iki dairenin farkı
    float mr = rc.H * 0.045f;
    ID2D1EllipseGeometry* e1 = nullptr;
    ID2D1EllipseGeometry* e2 = nullptr;
    rc.factory->CreateEllipseGeometry(D2D1::Ellipse(Point2F(0, 0), mr, mr), &e1);
    rc.factory->CreateEllipseGeometry(D2D1::Ellipse(Point2F(mr * 0.42f, -mr * 0.18f), mr * 0.9f, mr * 0.9f), &e2);
    if (e1 && e2)
    {
        ID2D1GeometrySink* s = nullptr;
        ID2D1PathGeometry* g = rc.NewPath(&s);
        if (g)
        {
            e1->CombineWithGeometry(e2, D2D1_COMBINE_MODE_EXCLUDE, nullptr, s);
            s->Close();
            s->Release();
            moon_.ReleaseAll();
            moon_.geo = g;
            moon_.filled = true;
        }
    }
    SafeRelease(e1);
    SafeRelease(e2);
}

void FirefliesScene::InitFlies(RenderContext& rc)
{
    flies_.clear();
    int n = static_cast<int>(Clampf(rc.W * rc.H / 22000.f, 30.f, 60.f));
    flies_.reserve(static_cast<size_t>(n));
    for (int i = 0; i < n; i++)
    {
        Fly f;
        f.x = Rnd() * rc.W;
        f.y = rc.H * (0.25f + Rnd() * 0.65f);
        f.ang = Rnd() * 6.2831853f;
        f.spd = 8.f + Rnd() * 14.f;
        f.ph = Rnd() * 6.2831853f;
        f.fr = 0.6f + Rnd() * 1.4f;
        f.sz = 1.2f + Rnd() * 1.4f;
        f.depth = Rnd();
        f.warm = Rnd() < 0.7f;
        flies_.push_back(f);
    }
}

void FirefliesScene::Update(RenderContext& rc, const FrameState& fs)
{
    if (flies_.empty()) InitFlies(rc);
    for (auto& f : flies_)
    {
        f.ang += sinf(static_cast<float>(fs.t * 0.7 * f.fr) + f.ph) * 1.2f * fs.dt; // yumuşak gezinme
        float vx = cosf(f.ang) * f.spd;
        float vy = sinf(f.ang) * f.spd * 0.6f;

        if (fs.mAct > 0.f)
        {
            float dx = f.x - fs.mx, dy = f.y - fs.my;
            float d2 = dx * dx + dy * dy;
            if (d2 < 280.f * 280.f && d2 > 1.f)
            {
                float d = sqrtf(d2);
                float fall = (1.f - d / 280.f) * fs.mAct;
                vx += (-(d - 70.f) * dx / d * 0.9f - dy / d * 30.f) * fall;
                vy += (-(d - 70.f) * dy / d * 0.9f + dx / d * 30.f) * fall;
            }
        }
        f.x += vx * fs.dt;
        f.y += vy * fs.dt;
        if (f.x < -30.f) f.x = rc.W + 30.f; else if (f.x > rc.W + 30.f) f.x = -30.f;
        if (f.y < rc.H * 0.12f) f.ang = fabsf(f.ang); else if (f.y > rc.H * 0.95f) f.ang = -fabsf(f.ang);
    }
}

void FirefliesScene::WarmUp(RenderContext& rc, double t)
{
    FrameState fs;
    fs.t = t;
    fs.dt = 0.05f;
    for (int i = 0; i < 30; i++) Update(rc, fs);
}

void FirefliesScene::DrawFly(RenderContext& rc, const Fly& f, const FrameState& fs)
{
    float b = 0.12f + 0.88f * powf(0.5f + 0.5f * sinf(static_cast<float>(fs.t * f.fr * 1.7) + f.ph), 6.f); // kırpışma
    b = fminf(1.f, b * static_cast<float>(1.0 + fs.bass * 0.8));

    ID2D1RadialGradientBrush* g = f.warm ? warmGlow_ : rc.glow2;
    if (!g) return;
    float r = f.sz * (5.f + 4.f * b);
    g->SetOpacity(b);
    rc.FillGlow(g, f.x, f.y, r, r);
    g->SetOpacity(1.f);

    rc.solid->SetColor(f.warm
        ? D2D1::ColorF(1.0f, 0.96f, 0.72f, 0.35f + 0.65f * b)
        : CF(Lighten(rc.th.a2, 0.6f), 0.35f + 0.65f * b));
    rc.rt->FillEllipse(D2D1::Ellipse(Point2F(f.x, f.y), f.sz * 0.8f, f.sz * 0.8f), rc.solid);
}

void FirefliesScene::Draw(RenderContext& rc, const FrameState& fs)
{
    if (!hill_[0].geo) BuildHills(rc);
    if (!warmGlow_) warmGlow_ = rc.Radial(Hex(0xffc46b), 0.5f);

    // Süzülen bokeh
    for (int i = 0; i < 9; i++)
    {
        float fx = fmodf(i * 0.618f + 0.1f, 1.f) * rc.W;
        float fy = rc.H * (1.1f - fmodf(static_cast<float>(fs.t * 0.004 * (1 + i % 3)) + i * 0.37f, 1.2f));
        float r = 40.f + 70.f * fmodf(i * 0.41f, 1.f);
        ID2D1RadialGradientBrush* g = (i & 1) ? rc.glow1 : rc.glow2;
        if (g)
        {
            g->SetOpacity(0.12f);
            rc.FillGlow(g, fx, fy, r, r);
            g->SetOpacity(1.f);
        }
    }

    // Hilal ay
    float mxp = rc.W * 0.14f, myp = rc.H * 0.18f, mr = rc.H * 0.045f;
    if (warmGlow_)
    {
        warmGlow_->SetOpacity(0.35f);
        rc.FillGlow(warmGlow_, mxp, myp, mr * 3.2f, mr * 3.2f);
        warmGlow_->SetOpacity(1.f);
    }
    rc.solid->SetColor(D2D1::ColorF(1.0f, 0.97f, 0.86f, 0.92f));
    rc.DrawShape(moon_, rc.solid, D2D1::Matrix3x2F::Translation(mxp, myp));

    rc.solid->SetColor(CF(Lerp(rc.th.bottom, { 0, 0, 0 }, 0.35f), 1.f));
    rc.DrawShape(hill_[0], rc.solid, D2D1::Matrix3x2F::Identity());
    for (const auto& f : flies_) if (f.depth < 0.5f) DrawFly(rc, f, fs);

    rc.solid->SetColor(CF(Lerp(rc.th.bottom, { 0, 0, 0 }, 0.62f), 1.f));
    rc.DrawShape(hill_[1], rc.solid, D2D1::Matrix3x2F::Identity());
    for (const auto& f : flies_) if (f.depth >= 0.5f) DrawFly(rc, f, fs);
}
