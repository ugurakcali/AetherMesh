// AetherMesh Eklentisi: Derin Okyanus (Biyolüminesans — Sinematik & Sakin Sürüm)
// Yumuşak hacimsel ışık perdeleri, katmanlı yarı saydam denizanaları ve dingin derin deniz atmosferi.

#include "sdk/aether_plugin_helpers.h"
#include <cmath>
#include <vector>

using namespace AetherSdk;

namespace
{
    struct Mote { float x, y, vx, vy, r, ph, sp, depth; int tone; };
    struct Jelly { float x, y, scale, ph, driftSpd, bobAmp, tilt; int tone; };

    struct Settings
    {
        float speed = 0.55f;
        float density = 1.0f;
        float bassReact = 0.85f;
        uint32_t colTop = 0x06243b;
        uint32_t colBot = 0x01040a;
        uint32_t colJelly1 = 0x52e8ff;
        uint32_t colJelly2 = 0xb388ff;
    };

    struct OceanInst
    {
        Settings cfg;
        Rng rng{ 0x0CE4A101u };
        BakedLayer bgBaked;
        ID2D1RadialGradientBrush* jGlow[2] = {};
        ID2D1RadialGradientBrush* jCore[2] = {};
        ID2D1RadialGradientBrush* pGlow[2] = {};
        ID2D1RadialGradientBrush* rayGlow = nullptr;
        std::vector<Mote> motes;
        std::vector<Jelly> jellies;
        float builtW = 0.f, builtH = 0.f;

