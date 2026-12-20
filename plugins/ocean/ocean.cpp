// AetherMesh Eklentisi: Derin Okyanus (Biyolüminesans)
// Sıfır PushLayer, önbellekli derin su gradyanı, yarı saydam denizanaları ve yükselen planktonlar.

#include "sdk/aether_plugin_helpers.h"
#include <cmath>
#include <vector>

using namespace AetherSdk;

namespace
{
    struct Plankton { float x, y, vx, vy, r, ph, sp; int tone; };
    struct Jelly { float x, y, scale, ph, driftSpd, bobAmp; int tone; };

    struct Settings
    {
        float speed = 1.0f;
        float density = 1.0f;
        float bassReact = 1.0f;
        uint32_t colTop = 0x052842;
        uint32_t colBot = 0x010610;
        uint32_t colJelly1 = 0x38f2ff;
        uint32_t colJelly2 = 0xc084fc;
    };

    struct OceanInst
    {
        Settings cfg;
        Rng rng{ 0x0CE4A101u };
        BakedLayer bgBaked;
        ID2D1LinearGradientBrush* rayBrush = nullptr;
        ID2D1RadialGradientBrush* jGlow[2] = {};
        ID2D1RadialGradientBrush* pGlow[2] = {};
        std::vector<Plankton> plankton;
        std::vector<Jelly> jellies;
        float builtW = 0.f, builtH = 0.f;

