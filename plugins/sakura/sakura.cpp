// AetherMesh Eklentisi: Gece Sakurası (Zen Esintisi)
// Fırınlanmış dolunay, su yüzeyi, fraktal kiraz ağacı silüeti ve 3B dönen yapraklar.

#include "sdk/aether_sky_helpers.h"
#include <cmath>
#include <vector>

using namespace AetherSdk;

namespace
{
    struct Petal { float x, y, vx, vy, sz, rot, spin, ph, depth; int tone; };

    struct Settings
    {
        float speed = 1.0f;
        float density = 1.0f;
        float wind = 1.0f;
        float bassReact = 1.0f;
        uint32_t colSkyTop = 0x070a1c;
        uint32_t colSkyBot = 0x3b1c47;
        uint32_t colPetal = 0xffa6ca;
        uint32_t colMoon = 0xfff1f6;
    };

    struct SakuraInst
    {
        Settings cfg;
        Rng rng{ 0x5A1C0A11u };
        Starfield stars;
        BakedLayer bgBaked;
        ID2D1RadialGradientBrush* moonGlow = nullptr;
        std::vector<Petal> petals;
        float builtW = 0.f, builtH = 0.f;

        void ReadSettings(const AetherHostApi* h, bool& dDirty, bool& cDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 1.0f), 0.1f, 3.0f);
            next.density = Clampf(h->GetFloat(h->configCtx, "density", 1.0f), 0.4f, 2.5f);
            next.wind = Clampf(h->GetFloat(h->configCtx, "wind", 1.0f), -2.0f, 3.0f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 1.0f), 0.0f, 3.0f);
            next.colSkyTop = h->GetHex(h->configCtx, "color_sky_top", 0x070a1c);
            next.colSkyBot = h->GetHex(h->configCtx, "color_sky_bot", 0x3b1c47);
            next.colPetal = h->GetHex(h->configCtx, "color_petal", 0xffa6ca);
            next.colMoon = h->GetHex(h->configCtx, "color_moon", 0xfff1f6);
            dDirty = fabsf(next.density - cfg.density) > 0.01f;
            cDirty = (next.colSkyTop != cfg.colSkyTop) || (next.colSkyBot != cfg.colSkyBot) ||
                     (next.colPetal != cfg.colPetal) || (next.colMoon != cfg.colMoon);
            cfg = next;
        }

        void ReleaseDevice() { bgBaked.Release(); SafeRelease(moonGlow); }
        void ReleaseAll() { ReleaseDevice(); stars.ReleaseAll(); petals.clear(); builtW = builtH = 0.f; }

        void InitPetals(const AetherHostApi* h)
        {
            builtW = h->W; builtH = h->H;
            petals.clear();
            Rng r(0xB1055041u);
            int n = static_cast<int>(Clampf(h->W * h->H / 17000.f * cfg.density, 35.f, 150.f));
            petals.reserve(static_cast<size_t>(n));
            for (int i = 0; i < n; i++)
            {
                Petal p;
                p.x = r.Next() * h->W;
                p.y = r.Next() * h->H;
                p.vx = 18.f + r.Next() * 34.f;
                p.vy = 20.f + r.Next() * 30.f;
                p.depth = 0.40f + r.Next() * 0.60f;
                p.sz = (4.0f + r.Next() * 5.0f) * p.depth;
                p.rot = r.Next() * 6.283f;
                p.spin = (r.Next() - 0.5f) * 3.2f;
                p.ph = r.Next() * 6.283f;
                p.tone = i % 3;
                petals.push_back(p);
            }
        }

        // Özyinelemeli kiraz dalı + çiçek öbekleri (yalnızca fırınlama sırasında 1 kez çizilir)
        void DrawBranch(const AetherHostApi* sh, float x, float y, float ang, float len, float w, int depth, Rng& r,
                        std::vector<D2D1_POINT_2F>& blossomPts) const
        {
            if (depth <= 0 || len < 10.f) return;
            float cx = x + cosf(ang + (r.Next() - 0.5f) * 0.25f) * len * 0.5f;
            float cy = y + sinf(ang + (r.Next() - 0.5f) * 0.25f) * len * 0.5f;
            float ex = x + cosf(ang) * len;
            float ey = y + sinf(ang) * len;

            sh->solid->SetColor(CF(Hex(0x090512), 1.f));
            sh->rt->DrawLine(Point2F(x, y), Point2F(cx, cy), sh->solid, w, sh->roundCap);
            sh->rt->DrawLine(Point2F(cx, cy), Point2F(ex, ey), sh->solid, w * 0.85f, sh->roundCap);

            if (depth <= 3) blossomPts.push_back(Point2F(ex, ey));
            if (depth == 1) return;

            int kids = (depth >= 4) ? 2 : (r.Next() < 0.72f ? 2 : 1);
            for (int i = 0; i < kids; i++)
            {
                float spread = (i == 0 ? -1.f : 1.f) * (0.28f + r.Next() * 0.34f);
                DrawBranch(sh, ex, ey, ang + spread, len * (0.68f + r.Next() * 0.14f), w * 0.66f, depth - 1, r, blossomPts);
            }
            if (depth >= 3 && r.Next() < 0.45f)
                DrawBranch(sh, cx, cy, ang + (r.Next() < 0.5f ? -0.58f : 0.55f), len * 0.55f, w * 0.58f, depth - 2, r, blossomPts);
        }

        void BakeBg(const AetherHostApi* h)
        {
            float hy = h->H * 0.78f;
            if (!stars.staticStars.geo) stars.Build(h, 150, hy * 0.78f, 0x5A1C0Au);

            auto drawBg = [&](const AetherHostApi* sh) {
                AetherColor3 cTop = Hex(cfg.colSkyTop);
                AetherColor3 cBot = Hex(cfg.colSkyBot);
                AetherColor3 cMid = Lerp(cTop, cBot, 0.55f);
                auto* sky = LinBrush(sh, 0, 0, 0, hy, { { 0.f, CF(cTop, 1.f) }, { 0.56f, CF(cMid, 1.f) }, { 1.f, CF(cBot, 1.f) } });
                if (sky) { sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, hy + 1.f), sky); sky->Release(); }

                stars.Draw(sh, 0.0, 0.f, 1);

                // Dolunay
                float moonX = sh->W * 0.28f, moonY = sh->H * 0.30f, mr = fminf(sh->W, sh->H) * 0.085f;
                auto* mg = Radial(sh, Hex(cfg.colPetal), 0.28f);
                FillGlow(sh, mg, moonX, moonY, mr * 3.8f, mr * 3.8f);
                SafeRelease(mg);
                sh->solid->SetColor(CF(Hex(cfg.colMoon), 0.96f));
                sh->rt->FillEllipse(D2D1::Ellipse(Point2F(moonX, moonY), mr, mr), sh->solid);

                // Uzak dağ silüeti
                Shape ridge;
                BuildRidge(sh, ridge, nullptr, hy, sh->H * 0.14f, 0x5A11A0u, false, 1.f);
                sh->solid->SetColor(CF(Lerp(cBot, { 0.04f, 0.02f, 0.08f }, 0.65f), 0.92f));
                DrawShape(sh, ridge, sh->solid, D2D1::Matrix3x2F::Identity());
                ridge.ReleaseAll();

                // Sakin göl yüzeyi
                auto* wat = LinBrush(sh, 0, hy, 0, sh->H, { { 0.f, CF(Lerp(cBot, { 0.06f, 0.03f, 0.12f }, 0.55f), 1.f) }, { 1.f, CF(Hex(0x06040e), 1.f) } });
                if (wat) { sh->rt->FillRectangle(D2D1::RectF(0, hy, sh->W, sh->H), wat); wat->Release(); }

                // Soldan sarkan fraktal kiraz dalı + çiçek öbekleri
                Rng brng(0xC43211u);
                std::vector<D2D1_POINT_2F> blPts;
                DrawBranch(sh, -20.f, sh->H * 0.26f, -0.08f, sh->W * 0.17f, sh->H * 0.024f, 5, brng, blPts);
                DrawBranch(sh, -10.f, sh->H * 0.14f, 0.16f, sh->W * 0.13f, sh->H * 0.017f, 4, brng, blPts);

                AetherColor3 cP = Hex(cfg.colPetal);
                float blScale = Clampf(sh->H / 1080.f, 0.35f, 2.0f);
                for (const auto& bp : blPts)
                {
                    int cl = 3 + static_cast<int>(brng.Next() * 4.f);
                    for (int c = 0; c < cl; c++)
                    {
                        float ox = (brng.Next() - 0.5f) * 34.f * blScale;
                        float oy = (brng.Next() - 0.5f) * 24.f * blScale;
                        float rr = (6.f + brng.Next() * 10.f) * blScale;
                        AetherColor3 pc = (c % 2 == 0) ? Lighten(cP, 0.25f) : cP;
                        sh->solid->SetColor(CF(pc, 0.42f + brng.Next() * 0.36f));
                        sh->rt->FillEllipse(D2D1::Ellipse(Point2F(bp.x + ox, bp.y + oy), rr, rr * 0.78f), sh->solid);
                    }
                }
            };
            bgBaked.Bake(h, drawBg);
        }
    };

    void* PlgCreate(const AetherHostApi* h) { auto* s = new SakuraInst(); bool d = false, c = false; s->ReadSettings(h, d, c); return s; }
    void PlgDestroy(void* inst) { auto* s = static_cast<SakuraInst*>(inst); if (s) { s->ReleaseAll(); delete s; } }
    void PlgOnEnter(void* inst, const AetherHostApi* h) { auto* s = static_cast<SakuraInst*>(inst); bool d = false, c = false; s->ReadSettings(h, d, c); if (d) s->petals.clear(); if (c) s->ReleaseDevice(); }
    void PlgOnExit(void* inst) { static_cast<SakuraInst*>(inst)->ReleaseAll(); }
    void PlgOnResize(void* inst, const AetherHostApi*) { static_cast<SakuraInst*>(inst)->ReleaseAll(); }
    void PlgOnDeviceLost(void* inst) { auto* s = static_cast<SakuraInst*>(inst); s->ReleaseDevice(); s->stars.ReleaseRealization(); }
    void PlgOnConfigReload(void* inst, const AetherHostApi* h) { auto* s = static_cast<SakuraInst*>(inst); bool d = false, c = false; s->ReadSettings(h, d, c); if (d) s->InitPetals(h); if (c) s->ReleaseDevice(); }

    void PlgUpdate(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<SakuraInst*>(inst);
        if (s->petals.empty() || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f) s->InitPetals(h);
        float dt = fs->dt * s->cfg.speed;
        float windX = (30.f + sinf(static_cast<float>(fs->t) * 0.45f) * 22.f) * s->cfg.wind +
                      (fs->mAct > 0.f ? (fs->mx / h->W - 0.5f) * 140.f * fs->mAct : 0.f);

        for (auto& p : s->petals)
        {
            p.x += (p.vx + windX * p.depth) * dt;
            p.y += (p.vy + sinf(static_cast<float>(fs->t) * 1.8f + p.ph) * 14.f) * dt;
            p.rot += p.spin * dt;
            if (p.x > h->W + 25.f) p.x = -25.f; else if (p.x < -25.f) p.x = h->W + 25.f;
            if (p.y > h->H + 20.f) { p.y = -18.f; p.x = s->rng.Next() * h->W; }
        }
    }

    void PlgWarmUp(void* inst, const AetherHostApi* h, double t)
    {
        AetherFrameState fs = {}; fs.dt = 0.04f;
        for (int i = 0; i < 20; i++) { fs.t = t + i * 0.04; PlgUpdate(inst, h, &fs); }
    }

    void PlgDraw(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<SakuraInst*>(inst);
        if (s->petals.empty() || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f) s->InitPetals(h);
        if (!s->moonGlow) s->moonGlow = Radial(h, Hex(s->cfg.colPetal), 0.25f);
        s->BakeBg(h);
        if (!s->bgBaked.Draw(h)) h->rt->Clear(CF(Hex(s->cfg.colSkyTop), 1.f));

        float hy = h->H * 0.78f;
        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        float moonX = h->W * 0.28f, moonY = h->H * 0.30f, mr = fminf(h->W, h->H) * 0.085f;
        if (bassF > 0.02f && s->moonGlow)
        {
            s->moonGlow->SetOpacity(fminf(1.f, bassF * 0.9f));
            FillGlow(h, s->moonGlow, moonX, moonY, mr * (3.0f + bassF * 1.4f), mr * (3.0f + bassF * 1.4f));
            s->moonGlow->SetOpacity(1.f);
        }

        // Kırpışan yıldızlar
        s->stars.Draw(h, fs->t, 0.f, 2);

        // Gölde ay yansıması dalgaları
        AetherColor3 cM = Hex(s->cfg.colMoon);
        float scY = Clampf(h->H / 1080.f, 0.35f, 2.0f);
        for (int i = 0; i < 16; i++)
        {
            float k = i / 15.f;
            float ry = hy + (10.f * scY) + k * (h->H - hy - 18.f * scY);
            float rw = mr * (1.25f - k * 0.72f) + sinf(static_cast<float>(fs->t) * 1.9f + i * 1.2f) * (10.f + k * 14.f) * scY;
            h->solid->SetColor(CF(cM, (0.28f - k * 0.22f) * (1.f + bassF * 0.3f)));
            h->rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(moonX - rw, ry, moonX + rw, ry + fmaxf(1.2f, 3.2f * scY)), 1.5f, 1.5f), h->solid);
        }

        // 3B dönme hissiyle süzülen kiraz yaprakları
        AetherColor3 cP = Hex(s->cfg.colPetal);
        AetherColor3 tones[3] = { cP, Lighten(cP, 0.30f), Lerp(cP, Hex(0xff6b9e), 0.45f) };
        for (const auto& p : s->petals)
        {
            float flip = 0.28f + 0.72f * fabsf(cosf(static_cast<float>(fs->t) * 2.1f + p.ph));
            auto m = D2D1::Matrix3x2F::Scale(1.f, flip) * D2D1::Matrix3x2F::Rotation(p.rot * 57.29578f) *
                     D2D1::Matrix3x2F::Translation(p.x, p.y);
            h->rt->SetTransform(m);
            h->solid->SetColor(CF(tones[p.tone], 0.55f + 0.42f * p.depth));
            h->rt->FillEllipse(D2D1::Ellipse(Point2F(0, 0), p.sz, p.sz * 0.56f), h->solid);
        }
        h->rt->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    const AetherSceneDesc kDesc = {
        AETHER_PLUGIN_API_VERSION, sizeof(AetherSceneDesc),
        L"sakura", L"Gece Sakurası", AETHER_SCENE_NONE,
        PlgCreate, PlgDestroy, PlgOnEnter, PlgOnExit, PlgOnResize,
        PlgOnDeviceLost, nullptr, PlgOnConfigReload, PlgUpdate, PlgDraw, PlgWarmUp
    };
}

AETHER_PLUGIN_EXPORT const AetherSceneDesc* AetherGetScene(uint32_t hostApiVersion)
{
    return (hostApiVersion == AETHER_PLUGIN_API_VERSION) ? &kDesc : nullptr;
}
