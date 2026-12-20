// AetherMesh Eklentisi: Ses Tutulması (Lüks Minimal OLED Eclipse — Sakin & Tarz Sürüm)
// Astrolab yörünge halkaları, elmas-yüzük güneş parlaması ve 28 bant simetrik ses halkası.

#include "sdk/aether_plugin_helpers.h"
#include <cmath>
#include <vector>

using namespace AetherSdk;

namespace
{
    struct Dust { float ang, dist, spd, r, ph; };

    struct Settings
    {
        float speed = 0.45f;
        float size = 1.0f;
        float bassReact = 1.0f;
        uint32_t colBg = 0x03050a;
        uint32_t col1 = 0x62e8ff;
        uint32_t col2 = 0x9b72ff;
    };

    struct EclipseInst
    {
        Settings cfg;
        BakedLayer bgBaked;
        ID2D1RadialGradientBrush* corona1 = nullptr;
        ID2D1RadialGradientBrush* corona2 = nullptr;
        ID2D1RadialGradientBrush* gleam = nullptr;
        ID2D1LinearGradientBrush* ringGrad = nullptr;
        std::vector<Dust> dust;
        float peak[28] = {};
        float builtW = 0.f, builtH = 0.f;

        void ReadSettings(const AetherHostApi* h, bool& sDirty, bool& cDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 0.45f), 0.1f, 3.0f);
            next.size = Clampf(h->GetFloat(h->configCtx, "size", 1.0f), 0.5f, 1.5f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 1.0f), 0.0f, 3.0f);
            next.colBg = h->GetHex(h->configCtx, "color_bg", 0x03050a);
            next.col1 = h->GetHex(h->configCtx, "color_1", 0x62e8ff);
            next.col2 = h->GetHex(h->configCtx, "color_2", 0x9b72ff);
            sDirty = fabsf(next.size - cfg.size) > 0.01f;
            cDirty = (next.colBg != cfg.colBg) || (next.col1 != cfg.col1) || (next.col2 != cfg.col2);
            cfg = next;
        }

        void ReleaseDevice()
        {
            bgBaked.Release();
            SafeRelease(corona1); SafeRelease(corona2); SafeRelease(gleam); SafeRelease(ringGrad);
        }

        void ReleaseAll() { ReleaseDevice(); dust.clear(); builtW = builtH = 0.f; }

        void InitDust(const AetherHostApi* h)
        {
            builtW = h->W; builtH = h->H;
            dust.clear();
            Rng r(0xEC1195E1u);
            float baseR = fminf(h->W, h->H) * 0.21f * cfg.size;
            for (int i = 0; i < 130; i++)
            {
                dust.push_back({
                    r.Next() * 6.283f,
                    baseR * (1.28f + r.Next() * 2.25f),
                    (r.Next() < 0.5f ? -1.f : 1.f) * (0.04f + r.Next() * 0.14f),
                    0.6f + r.Next() * r.Next() * 1.9f,
                    r.Next() * 6.283f
                });
            }
        }

        void EnsureBrushes(const AetherHostApi* h)
        {
            if (corona1 && corona2 && gleam && ringGrad) return;
            ReleaseDevice();
            AetherColor3 c1 = Hex(cfg.col1), c2 = Hex(cfg.col2);
            corona1 = RadialStops(h, {
                { 0.00f, CF(Lighten(c1, 0.35f), 0.38f) },
                { 0.38f, CF(c1, 0.18f) },
                { 0.72f, CF(c2, 0.05f) },
                { 1.00f, CF(c2, 0.00f) }
            });
            corona2 = RadialStops(h, {
                { 0.00f, CF(c2, 0.22f) },
                { 0.55f, CF(c2, 0.07f) },
                { 1.00f, CF(Hex(cfg.colBg), 0.00f) }
            });
            gleam = RadialStops(h, {
                { 0.00f, CF(Hex(0xffffff), 0.92f) },
                { 0.22f, CF(Lighten(c1, 0.5f), 0.42f) },
                { 1.00f, CF(c1, 0.00f) }
            });
            ringGrad = LinBrush(h, -220.f, -220.f, 220.f, 220.f, {
                { 0.0f, CF(Lighten(c1, 0.5f), 1.f) },
                { 0.5f, CF(c1, 0.85f) },
                { 1.0f, CF(c2, 0.95f) }
            });
        }

        void BakeBg(const AetherHostApi* h)
        {
            auto drawBg = [&](const AetherHostApi* sh) {
                AetherColor3 cBg = Hex(cfg.colBg);
                auto* rg = RadialStops(sh, {
                    { 0.00f, CF(Lerp(cBg, Hex(cfg.col2), 0.10f), 1.f) },
                    { 0.55f, CF(Lerp(cBg, Hex(cfg.col1), 0.03f), 1.f) },
                    { 1.00f, CF(cBg, 1.f) }
                });
                if (rg)
                {
                    rg->SetCenter(Point2F(sh->W * 0.46f, sh->H * 0.52f));
                    rg->SetRadiusX(sh->W * 0.65f); rg->SetRadiusY(sh->H * 0.78f);
                    sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, sh->H), rg);
                    rg->Release();
                }
                else sh->rt->Clear(CF(cBg, 1.f));
            };
            bgBaked.Bake(h, drawBg);
        }
    };

    void* PlgCreate(const AetherHostApi* h) { auto* s = new EclipseInst(); bool sd = false, cd = false; s->ReadSettings(h, sd, cd); return s; }
    void PlgDestroy(void* inst) { auto* s = static_cast<EclipseInst*>(inst); if (s) { s->ReleaseAll(); delete s; } }
    void PlgOnEnter(void* inst, const AetherHostApi* h) { auto* s = static_cast<EclipseInst*>(inst); bool sd = false, cd = false; s->ReadSettings(h, sd, cd); if (sd) s->dust.clear(); if (cd) s->ReleaseDevice(); }
    void PlgOnExit(void* inst) { static_cast<EclipseInst*>(inst)->ReleaseAll(); }
    void PlgOnResize(void* inst, const AetherHostApi*) { static_cast<EclipseInst*>(inst)->ReleaseAll(); }
    void PlgOnDeviceLost(void* inst) { static_cast<EclipseInst*>(inst)->ReleaseDevice(); }
    void PlgOnConfigReload(void* inst, const AetherHostApi* h) { auto* s = static_cast<EclipseInst*>(inst); bool sd = false, cd = false; s->ReadSettings(h, sd, cd); if (sd) s->InitDust(h); if (cd) s->ReleaseDevice(); }

    void PlgUpdate(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<EclipseInst*>(inst);
        if (s->dust.empty() || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f) s->InitDust(h);
        float mul = s->cfg.speed * (1.f + static_cast<float>(fs->bass) * s->cfg.bassReact * 1.1f);
        for (auto& d : s->dust) d.ang += d.spd * fs->dt * mul;

        for (int i = 0; i < 28; i++)
        {
            float live = (fs->bands && i < fs->bandCount) ? fs->bands[i] * static_cast<float>(fs->musicVis) : 0.f;
            float idle = 0.06f + 0.045f * sinf(static_cast<float>(fs->t) * s->cfg.speed * 1.6f + i * 0.42f);
            float v = fmaxf(idle, live);
            if (v > s->peak[i]) s->peak[i] = v;
            else s->peak[i] += (v - s->peak[i]) * fminf(1.f, fs->dt * 2.2f);
        }
    }

    void PlgDraw(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<EclipseInst*>(inst);
        if (s->dust.empty() || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f) s->InitDust(h);
        s->EnsureBrushes(h);
        s->BakeBg(h);
        if (!s->bgBaked.Draw(h)) h->rt->Clear(CF(Hex(s->cfg.colBg), 1.f));

        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        float px = fs->mAct * (fs->mx - h->W * 0.5f) / h->W;
        float py = fs->mAct * (fs->my - h->H * 0.5f) / h->H;
        float cx = h->W * 0.46f + px * 22.f;
        float cy = h->H * 0.52f + py * 16.f;
        float R = fminf(h->W, h->H) * 0.21f * s->cfg.size * (1.f + bassF * 0.05f);
        float ft = static_cast<float>(fs->t) * s->cfg.speed;

        if (s->corona2) { s->corona2->SetOpacity(fminf(1.f, 0.85f + bassF * 0.35f)); FillGlow(h, s->corona2, cx, cy, R * 3.4f, R * 3.1f); }
        if (s->corona1) { s->corona1->SetOpacity(fminf(1.f, 0.90f + bassF * 0.35f)); FillGlow(h, s->corona1, cx, cy, R * 1.92f, R * 1.92f); }

        AetherColor3 c1 = Hex(s->cfg.col1), c2 = Hex(s->cfg.col2);

        // Minimal astrolab yörünge halkaları (yavaşça döner)
        h->solid->SetColor(CF(c1, 0.14f));
        h->rt->DrawEllipse(D2D1::Ellipse(Point2F(cx, cy), R * 1.44f, R * 1.44f), h->solid, 0.9f);
        h->solid->SetColor(CF(c2, 0.10f));
        h->rt->DrawEllipse(D2D1::Ellipse(Point2F(cx, cy), R * 1.88f, R * 1.88f), h->solid, 0.8f);
        for (int k = 0; k < 12; k++)
        {
            float a = k * 0.5235988f + ft * 0.08f;
            float r0 = R * 1.84f, r1 = R * (k % 3 == 0 ? 1.98f : 1.92f);
            h->solid->SetColor(CF(c1, k % 3 == 0 ? 0.28f : 0.14f));
            h->rt->DrawLine(Point2F(cx + cosf(a) * r0, cy + sinf(a) * r0),
                            Point2F(cx + cosf(a) * r1, cy + sinf(a) * r1), h->solid, 1.0f);
        }

        // Yörünge yıldız tozu
        for (const auto& d : s->dust)
        {
            float dx = cx + cosf(d.ang) * d.dist;
            float dy = cy + sinf(d.ang) * d.dist * 0.88f;
            float a = 0.18f + 0.65f * (0.5f + 0.5f * sinf(ft * 1.2f + d.ph));
            h->solid->SetColor(CF(Lerp(c1, c2, 0.35f), a));
            h->rt->FillEllipse(D2D1::Ellipse(Point2F(dx, dy), d.r, d.r), h->solid);
        }

        // 56 simetrik radyal ses çubuğu + ince süzülen zirve noktaları
        constexpr int kBars = 56;
        for (int i = 0; i < kBars; i++)
        {
            float ang = (i / static_cast<float>(kBars)) * 6.2831853f - 1.5707963f;
            int bi = (i < 28) ? i : (55 - i);
            float live = (fs->bands && bi < fs->bandCount) ? fs->bands[bi] * static_cast<float>(fs->musicVis) : 0.f;
            float idle = 0.06f + 0.045f * sinf(ft * 1.6f + bi * 0.42f);
            float v = fmaxf(idle, live);
            float len = 7.f + v * R * 0.60f;
            float pLen = 7.f + s->peak[bi] * R * 0.60f + 5.f;
            float ca = cosf(ang), sa = sinf(ang);
            AetherColor3 bc = Lerp(c1, c2, bi / 27.f);

            h->solid->SetColor(CF(bc, 0.46f + 0.52f * v));
            h->rt->DrawLine(Point2F(cx + ca * (R + 6.f), cy + sa * (R + 6.f)),
                            Point2F(cx + ca * (R + 6.f + len), cy + sa * (R + 6.f + len)),
                            h->solid, 2.4f, h->roundCap);
            h->solid->SetColor(CF(Lighten(bc, 0.55f), 0.72f));
            h->rt->FillEllipse(D2D1::Ellipse(Point2F(cx + ca * (R + 6.f + pLen), cy + sa * (R + 6.f + pLen)), 1.35f, 1.35f), h->solid);
        }

        // Karanlık tutulma çekirdeği + parlak taç kenarı
        h->solid->SetColor(CF(Hex(s->cfg.colBg), 1.f));
        h->rt->FillEllipse(D2D1::Ellipse(Point2F(cx, cy), R, R), h->solid);
        if (s->ringGrad)
        {
            s->ringGrad->SetTransform(D2D1::Matrix3x2F::Rotation(ft * 10.f) * D2D1::Matrix3x2F::Translation(cx, cy));
            h->rt->DrawEllipse(D2D1::Ellipse(Point2F(cx, cy), R, R), s->ringGrad, 2.2f + bassF * 1.4f);
        }
        h->solid->SetColor(CF(Lighten(c1, 0.78f), 0.80f));
        h->rt->DrawEllipse(D2D1::Ellipse(Point2F(cx, cy), R - 0.8f, R - 0.8f), h->solid, 0.9f);

        // Yavaşça dolaşan zarif "elmas yüzük" tutulma parlaması
        if (s->gleam)
        {
            float ga = -0.82f + sinf(ft * 0.22f) * 0.28f;
            float gx = cx + cosf(ga) * R, gy = cy + sinf(ga) * R;
            s->gleam->SetOpacity(fminf(1.f, 0.82f + bassF * 0.28f));
            FillGlow(h, s->gleam, gx, gy, R * 0.36f, R * 0.36f);
            s->gleam->SetOpacity(1.f);
        }
    }

    const AetherSceneDesc kDesc = {
        AETHER_PLUGIN_API_VERSION, sizeof(AetherSceneDesc),
        L"eclipse", L"Ses Tutulması", AETHER_SCENE_NONE,
        PlgCreate, PlgDestroy, PlgOnEnter, PlgOnExit, PlgOnResize,
        PlgOnDeviceLost, nullptr, PlgOnConfigReload, PlgUpdate, PlgDraw, nullptr
    };
}

AETHER_PLUGIN_EXPORT const AetherSceneDesc* AetherGetScene(uint32_t hostApiVersion)
{
    return (hostApiVersion == AETHER_PLUGIN_API_VERSION) ? &kDesc : nullptr;
}
