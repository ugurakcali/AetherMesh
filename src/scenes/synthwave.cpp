#include "scenes/synthwave.h"

void SynthwaveScene::ReleaseBrushes()
{
    SafeRelease(swSky_);
    SafeRelease(swGround_);
    SafeRelease(swSun_);
    SafeRelease(swGrid_);
    SafeRelease(swGlow_);
}

void SynthwaveScene::OnEnter(RenderContext&)
{
    swZ_ = 0.0;
}

void SynthwaveScene::OnExit()
{
    ReleaseBrushes();
    stars_.ReleaseAll();
    mb_.ReleaseAll();
    rb_.ReleaseAll();
    mf_.ReleaseAll();
    rf_.ReleaseAll();
    swZ_ = 0.0;
}

void SynthwaveScene::OnResize(RenderContext&)
{
    ReleaseBrushes();
    stars_.ReleaseAll();
    mb_.ReleaseAll();
    rb_.ReleaseAll();
    mf_.ReleaseAll();
    rf_.ReleaseAll();
}

void SynthwaveScene::OnDeviceLost()
{
    ReleaseBrushes();
    stars_.ReleaseRealization();
    mb_.ReleaseRealization();
    rb_.ReleaseRealization();
    mf_.ReleaseRealization();
    rf_.ReleaseRealization();
}

void SynthwaveScene::Draw(RenderContext& rc, const FrameState& fs)
{
    float hy = rc.H * 0.64f;
    float camH = rc.H - hy;

    if (!stars_.staticStars.geo)
    {
        stars_.Build(rc, 170, hy * 0.82f, 0x51A7u);
        SkyHelpers::BuildRidge(rc, mb_, &rb_, hy, rc.H * 0.19f, 0xBEEF01u, true, 1.0f);
        SkyHelpers::BuildRidge(rc, mf_, &rf_, hy, rc.H * 0.11f, 0xC0FFEEu, true, 1.4f);
    }

    if (!swSky_)
    {
        swSky_ = rc.LinBrush(0, 0, 0, hy, {
            RenderContext::GS(0.f, 0x04021a, 1.f),
            RenderContext::GS(0.45f, 0x180640, 1.f),
            RenderContext::GS(0.78f, 0x52105e, 1.f),
            RenderContext::GS(1.f, 0xc2185b, 1.f)
        });
        swGround_ = rc.LinBrush(0, hy, 0, rc.H, {
            RenderContext::GS(0.f, 0x1a0630, 1.f),
            RenderContext::GS(1.f, 0x040010, 1.f)
        });
        swSun_ = rc.LinBrush(0, 0, 0, 1, {
            RenderContext::GS(0.f, 0xffe86e, 1.f),
            RenderContext::GS(0.45f, 0xff9a3d, 1.f),
            RenderContext::GS(1.f, 0xff2e88, 1.f)
        });
        swGrid_ = rc.LinBrush(0, hy, 0, rc.H, {
            RenderContext::GS(0.f, 0xff3bd4, 0.f),
            RenderContext::GS(0.12f, 0xff3bd4, 0.35f),
            RenderContext::GS(1.f, 0xff6ee4, 1.f)
        });
        swGlow_ = rc.Radial(Hex(0xff3d8b), 0.32f);
    }
    if (!swSky_ || !swGround_ || !swSun_ || !swGrid_) return;

    float par = fs.mAct * (fs.mx - rc.W / 2.f) / rc.W; // fareyle hafif paralaks
    rc.rt->FillRectangle(D2D1::RectF(0, 0, rc.W, hy + 1.f), swSky_);
    stars_.Draw(rc, fs.t, -par * 6.f);

    // Güneş + aşağı akan şeritler (şeritler gökyüzü fırçasıyla oyulur: arkadaki gökle birebir aynı renk)
    float R = rc.H * 0.2f;
    float sx = rc.W / 2.f - par * 14.f;
    float sy = hy - R * 0.38f;
    float pulse = 1.f + static_cast<float>(fs.bass) * 0.3f;

    rc.FillGlow(swGlow_, sx, sy, R * 2.4f * pulse, R * 2.0f * pulse);
    swSun_->SetStartPoint(Point2F(0, sy - R));
    swSun_->SetEndPoint(Point2F(0, sy + R));
    rc.rt->FillEllipse(D2D1::Ellipse(Point2F(sx, sy), R, R), swSun_);

    float per = R * 0.17f;
    float off = fmodf(static_cast<float>(fs.t * 7.0), per);
    float st0 = sy - R * 0.45f; // şeritler güneşin üst-ortasından başlar, aşağı doğru kalınlaşır
    for (float y = st0 + off - per; y < sy + R; y += per)
    {
        if (y < st0) continue;
        float k = (y - st0) / (R * 1.45f);
        float y1 = fminf(y + per * (0.06f + 0.6f * k), hy);
        if (y >= y1) break;
        float half = sqrtf(fmaxf(0.f, R * R - (y - sy) * (y - sy))) + 1.f;
        rc.rt->FillRectangle(D2D1::RectF(sx - half, y, sx + half, y1), swSky_);
    }

    if (swGlow_)
    {
        swGlow_->SetOpacity(0.8f);
        rc.FillGlow(swGlow_, rc.W / 2.f, hy, rc.W * 0.65f, rc.H * 0.09f);
        swGlow_->SetOpacity(1.f);
    }

    // Dağlar (neon kenarlı)
    auto tb = D2D1::Matrix3x2F::Translation(-par * 10.f, 0);
    auto tf = D2D1::Matrix3x2F::Translation(-par * 22.f, 0);
    rc.solid->SetColor(CF(Hex(0x1d0a3a), 1.f)); rc.DrawShape(mb_, rc.solid, tb);
    rc.solid->SetColor(CF(Hex(0x36e7ff), 0.30f)); rc.DrawShape(rb_, rc.solid, tb);
    rc.solid->SetColor(CF(Hex(0x12052a), 1.f)); rc.DrawShape(mf_, rc.solid, tf);
    rc.solid->SetColor(CF(Hex(0xff4fd8), 0.65f)); rc.DrawShape(rf_, rc.solid, tf);

    // Zemin + perspektif ızgara (müzikle hızlanır ve parlar)
    rc.rt->FillRectangle(D2D1::RectF(0, hy, rc.W, rc.H), swGround_);
    swZ_ += fs.dt * 0.9 * (1.0 + fs.bass * 1.5);
    float ph = static_cast<float>(fmod(swZ_, 1.0));
    swGrid_->SetOpacity(fminf(1.f, 0.8f + 0.3f * static_cast<float>(fs.bass)));

    for (int i = 0; i < 30; i++)
    {
        float z = i + 1.f - ph;
        float y = hy + camH * 0.8f / z;
        if (y > rc.H + 2.f) continue;
        float lw = 0.6f + 1.4f * (y - hy) / camH;
        rc.rt->FillRectangle(D2D1::RectF(0, y - lw / 2.f, rc.W, y + lw / 2.f), swGrid_);
    }

    float vx = rc.W / 2.f - par * 30.f;
    for (int j = -24; j <= 24; j++)
        rc.rt->DrawLine(Point2F(vx, hy), Point2F(vx + j * rc.W * 0.075f, rc.H), swGrid_, 1.1f);
    swGrid_->SetOpacity(1.f);

    rc.solid->SetColor(CF(Hex(0xff7ae6), 0.8f));
    rc.rt->DrawLine(Point2F(0, hy), Point2F(rc.W, hy), rc.solid, 1.2f);
}
