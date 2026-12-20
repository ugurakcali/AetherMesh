// AetherMesh Eklentisi: Retro Gün Batımı (Synthwave)
#include "sdk/aether_sky_helpers.h"
#include <cmath>

using namespace AetherSdk;

namespace
{
    struct Settings
    {
        float speed = 1.0f;
        float bassReact = 1.0f;
        uint32_t colSunTop = 0xffe86e;
        uint32_t colSunBot = 0xff2e88;
        uint32_t colGrid = 0xff3bd4;
        uint32_t colRim = 0x36e7ff;
    };

    struct SynthwaveInst
    {
        Settings cfg;
        Starfield stars;
        Shape mb, rb, mf, rf;
        ID2D1LinearGradientBrush *swSky = nullptr, *swGround = nullptr, *swSun = nullptr, *swGrid = nullptr;
        ID2D1RadialGradientBrush *swGlow = nullptr;
        double swZ = 0.0;
        float builtW = 0.f, builtH = 0.f;

        void ReadSettings(const AetherHostApi* h, bool& cDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 1.0f), 0.1f, 3.0f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 1.0f), 0.0f, 3.0f);
            next.colSunTop = h->GetHex(h->configCtx, "color_sun_top", 0xffe86e);
            next.colSunBot = h->GetHex(h->configCtx, "color_sun_bot", 0xff2e88);
            next.colGrid = h->GetHex(h->configCtx, "color_grid", 0xff3bd4);
            next.colRim = h->GetHex(h->configCtx, "color_rim", 0x36e7ff);
            cDirty = (next.colSunTop != cfg.colSunTop) || (next.colSunBot != cfg.colSunBot) ||
                     (next.colGrid != cfg.colGrid) || (next.colRim != cfg.colRim);
            cfg = next;
        }

        void ReleaseBrushes() { SafeRelease(swSky); SafeRelease(swGround); SafeRelease(swSun); SafeRelease(swGrid); SafeRelease(swGlow); }
        void ReleaseAll() { ReleaseBrushes(); stars.ReleaseAll(); mb.ReleaseAll(); rb.ReleaseAll(); mf.ReleaseAll(); rf.ReleaseAll(); swZ = 0.0; builtW = builtH = 0.f; }
    };

    void* PlgCreate(const AetherHostApi* h) { auto* s = new SynthwaveInst(); bool c = false; s->ReadSettings(h, c); return s; }
    void PlgDestroy(void* inst) { auto* s = static_cast<SynthwaveInst*>(inst); if (s) { s->ReleaseAll(); delete s; } }
    void PlgOnEnter(void* inst, const AetherHostApi* h) { auto* s = static_cast<SynthwaveInst*>(inst); bool c = false; s->ReadSettings(h, c); if (c) s->ReleaseBrushes(); s->swZ = 0.0; }
    void PlgOnExit(void* inst) { static_cast<SynthwaveInst*>(inst)->ReleaseAll(); }
    void PlgOnResize(void* inst, const AetherHostApi*) { static_cast<SynthwaveInst*>(inst)->ReleaseAll(); }
    void PlgOnDeviceLost(void* inst)
    {
        auto* s = static_cast<SynthwaveInst*>(inst);
        s->ReleaseBrushes(); s->stars.ReleaseRealization();
        s->mb.ReleaseRealization(); s->rb.ReleaseRealization(); s->mf.ReleaseRealization(); s->rf.ReleaseRealization();
    }
    void PlgOnConfigReload(void* inst, const AetherHostApi* h) { auto* s = static_cast<SynthwaveInst*>(inst); bool c = false; s->ReadSettings(h, c); if (c) s->ReleaseBrushes(); }

    void PlgDraw(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<SynthwaveInst*>(inst);
        float hy = h->H * 0.64f, camH = h->H - hy;

        if (!s->stars.staticStars.geo || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f)
        {
            s->builtW = h->W; s->builtH = h->H;
            s->stars.Build(h, 170, hy * 0.82f, 0x51A7u);
            BuildRidge(h, s->mb, &s->rb, hy, h->H * 0.19f, 0xBEEF01u, true, 1.0f);
            BuildRidge(h, s->mf, &s->rf, hy, h->H * 0.11f, 0xC0FFEEu, true, 1.4f);
        }

        if (!s->swSky)
        {
            AetherColor3 cSunMid = Lerp(Hex(s->cfg.colSunTop), Hex(s->cfg.colSunBot), 0.5f);
            s->swSky = LinBrush(h, 0, 0, 0, hy, {
                GS(0.f, 0x04021a, 1.f), GS(0.45f, 0x180640, 1.f), GS(0.78f, 0x52105e, 1.f),
                { 1.f, CF(Lerp(Hex(s->cfg.colSunBot), Hex(0x52105e), 0.35f), 1.f) }
            });
            s->swGround = LinBrush(h, 0, hy, 0, h->H, { GS(0.f, 0x1a0630, 1.f), GS(1.f, 0x040010, 1.f) });
            s->swSun = LinBrush(h, 0, 0, 0, 1, {
                { 0.f, CF(Hex(s->cfg.colSunTop), 1.f) },
                { 0.45f, CF(cSunMid, 1.f) },
                { 1.f, CF(Hex(s->cfg.colSunBot), 1.f) }
            });
            s->swGrid = LinBrush(h, 0, hy, 0, h->H, {
                { 0.f, CF(Hex(s->cfg.colGrid), 0.f) },
                { 0.12f, CF(Hex(s->cfg.colGrid), 0.35f) },
                { 1.f, CF(Lighten(Hex(s->cfg.colGrid), 0.25f), 1.f) }
            });
            s->swGlow = Radial(h, Hex(s->cfg.colSunBot), 0.32f);
        }
        if (!s->swSky || !s->swGround || !s->swSun || !s->swGrid) return;

        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        float par = fs->mAct * (fs->mx - h->W / 2.f) / h->W;
        h->rt->FillRectangle(D2D1::RectF(0, 0, h->W, hy + 1.f), s->swSky);
        s->stars.Draw(h, fs->t, -par * 6.f);

        float R = h->H * 0.2f, sx = h->W / 2.f - par * 14.f, sy = hy - R * 0.38f, pulse = 1.f + bassF * 0.3f;
        FillGlow(h, s->swGlow, sx, sy, R * 2.4f * pulse, R * 2.0f * pulse);
        s->swSun->SetStartPoint(Point2F(0, sy - R)); s->swSun->SetEndPoint(Point2F(0, sy + R));
        h->rt->FillEllipse(D2D1::Ellipse(Point2F(sx, sy), R, R), s->swSun);

        float per = R * 0.17f, off = fmodf(static_cast<float>(fs->t * 7.0 * s->cfg.speed), per);
        float st0 = sy - R * 0.45f;
        for (float y = st0 + off - per; y < sy + R; y += per)
        {
            if (y < st0) continue;
            float k = (y - st0) / (R * 1.45f), y1 = fminf(y + per * (0.06f + 0.6f * k), hy);
            if (y >= y1) break;
            float half = sqrtf(fmaxf(0.f, R * R - (y - sy) * (y - sy))) + 1.f;
            h->rt->FillRectangle(D2D1::RectF(sx - half, y, sx + half, y1), s->swSky);
        }
        if (s->swGlow) { s->swGlow->SetOpacity(0.8f); FillGlow(h, s->swGlow, h->W / 2.f, hy, h->W * 0.65f, h->H * 0.09f); s->swGlow->SetOpacity(1.f); }

        auto tb = D2D1::Matrix3x2F::Translation(-par * 10.f, 0);
        auto tf = D2D1::Matrix3x2F::Translation(-par * 22.f, 0);
        h->solid->SetColor(CF(Hex(0x1d0a3a), 1.f)); DrawShape(h, s->mb, h->solid, tb);
        h->solid->SetColor(CF(Hex(s->cfg.colRim), 0.30f)); DrawShape(h, s->rb, h->solid, tb);
        h->solid->SetColor(CF(Hex(0x12052a), 1.f)); DrawShape(h, s->mf, h->solid, tf);
        h->solid->SetColor(CF(Hex(s->cfg.colGrid), 0.65f)); DrawShape(h, s->rf, h->solid, tf);

        h->rt->FillRectangle(D2D1::RectF(0, hy, h->W, h->H), s->swGround);
        s->swZ += fs->dt * 0.9 * s->cfg.speed * (1.0 + bassF * 1.5);
        float ph = static_cast<float>(fmod(s->swZ, 1.0));
        s->swGrid->SetOpacity(fminf(1.f, 0.8f + 0.3f * bassF));
        for (int i = 0; i < 30; i++)
        {
            float z = i + 1.f - ph, y = hy + camH * 0.8f / z;
            if (y > h->H + 2.f) continue;
            float lw = 0.6f + 1.4f * (y - hy) / camH;
            h->rt->FillRectangle(D2D1::RectF(0, y - lw / 2.f, h->W, y + lw / 2.f), s->swGrid);
        }
        float vx = h->W / 2.f - par * 30.f;
        for (int j = -24; j <= 24; j++)
            h->rt->DrawLine(Point2F(vx, hy), Point2F(vx + j * h->W * 0.075f, h->H), s->swGrid, 1.1f);
        s->swGrid->SetOpacity(1.f);
        h->solid->SetColor(CF(Lighten(Hex(s->cfg.colGrid), 0.3f), 0.8f));
        h->rt->DrawLine(Point2F(0, hy), Point2F(h->W, hy), h->solid, 1.2f);
    }

    const AetherSceneDesc kDesc = {
        AETHER_PLUGIN_API_VERSION, sizeof(AetherSceneDesc),
        L"synthwave", L"Retro Gün Batımı", AETHER_SCENE_NONE,
        PlgCreate, PlgDestroy, PlgOnEnter, PlgOnExit, PlgOnResize,
        PlgOnDeviceLost, nullptr, PlgOnConfigReload, nullptr, PlgDraw, nullptr
    };
}

AETHER_PLUGIN_EXPORT const AetherSceneDesc* AetherGetScene(uint32_t hostApiVersion)
{
    return (hostApiVersion == AETHER_PLUGIN_API_VERSION) ? &kDesc : nullptr;
}