        void ReadSettings(const AetherHostApi* h, bool& dDirty, bool& cDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 1.0f), 0.1f, 3.0f);
            next.density = Clampf(h->GetFloat(h->configCtx, "density", 1.0f), 0.4f, 2.2f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 1.0f), 0.0f, 3.0f);
            next.colTop = h->GetHex(h->configCtx, "color_top", 0x052842);
            next.colBot = h->GetHex(h->configCtx, "color_bot", 0x010610);
            next.colJelly1 = h->GetHex(h->configCtx, "color_jelly_1", 0x38f2ff);
            next.colJelly2 = h->GetHex(h->configCtx, "color_jelly_2", 0xc084fc);
            dDirty = fabsf(next.density - cfg.density) > 0.01f;
            cDirty = (next.colTop != cfg.colTop) || (next.colBot != cfg.colBot) ||
                     (next.colJelly1 != cfg.colJelly1) || (next.colJelly2 != cfg.colJelly2);
            cfg = next;
        }

        void ReleaseDevice()
        {
            bgBaked.Release();
            SafeRelease(rayBrush);
            SafeRelease(jGlow[0]); SafeRelease(jGlow[1]);
            SafeRelease(pGlow[0]); SafeRelease(pGlow[1]);
        }

        void ReleaseAll()
        {
            ReleaseDevice();
            plankton.clear();
            jellies.clear();
            builtW = builtH = 0.f;
        }

        void InitWorld(const AetherHostApi* h)
        {
            builtW = h->W; builtH = h->H;
            plankton.clear();
            jellies.clear();

            Rng r(0x0C3A45E1u);
            int np = static_cast<int>(Clampf(h->W * h->H / 12000.f * cfg.density, 55.f, 180.f));
            plankton.reserve(static_cast<size_t>(np));
            for (int i = 0; i < np; i++)
            {
                Plankton p;
                p.x = r.Next() * h->W;
                p.y = r.Next() * h->H;
                p.vx = (r.Next() - 0.5f) * 14.f;
                p.vy = -10.f - r.Next() * 20.f;
                p.r = 1.0f + r.Next() * r.Next() * 2.8f;
                p.ph = r.Next() * 6.2831853f;
                p.sp = 0.8f + r.Next() * 2.2f;
                p.tone = r.Next() < 0.68f ? 0 : 1;
                plankton.push_back(p);
            }

            // 5 farklı derinlikte denizanası
            const float xs[5] = { 0.22f, 0.44f, 0.66f, 0.34f, 0.78f };
            const float ys[5] = { 0.46f, 0.64f, 0.40f, 0.30f, 0.68f };
            const float ss[5] = { 1.15f, 0.88f, 0.72f, 0.54f, 0.62f };
            const int ts[5]   = { 0, 1, 0, 1, 0 };
            for (int i = 0; i < 5; i++)
            {
                jellies.push_back({ h->W * xs[i], h->H * ys[i], ss[i] * (h->H / 900.f),
                                    r.Next() * 6.283f, 0.22f + r.Next() * 0.22f, 16.f + r.Next() * 16.f, ts[i] });
            }
        }

        void EnsureBrushes(const AetherHostApi* h)
        {
            if (rayBrush && jGlow[0] && pGlow[0]) return;
            ReleaseDevice();
            AetherColor3 c1 = Hex(cfg.colJelly1);
            AetherColor3 c2 = Hex(cfg.colJelly2);
            rayBrush = LinBrush(h, 0, 0, 0, h->H * 0.90f, {
                { 0.00f, CF(Lighten(c1, 0.35f), 0.14f) },
                { 0.45f, CF(c1, 0.06f) },
                { 1.00f, CF(Hex(cfg.colTop), 0.00f) }
            });
            jGlow[0] = Radial(h, c1, 0.32f);
            jGlow[1] = Radial(h, c2, 0.30f);
            pGlow[0] = Radial(h, c1, 0.48f);
            pGlow[1] = Radial(h, c2, 0.44f);
        }

        void BakeBg(const AetherHostApi* h)
        {
            auto drawBg = [&](const AetherHostApi* sh) {
                AetherColor3 cMid = Lerp(Hex(cfg.colTop), Hex(cfg.colBot), 0.58f);
                auto* bg = LinBrush(sh, 0, 0, 0, sh->H, {
                    { 0.00f, CF(Hex(cfg.colTop), 1.f) },
                    { 0.48f, CF(cMid, 1.f) },
                    { 1.00f, CF(Hex(cfg.colBot), 1.f) }
                });
                if (bg) { sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, sh->H), bg); bg->Release(); }

                // Yüzey parıltısı ve derinlik atmosferi
                auto* surf = Radial(sh, Lighten(Hex(cfg.colJelly1), 0.2f), 0.16f);
                FillGlow(sh, surf, sh->W * 0.48f, -sh->H * 0.05f, sh->W * 0.62f, sh->H * 0.34f);
                SafeRelease(surf);

                auto* abyss = Radial(sh, Hex(cfg.colJelly2), 0.08f);
                FillGlow(sh, abyss, sh->W * 0.72f, sh->H * 0.76f, sh->W * 0.45f, sh->H * 0.36f);
                SafeRelease(abyss);
            };
            bgBaked.Bake(h, drawBg);
        }

        void DrawJellyfish(const AetherHostApi* h, const Jelly& j, const AetherFrameState* fs, float bassF)
        {
            float ft = static_cast<float>(fs->t) * cfg.speed;
            float par = fs->mAct * j.scale * 16.f;
            float jx = j.x + sinf(ft * j.driftSpd + j.ph) * 28.f + (fs->mx - h->W * 0.5f) / h->W * par;
            float jy = j.y + sinf(ft * 0.85f + j.ph) * j.bobAmp - (fs->my - h->H * 0.5f) / h->H * par * 0.5f;
            float breath = 0.89f + 0.11f * sinf(ft * 1.9f + j.ph) + bassF * 0.10f;
            float R = 48.f * j.scale * breath;
            float domeH = R * 0.68f;
            AetherColor3 col = j.tone ? Hex(cfg.colJelly2) : Hex(cfg.colJelly1);

            // Yumuşak biyolüminesans hale
            if (jGlow[j.tone])
            {
                jGlow[j.tone]->SetOpacity(fminf(1.f, 0.78f + bassF * 0.35f));
                FillGlow(h, jGlow[j.tone], jx, jy + R * 0.15f, R * 2.5f, R * 2.2f);
                jGlow[j.tone]->SetOpacity(1.f);
            }

            // İnce akan dokunaçlar (Bezier yerine hafif 5 segmentli eğri)
            for (int k = -3; k <= 3; k++)
            {
                float off = k * R * 0.22f;
                float px = jx + off, py = jy + R * 0.08f;
                float tAlpha = (k == 0 || k == -1 || k == 1) ? 0.52f : 0.32f;
                float tLen = (26.f + (3 - abs(k)) * 8.f) * j.scale;
                h->solid->SetColor(CF(Lighten(col, 0.25f), tAlpha));
                for (int s = 1; s <= 5; s++)
                {
                    float nx = jx + off + sinf(ft * 2.1f + j.ph + s * 0.85f + k * 0.7f) * (6.f + s * 4.5f) * j.scale;
                    float ny = jy + R * 0.08f + s * tLen * 0.62f;
                    h->rt->DrawLine(Point2F(px, py), Point2F(nx, ny), h->solid, fmaxf(0.7f, (1.8f - s * 0.2f) * j.scale), h->roundCap);
                    px = nx; py = ny;
                }
            }

            // Şemsiye gövdesi (katmanlı yarı saydam kubbe)
            ID2D1GeometrySink* sink = nullptr;
            ID2D1PathGeometry* dome = NewPath(h, &sink);
            if (dome)
            {
                sink->BeginFigure(Point2F(jx - R, jy + R * 0.06f), D2D1_FIGURE_BEGIN_FILLED);
                sink->AddBezier(D2D1::BezierSegment(
                    Point2F(jx - R * 1.04f, jy - domeH * 1.08f),
                    Point2F(jx + R * 1.04f, jy - domeH * 1.08f),
                    Point2F(jx + R, jy + R * 0.06f)));
                // Hafif dalgalı alt etek
                sink->AddBezier(D2D1::BezierSegment(
                    Point2F(jx + R * 0.45f, jy + R * 0.24f),
                    Point2F(jx - R * 0.45f, jy + R * 0.24f),
                    Point2F(jx - R, jy + R * 0.06f)));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->Close(); sink->Release();

                h->solid->SetColor(CF(col, 0.24f + bassF * 0.10f));
                h->rt->FillGeometry(dome, h->solid);
                h->solid->SetColor(CF(Lighten(col, 0.45f), 0.72f));
                h->rt->DrawGeometry(dome, h->solid, fmaxf(1.0f, 1.8f * j.scale));
                dome->Release();
            }

            // İç parlayan çekirdek
            if (jGlow[j.tone])
            {
                jGlow[j.tone]->SetOpacity(0.65f);
                FillGlow(h, jGlow[j.tone], jx, jy - domeH * 0.22f, R * 0.56f, domeH * 0.42f);
                jGlow[j.tone]->SetOpacity(1.f);
            }
        }
    };

    void* PlgCreate(const AetherHostApi* h) { auto* s = new OceanInst(); bool d = false, c = false; s->ReadSettings(h, d, c); return s; }
    void PlgDestroy(void* inst) { auto* s = static_cast<OceanInst*>(inst); if (s) { s->ReleaseAll(); delete s; } }
    void PlgOnEnter(void* inst, const AetherHostApi* h) { auto* s = static_cast<OceanInst*>(inst); bool d = false, c = false; s->ReadSettings(h, d, c); if (d) s->plankton.clear(); if (c) s->ReleaseDevice(); }
    void PlgOnExit(void* inst) { static_cast<OceanInst*>(inst)->ReleaseAll(); }
    void PlgOnResize(void* inst, const AetherHostApi*) { static_cast<OceanInst*>(inst)->ReleaseAll(); }
    void PlgOnDeviceLost(void* inst) { static_cast<OceanInst*>(inst)->ReleaseDevice(); }
    void PlgOnConfigReload(void* inst, const AetherHostApi* h) { auto* s = static_cast<OceanInst*>(inst); bool d = false, c = false; s->ReadSettings(h, d, c); if (d) s->InitWorld(h); if (c) s->ReleaseDevice(); }

    void PlgUpdate(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<OceanInst*>(inst);
        if (s->plankton.empty() || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f) s->InitWorld(h);
        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        float dt = fs->dt * s->cfg.speed;

        for (auto& p : s->plankton)
        {
            if (fs->mAct > 0.f)
            {
                float dx = p.x - fs->mx, dy = p.y - fs->my, d2 = dx * dx + dy * dy;
                if (d2 < 180.f * 180.f && d2 > 1.f)
                {
                    float d = sqrtf(d2), f = (1.f - d / 180.f) * fs->mAct;
                    p.vx += (dx / d * 48.f - dy / d * 24.f) * f * fs->dt;
                    p.vy += (dy / d * 48.f + dx / d * 24.f) * f * fs->dt;
                }
            }
            p.vx *= 0.98f;
            p.vy += (-16.f - p.vy) * fminf(1.f, fs->dt * 0.8f);
            p.x += (p.vx + sinf(static_cast<float>(fs->t) * 0.8f + p.ph) * 8.f) * dt;
            p.y += p.vy * dt * (1.f + bassF * 0.7f);
            if (p.y < -15.f) { p.y = h->H + 15.f; p.x = s->rng.Next() * h->W; }
            if (p.x < -15.f) p.x = h->W + 15.f; else if (p.x > h->W + 15.f) p.x = -15.f;
        }
    }

    void PlgWarmUp(void* inst, const AetherHostApi* h, double t)
    {
        AetherFrameState fs = {}; fs.dt = 0.04f;
        for (int i = 0; i < 20; i++) { fs.t = t + i * 0.04; PlgUpdate(inst, h, &fs); }
    }

    void PlgDraw(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<OceanInst*>(inst);
        if (s->plankton.empty() || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f) s->InitWorld(h);
        s->EnsureBrushes(h);
        s->BakeBg(h);
        if (!s->bgBaked.Draw(h)) h->rt->Clear(CF(Hex(s->cfg.colBot), 1.f));

        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        float ft = static_cast<float>(fs->t) * s->cfg.speed;

        // Yüzeyden süzülen kostik ışık hüzmeleri
        if (s->rayBrush)
        {
            s->rayBrush->SetOpacity(fminf(1.f, 0.85f + bassF * 0.4f));
            for (int i = 0; i < 6; i++)
            {
                float rx = h->W * (0.08f + i * 0.165f) + sinf(ft * 0.25f + i * 1.4f) * 55.f;
                float rw = 70.f + (i % 3) * 45.f;
                ID2D1GeometrySink* sink = nullptr;
                ID2D1PathGeometry* ray = NewPath(h, &sink);
                if (!ray) continue;
                sink->BeginFigure(Point2F(rx - rw * 0.35f, -10.f), D2D1_FIGURE_BEGIN_FILLED);
                sink->AddLine(Point2F(rx + rw * 0.35f, -10.f));
                sink->AddLine(Point2F(rx + rw * 1.8f + 90.f, h->H * 0.90f));
                sink->AddLine(Point2F(rx - rw * 0.4f + 90.f, h->H * 0.90f));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->Close(); sink->Release();
                h->rt->FillGeometry(ray, s->rayBrush);
                ray->Release();
            }
            s->rayBrush->SetOpacity(1.f);
        }

        // Denizanaları
        for (const auto& j : s->jellies)
            s->DrawJellyfish(h, j, fs, bassF);

        // Yükselen biyolüminesans planktonlar
        AetherColor3 c1 = Lighten(Hex(s->cfg.colJelly1), 0.45f);
        AetherColor3 c2 = Lighten(Hex(s->cfg.colJelly2), 0.45f);
        for (const auto& p : s->plankton)
        {
            float pulse = 0.25f + 0.75f * (0.5f + 0.5f * sinf(ft * p.sp + p.ph));
            if (p.r > 2.2f && s->pGlow[p.tone])
            {
                s->pGlow[p.tone]->SetOpacity(pulse * 0.55f);
                FillGlow(h, s->pGlow[p.tone], p.x, p.y, p.r * 5.f, p.r * 5.f);
            }
            h->solid->SetColor(CF(p.tone ? c2 : c1, pulse * (0.85f + bassF * 0.2f)));
            h->rt->FillEllipse(D2D1::Ellipse(Point2F(p.x, p.y), p.r, p.r), h->solid);
        }
        if (s->pGlow[0]) s->pGlow[0]->SetOpacity(1.f);
        if (s->pGlow[1]) s->pGlow[1]->SetOpacity(1.f);
    }

    const AetherSceneDesc kDesc = {
        AETHER_PLUGIN_API_VERSION, sizeof(AetherSceneDesc),
        L"ocean", L"Derin Okyanus", AETHER_SCENE_NONE,
        PlgCreate, PlgDestroy, PlgOnEnter, PlgOnExit, PlgOnResize,
        PlgOnDeviceLost, nullptr, PlgOnConfigReload, PlgUpdate, PlgDraw, PlgWarmUp
    };
}

AETHER_PLUGIN_EXPORT const AetherSceneDesc* AetherGetScene(uint32_t hostApiVersion)
{
    return (hostApiVersion == AETHER_PLUGIN_API_VERSION) ? &kDesc : nullptr;
}