        void ReadSettings(const AetherHostApi* h, bool& dDirty, bool& cDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 0.55f), 0.1f, 3.0f);
            next.density = Clampf(h->GetFloat(h->configCtx, "density", 1.0f), 0.4f, 2.2f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 0.85f), 0.0f, 3.0f);
            next.colTop = h->GetHex(h->configCtx, "color_top", 0x06243b);
            next.colBot = h->GetHex(h->configCtx, "color_bot", 0x01040a);
            next.colJelly1 = h->GetHex(h->configCtx, "color_jelly_1", 0x52e8ff);
            next.colJelly2 = h->GetHex(h->configCtx, "color_jelly_2", 0xb388ff);
            dDirty = fabsf(next.density - cfg.density) > 0.01f;
            cDirty = (next.colTop != cfg.colTop) || (next.colBot != cfg.colBot) ||
                     (next.colJelly1 != cfg.colJelly1) || (next.colJelly2 != cfg.colJelly2);
            cfg = next;
        }

        void ReleaseDevice()
        {
            bgBaked.Release();
            SafeRelease(rayGlow);
            for (int i = 0; i < 2; i++) { SafeRelease(jGlow[i]); SafeRelease(jCore[i]); SafeRelease(pGlow[i]); }
        }

        void ReleaseAll()
        {
            ReleaseDevice();
            motes.clear();
            jellies.clear();
            builtW = builtH = 0.f;
        }

        void InitWorld(const AetherHostApi* h)
        {
            builtW = h->W; builtH = h->H;
            motes.clear();
            jellies.clear();

            Rng r(0x0C3A45E1u);
            int np = static_cast<int>(Clampf(h->W * h->H / 10000.f * cfg.density, 65.f, 190.f));
            motes.reserve(static_cast<size_t>(np));
            for (int i = 0; i < np; i++)
            {
                Mote p;
                p.x = r.Next() * h->W;
                p.y = r.Next() * h->H;
                p.depth = 0.25f + 0.75f * r.Next();
                p.vx = (r.Next() - 0.5f) * 6.f * p.depth;
                p.vy = (-5.f - r.Next() * 11.f) * p.depth;
                p.r = (0.7f + r.Next() * r.Next() * 2.6f) * p.depth;
                p.ph = r.Next() * 6.2831853f;
                p.sp = 0.45f + r.Next() * 1.15f;
                p.tone = r.Next() < 0.72f ? 0 : 1;
                motes.push_back(p);
            }

            // Dengeli derinlikte 4 zarif denizanası (kalabalık yok, estetik boşluk!)
            float baseS = fminf(h->W, h->H) / 760.f;
            jellies.push_back({ h->W * 0.24f, h->H * 0.50f, 1.25f * baseS, 0.3f, 0.14f, 14.f * baseS, -0.09f, 0 });
            jellies.push_back({ h->W * 0.58f, h->H * 0.62f, 0.90f * baseS, 2.2f, 0.11f, 11.f * baseS,  0.11f, 1 });
            jellies.push_back({ h->W * 0.42f, h->H * 0.30f, 0.56f * baseS, 4.1f, 0.09f,  8.f * baseS, -0.05f, 0 });
            jellies.push_back({ h->W * 0.78f, h->H * 0.38f, 0.48f * baseS, 5.4f, 0.10f,  7.f * baseS,  0.07f, 1 });
        }

        void EnsureBrushes(const AetherHostApi* h)
        {
            if (rayGlow && jGlow[0] && jCore[0] && pGlow[0]) return;
            ReleaseDevice();
            AetherColor3 c1 = Hex(cfg.colJelly1);
            AetherColor3 c2 = Hex(cfg.colJelly2);

            // Kenarları tamamen eriyen hacimsel radyal ışık hüzmesi (sert dikdörtgen kenarı YOK!)
            rayGlow = RadialStops(h, {
                { 0.00f, CF(Lighten(c1, 0.55f), 0.14f) },
                { 0.36f, CF(c1, 0.065f) },
                { 0.72f, CF(Hex(cfg.colTop), 0.018f) },
                { 1.00f, CF(Hex(cfg.colBot), 0.000f) }
            });
            jGlow[0] = RadialStops(h, {
                { 0.00f, CF(Lighten(c1, 0.4f), 0.30f) },
                { 0.42f, CF(c1, 0.10f) },
                { 1.00f, CF(c1, 0.00f) }
            });
            jGlow[1] = RadialStops(h, {
                { 0.00f, CF(Lighten(c2, 0.4f), 0.28f) },
                { 0.42f, CF(c2, 0.09f) },
                { 1.00f, CF(c2, 0.00f) }
            });
            jCore[0] = RadialStops(h, {
                { 0.00f, CF(Lighten(c1, 0.72f), 0.82f) },
                { 0.45f, CF(c1, 0.42f) },
                { 1.00f, CF(c1, 0.00f) }
            });
            jCore[1] = RadialStops(h, {
                { 0.00f, CF(Lighten(c2, 0.72f), 0.78f) },
                { 0.45f, CF(c2, 0.40f) },
                { 1.00f, CF(c2, 0.00f) }
            });
            pGlow[0] = Radial(h, c1, 0.42f);
            pGlow[1] = Radial(h, c2, 0.38f);
        }

        void BakeBg(const AetherHostApi* h)
        {
            auto drawBg = [&](const AetherHostApi* sh) {
                AetherColor3 cTop = Hex(cfg.colTop), cBot = Hex(cfg.colBot);
                auto* bg = LinBrush(sh, 0, 0, 0, sh->H, {
                    { 0.00f, CF(cTop, 1.f) },
                    { 0.35f, CF(Lerp(cTop, cBot, 0.42f), 1.f) },
                    { 0.78f, CF(Lerp(cTop, cBot, 0.84f), 1.f) },
                    { 1.00f, CF(cBot, 1.f) }
                });
                if (bg) { sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, sh->H), bg); bg->Release(); }

                // Yüzeyden süzülen geniş yumuşak ışık havuzu
                auto* s1 = RadialStops(sh, {
                    { 0.0f, CF(Lighten(Hex(cfg.colJelly1), 0.35f), 0.22f) },
                    { 0.5f, CF(Hex(cfg.colTop), 0.08f) },
                    { 1.0f, CF(cBot, 0.f) }
                });
                FillGlow(sh, s1, sh->W * 0.42f, -sh->H * 0.06f, sh->W * 0.56f, sh->H * 0.42f);
                SafeRelease(s1);

                auto* s2 = Radial(sh, Hex(cfg.colJelly2), 0.075f);
                FillGlow(sh, s2, sh->W * 0.78f, sh->H * 0.74f, sh->W * 0.48f, sh->H * 0.38f);
                SafeRelease(s2);

                // Derinlik vinyeti
                auto* vs = Stops(sh, { 0, 0, 0 }, 0.f, { 0, 0, 0 }, 0.46f, 0.40f, 1.f);
                if (vs)
                {
                    ID2D1RadialGradientBrush* vg = nullptr;
                    if (SUCCEEDED(sh->rt->CreateRadialGradientBrush(
                            D2D1::RadialGradientBrushProperties(Point2F(sh->W * 0.5f, sh->H * 0.45f), Point2F(0, 0), sh->W * 0.72f, sh->H * 0.78f),
                            vs, &vg)))
                    {
                        sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, sh->H), vg);
                        vg->Release();
                    }
                    vs->Release();
                }
            };
            bgBaked.Bake(h, drawBg);
        }

        void DrawJellyfish(const AetherHostApi* h, const Jelly& j, const AetherFrameState* fs, float bassF)
        {
            float ft = static_cast<float>(fs->t) * cfg.speed;
            float par = fs->mAct * j.scale * 14.f;
            float jx = j.x + sinf(ft * j.driftSpd + j.ph) * 24.f + (fs->mx - h->W * 0.5f) / h->W * par;
            float jy = j.y + sinf(ft * 0.58f + j.ph) * j.bobAmp - (fs->my - h->H * 0.5f) / h->H * par * 0.5f;
            float breath = 0.90f + 0.10f * sinf(ft * 1.15f + j.ph) + bassF * 0.08f;
            float tiltDeg = (j.tilt + sinf(ft * 0.4f + j.ph) * 0.05f) * 57.29578f;
            float R = 52.f * j.scale * breath;
            float domeH = R * 0.74f;
            float depthAlpha = Clampf(0.42f + j.scale * 0.48f, 0.35f, 1.0f);
            AetherColor3 col = j.tone ? Hex(cfg.colJelly2) : Hex(cfg.colJelly1);

            auto xf = D2D1::Matrix3x2F::Rotation(tiltDeg) * D2D1::Matrix3x2F::Translation(jx, jy);
            h->rt->SetTransform(xf);

            // Geniş yumuşak biyolüminesans hale
            if (jGlow[j.tone])
            {
                jGlow[j.tone]->SetOpacity(depthAlpha * fminf(1.f, 0.85f + bassF * 0.3f));
                FillGlow(h, jGlow[j.tone], 0.f, R * 0.25f, R * 2.9f, R * 2.6f);
            }

            // İnce, ipeksi dalgalı dokunaçlar (12 katmanlı segment ile tam pürüzsüz eğri!)
            for (int k = -4; k <= 4; k++)
            {
                float off = k * R * 0.17f;
                float tLen = (20.f + (4 - abs(k)) * 7.f) * j.scale;
                bool isOral = (abs(k) <= 1);
                float baseA = (isOral ? 0.34f : 0.22f) * depthAlpha;
                float px = off, py = R * 0.06f;

                for (int s = 1; s <= 12; s++)
                {
                    float u = s / 12.f;
                    float sway = sinf(ft * 1.1f + j.ph + u * 3.8f + k * 0.65f) * (3.f + u * 20.f) * j.scale;
                    float nx = off * (1.f - u * 0.22f) + sway;
                    float ny = R * 0.06f + u * tLen * 3.6f;
                    float w = fmaxf(0.55f, (isOral ? 3.2f : 1.4f) * (1.f - u * 0.78f) * j.scale);
                    h->solid->SetColor(CF(Lighten(col, (1.f - u) * 0.38f), baseA * (1.f - u * 0.88f)));
                    h->rt->DrawLine(Point2F(px, py), Point2F(nx, ny), h->solid, w, h->roundCap);
                    px = nx; py = ny;
                }
            }

            // Dış yumuşak kubbe + iç parlak organ parıltısı (çizgisiz, ışıldayan cam görünümü)
            ID2D1GeometrySink* sink = nullptr;
            ID2D1PathGeometry* dome = NewPath(h, &sink);
            if (dome)
            {
                sink->BeginFigure(Point2F(-R, R * 0.08f), D2D1_FIGURE_BEGIN_FILLED);
                sink->AddBezier(D2D1::BezierSegment(
                    Point2F(-R * 1.06f, -domeH * 1.16f),
                    Point2F( R * 1.06f, -domeH * 1.16f),
                    Point2F( R, R * 0.08f)));
                sink->AddBezier(D2D1::BezierSegment(
                    Point2F( R * 0.50f, R * 0.22f),
                    Point2F(-R * 0.50f, R * 0.22f),
                    Point2F(-R, R * 0.08f)));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->Close(); sink->Release();

                h->solid->SetColor(CF(col, 0.16f * depthAlpha));
                h->rt->FillGeometry(dome, h->solid);
                if (jCore[j.tone])
                {
                    jCore[j.tone]->SetOpacity(depthAlpha * (0.85f + bassF * 0.25f));
                    FillGlow(h, jCore[j.tone], 0.f, -domeH * 0.22f, R * 0.82f, domeH * 0.62f);
                }
                // Yumuşak üst parıltı yayı
                h->solid->SetColor(CF(Lighten(col, 0.62f), 0.42f * depthAlpha));
                h->rt->DrawGeometry(dome, h->solid, fmaxf(0.8f, 1.35f * j.scale));
                dome->Release();
            }

            // İnce iç kaburga çizgileri
            h->solid->SetColor(CF(Lighten(col, 0.55f), 0.18f * depthAlpha));
            for (int r = -2; r <= 2; r++)
            {
                float bx = r * R * 0.28f;
                h->rt->DrawLine(Point2F(bx * 0.25f, -domeH * 0.82f), Point2F(bx, R * 0.06f), h->solid, 0.85f * j.scale);
            }

            h->rt->SetTransform(D2D1::Matrix3x2F::Identity());
        }
    };

    void* PlgCreate(const AetherHostApi* h) { auto* s = new OceanInst(); bool d = false, c = false; s->ReadSettings(h, d, c); return s; }
    void PlgDestroy(void* inst) { auto* s = static_cast<OceanInst*>(inst); if (s) { s->ReleaseAll(); delete s; } }
    void PlgOnEnter(void* inst, const AetherHostApi* h) { auto* s = static_cast<OceanInst*>(inst); bool d = false, c = false; s->ReadSettings(h, d, c); if (d) s->motes.clear(); if (c) s->ReleaseDevice(); }
    void PlgOnExit(void* inst) { static_cast<OceanInst*>(inst)->ReleaseAll(); }
    void PlgOnResize(void* inst, const AetherHostApi*) { static_cast<OceanInst*>(inst)->ReleaseAll(); }
    void PlgOnDeviceLost(void* inst) { static_cast<OceanInst*>(inst)->ReleaseDevice(); }
    void PlgOnConfigReload(void* inst, const AetherHostApi* h) { auto* s = static_cast<OceanInst*>(inst); bool d = false, c = false; s->ReadSettings(h, d, c); if (d) s->InitWorld(h); if (c) s->ReleaseDevice(); }

    void PlgUpdate(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<OceanInst*>(inst);
        if (s->motes.empty() || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f) s->InitWorld(h);
        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        float dt = fs->dt * s->cfg.speed;

        for (auto& p : s->motes)
        {
            if (fs->mAct > 0.f)
            {
                float dx = p.x - fs->mx, dy = p.y - fs->my, d2 = dx * dx + dy * dy;
                if (d2 < 170.f * 170.f && d2 > 1.f)
                {
                    float d = sqrtf(d2), f = (1.f - d / 170.f) * fs->mAct;
                    p.vx += (dx / d * 24.f - dy / d * 14.f) * f * fs->dt;
                    p.vy += (dy / d * 24.f + dx / d * 14.f) * f * fs->dt;
                }
            }
            p.vx *= 0.985f;
            p.vy += (-9.f * p.depth - p.vy) * fminf(1.f, fs->dt * 0.6f);
            p.x += (p.vx + sinf(static_cast<float>(fs->t) * 0.45f + p.ph) * 5.f) * dt;
            p.y += p.vy * dt * (1.f + bassF * 0.45f);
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
        if (s->motes.empty() || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f) s->InitWorld(h);
        s->EnsureBrushes(h);
        s->BakeBg(h);
        if (!s->bgBaked.Draw(h)) h->rt->Clear(CF(Hex(s->cfg.colBot), 1.f));

        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        float ft = static_cast<float>(fs->t) * s->cfg.speed;

        // Kenarları tamamen yumuşak hacimsel ışık hüzmeleri (döndürülmüş uzun radyal parıltı)
        if (s->rayGlow)
        {
            for (int i = 0; i < 6; i++)
            {
                float x = h->W * (0.10f + i * 0.16f) + sinf(ft * 0.15f + i * 1.4f) * 44.f;
                float rx = h->W * (0.075f + (i % 3) * 0.025f);
                float ry = h->H * (0.78f + (i % 2) * 0.16f);
                float a = (0.58f + 0.42f * sinf(ft * 0.24f + i * 1.9f)) * (1.f + bassF * 0.25f);
                auto m = D2D1::Matrix3x2F::Rotation(-15.f + (i - 2.5f) * 1.4f) * D2D1::Matrix3x2F::Translation(x, -h->H * 0.04f);
                h->rt->SetTransform(m);
                s->rayGlow->SetOpacity(fminf(1.f, a));
                FillGlow(h, s->rayGlow, 0.f, ry * 0.35f, rx, ry);
            }
            s->rayGlow->SetOpacity(1.f);
            h->rt->SetTransform(D2D1::Matrix3x2F::Identity());
        }

        // Uzak denizanaları önce, yakın olanlar sonra
        for (int i = static_cast<int>(s->jellies.size()) - 1; i >= 0; i--)
            s->DrawJellyfish(h, s->jellies[static_cast<size_t>(i)], fs, bassF);

        // Yumuşak derin deniz planktonları / bokeh
        AetherColor3 c1 = Lighten(Hex(s->cfg.colJelly1), 0.50f);
        AetherColor3 c2 = Lighten(Hex(s->cfg.colJelly2), 0.50f);
        for (const auto& p : s->motes)
        {
            float pulse = 0.22f + 0.78f * (0.5f + 0.5f * sinf(ft * p.sp + p.ph));
            if (p.r > 1.3f && s->pGlow[p.tone])
            {
                s->pGlow[p.tone]->SetOpacity(pulse * 0.45f * p.depth);
                FillGlow(h, s->pGlow[p.tone], p.x, p.y, p.r * 5.5f, p.r * 5.5f);
            }
            h->solid->SetColor(CF(p.tone ? c2 : c1, pulse * 0.75f * p.depth));
            h->rt->FillEllipse(D2D1::Ellipse(Point2F(p.x, p.y), p.r * 0.85f, p.r * 0.85f), h->solid);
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
