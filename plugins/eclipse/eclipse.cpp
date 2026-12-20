// AetherMesh Eklentisi: Ses Tutulması (Minimal OLED Audio Eclipse)
// En hafif sahnelerden biri: 28 bantlı simetrik WASAPI görselleştirici + yörünge yıldız tozu.

#include "sdk/aether_plugin_helpers.h"
#include <cmath>
#include <vector>

using namespace AetherSdk;

namespace
{
    struct Dust { float ang, dist, spd, r, ph; };

    struct Settings
    {
        float speed = 1.0f;
        float size = 1.0f;
        float bassReact = 1.0f;
        uint32_t colBg = 0x04050a;
        uint32_t col1 = 0x5ce8ff;
        uint32_t col2 = 0x8b6bff;
    };

    struct EclipseInst
    {
        Settings cfg;
        ID2D1RadialGradientBrush* glow1 = nullptr;
        ID2D1RadialGradientBrush* glow2 = nullptr;
        ID2D1LinearGradientBrush* ringGrad = nullptr;
        std::vector<Dust> dust;
        float builtW = 0.f, builtH = 0.f;

        void ReadSettings(const AetherHostApi* h, bool& sDirty, bool& cDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 1.0f), 0.1f, 3.0f);
            next.size = Clampf(h->GetFloat(h->configCtx, "size", 1.0f), 0.5f, 1.5f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 1.0f), 0.0f, 3.0f);
            next.colBg = h->GetHex(h->configCtx, "color_bg", 0x04050a);
            next.col1 = h->GetHex(h->configCtx, "color_1", 0x5ce8ff);
            next.col2 = h->GetHex(h->configCtx, "color_2", 0x8b6bff);
            sDirty = fabsf(next.size - cfg.size) > 0.01f;
            cDirty = (next.colBg != cfg.colBg) || (next.col1 != cfg.col1) || (next.col2 != cfg.col2);
            cfg = next;
        }

        void ReleaseDevice() { SafeRelease(glow1); SafeRelease(glow2); SafeRelease(ringGrad); }
        void ReleaseAll() { ReleaseDevice(); dust.clear(); builtW = builtH = 0.f; }

        void InitDust(const AetherHostApi* h)
        {
            builtW = h->W; builtH = h->H;
            dust.clear();
            Rng r(0xEC1195E1u);
            float baseR = fminf(h->W, h->H) * 0.21f * cfg.size;
            for (int i = 0; i < 110; i++)
            {
                dust.push_back({
                    r.Next() * 6.283f,
                    baseR * (1.28f + r.Next() * 2.1f),
                    (r.Next() < 0.5f ? -1.f : 1.f) * (0.05f + r.Next() * 0.18f),
                    0.8f + r.Next() * 1.8f,
                    r.Next() * 6.283f
                });
            }
        }

        void EnsureBrushes(const AetherHostApi* h)
        {
            if (glow1 && glow2 && ringGrad) return;
            ReleaseDevice();
            AetherColor3 c1 = Hex(cfg.col1), c2 = Hex(cfg.col2);
            glow1 = Radial(h, c1, 0.30f);
            glow2 = Radial(h, c2, 0.20f);
            ringGrad = LinBrush(h, -200.f, -200.f, 200.f, 200.f, { { 0.f, CF(c1, 1.f) }, { 1.f, CF(c2, 1.f) } });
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
        float mul = s->cfg.speed * (1.f + static_cast<float>(fs->bass) * s->cfg.bassReact * 1.4f);
        for (auto& d : s->dust) d.ang += d.spd * fs->dt * mul;
    }

    void PlgDraw(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<EclipseInst*>(inst);
        if (s->dust.empty() || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f) s->InitDust(h);
        s->EnsureBrushes(h);

        h->rt->Clear(CF(Hex(s->cfg.colBg), 1.f));

        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        float px = fs->mAct * (fs->mx - h->W * 0.5f) / h->W;
        float py = fs->mAct * (fs->my - h->H * 0.5f) / h->H;
        float cx = h->W * 0.46f + px * 26.f;
        float cy = h->H * 0.52f + py * 18.f;
        float R = fminf(h->W, h->H) * 0.205f * s->cfg.size * (1.f + bassF * 0.06f);
        float ft = static_cast<float>(fs->t) * s->cfg.speed;

        if (s->glow2) { s->glow2->SetOpacity(fminf(1.f, 0.72f + bassF * 0.4f)); FillGlow(h, s->glow2, cx, cy, R * 3.1f, R * 2.9f); }
        if (s->glow1) { s->glow1->SetOpacity(fminf(1.f, 0.85f + bassF * 0.45f)); FillGlow(h, s->glow1, cx, cy, R * 1.9f, R * 1.9f); }

        AetherColor3 c1 = Hex(s->cfg.col1), c2 = Hex(s->cfg.col2);
        // Yörünge yıldız tozu
        for (const auto& d : s->dust)
        {
            float dx = cx + cosf(d.ang) * d.dist;
            float dy = cy + sinf(d.ang) * d.dist * 0.86f;
            float a = 0.20f + 0.65f * (0.5f + 0.5f * sinf(ft * 1.7f + d.ph));
            h->solid->SetColor(CF(Lerp(c1, c2, 0.35f), a));
            h->rt->FillEllipse(D2D1::Ellipse(Point2F(dx, dy), d.r, d.r), h->solid);
        }

        // İnce dış yörünge halkaları
        h->solid->SetColor(CF(c1, 0.14f));
        h->rt->DrawEllipse(D2D1::Ellipse(Point2F(cx, cy), R * 1.48f, R * 1.48f), h->solid, 1.0f);
        h->solid->SetColor(CF(c2, 0.10f));
        h->rt->DrawEllipse(D2D1::Ellipse(Point2F(cx, cy), R * 1.85f, R * 1.85f), h->solid, 0.9f);

        // 56 simetrik radyal ses çubuğu (28 WASAPI bandı aynalanmış)
        constexpr int kBars = 56;
        for (int i = 0; i < kBars; i++)
        {
            float ang = (i / static_cast<float>(kBars)) * 6.2831853f - 1.5707963f;
            int bi = (i < 28) ? i : (55 - i);
            float live = (fs->bands && bi < fs->bandCount) ? fs->bands[bi] * static_cast<float>(fs->musicVis) : 0.f;
            float idle = 0.08f + 0.06f * sinf(ft * 2.1f + i * 0.35f) + 0.03f * cosf(ft * 1.3f - i * 0.2f);
            float v = fmaxf(idle, live);
            float len = 8.f + v * R * 0.62f;

            float x0 = cx + cosf(ang) * (R + 6.f), y0 = cy + sinf(ang) * (R + 6.f);
            float x1 = cx + cosf(ang) * (R + 6.f + len), y1 = cy + sinf(ang) * (R + 6.f + len);
            h->solid->SetColor(CF(Lerp(c1, c2, bi / 27.f), 0.42f + 0.56f * v));
            h->rt->DrawLine(Point2F(x0, y0), Point2F(x1, y1), h->solid, 3.2f, h->roundCap);
        }

        // Karanlık tutulma çekirdeği + parlak taç kenarı
        h->solid->SetColor(CF(Hex(s->cfg.colBg), 1.f));
        h->rt->FillEllipse(D2D1::Ellipse(Point2F(cx, cy), R, R), h->solid);
        if (s->ringGrad)
        {
            s->ringGrad->SetTransform(D2D1::Matrix3x2F::Translation(cx, cy));
            h->rt->DrawEllipse(D2D1::Ellipse(Point2F(cx, cy), R, R), s->ringGrad, 2.4f + bassF * 1.4f);
        }
        h->solid->SetColor(CF(Lighten(c1, 0.72f), 0.85f));
        h->rt->DrawEllipse(D2D1::Ellipse(Point2F(cx, cy), R - 1.f, R - 1.f), h->solid, 1.0f);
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
