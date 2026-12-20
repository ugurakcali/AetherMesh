// AetherMesh Eklentisi: Gece Sakurası (Zen Esintisi — Sinematik & Keskin HiDPI Sürüm)
// 5 yapraklı kiraz çiçekleri, organik incelen dallar, gölgeli dolunay ve yumuşak su yansıması.

#include "sdk/aether_sky_helpers.h"
#include <cmath>
#include <vector>

using namespace AetherSdk;

namespace
{
    struct Petal { float x, y, vx, vy, sz, rot, spin, ph, depth; int tone; };

    struct Settings
    {
        float speed = 0.48f;
        float density = 1.0f;
        float wind = 0.75f;
        float bassReact = 0.75f;
        uint32_t colSkyTop = 0x070b1d;
        uint32_t colSkyBot = 0x381d46;
        uint32_t colPetal = 0xffa8cb;
        uint32_t colMoon = 0xfff3f7;
    };

    struct SakuraInst
    {
        Settings cfg;
        Rng rng{ 0x5A1C0A11u };
        Starfield stars;
        BakedLayer bgBaked;
        ID2D1RadialGradientBrush* moonGlow = nullptr;
        ID2D1PathGeometry* petalGeo = nullptr;
        float builtW = 0.f, builtH = 0.f;
        std::vector<Petal> petals;

        void ReadSettings(const AetherHostApi* h, bool& dDirty, bool& cDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 0.48f), 0.1f, 3.0f);
            next.density = Clampf(h->GetFloat(h->configCtx, "density", 1.0f), 0.4f, 2.5f);
            next.wind = Clampf(h->GetFloat(h->configCtx, "wind", 0.75f), -2.0f, 3.0f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 0.75f), 0.0f, 3.0f);
            next.colSkyTop = h->GetHex(h->configCtx, "color_sky_top", 0x070b1d);
            next.colSkyBot = h->GetHex(h->configCtx, "color_sky_bot", 0x381d46);
            next.colPetal = h->GetHex(h->configCtx, "color_petal", 0xffa8cb);
            next.colMoon = h->GetHex(h->configCtx, "color_moon", 0xfff3f7);
            dDirty = fabsf(next.density - cfg.density) > 0.01f;
            cDirty = (next.colSkyTop != cfg.colSkyTop) || (next.colSkyBot != cfg.colSkyBot) ||
                     (next.colPetal != cfg.colPetal) || (next.colMoon != cfg.colMoon);
            cfg = next;
        }

        void ReleaseDevice() { bgBaked.Release(); SafeRelease(moonGlow); }
        void ReleaseAll() { ReleaseDevice(); stars.ReleaseAll(); SafeRelease(petalGeo); petals.clear(); builtW = builtH = 0.f; }

        void EnsurePetalGeo(const AetherHostApi* h)
        {
            if (petalGeo) return;
            ID2D1GeometrySink* s = nullptr;
            ID2D1PathGeometry* g = NewPath(h, &s);
            if (!g) return;
            // Gerçekçi çentikli kiraz çiçeği yaprağı silüeti
            s->BeginFigure(Point2F(-1.0f, 0.f), D2D1_FIGURE_BEGIN_FILLED);
            s->AddBezier(D2D1::BezierSegment(Point2F(-0.5f, -0.68f), Point2F(0.45f, -0.62f), Point2F(1.0f, -0.18f)));
            s->AddLine(Point2F(0.76f, 0.f)); // zarif uç çentiği
            s->AddLine(Point2F(1.0f, 0.18f));
            s->AddBezier(D2D1::BezierSegment(Point2F(0.45f, 0.62f), Point2F(-0.5f, 0.68f), Point2F(-1.0f, 0.f)));
            s->EndFigure(D2D1_FIGURE_END_CLOSED);
            s->Close(); s->Release();
            petalGeo = g;
        }

        void InitPetals(const AetherHostApi* h)
        {
            builtW = h->W; builtH = h->H;
            petals.clear();
            Rng r(0xB1055041u);
            int n = static_cast<int>(Clampf(h->W * h->H / 16000.f * cfg.density, 32.f, 120.f));
            petals.reserve(static_cast<size_t>(n));
            for (int i = 0; i < n; i++)
            {
                Petal p;
                p.x = r.Next() * h->W;
                p.y = r.Next() * h->H;
                p.vx = 14.f + r.Next() * 26.f;
                p.vy = 16.f + r.Next() * 24.f;
                p.depth = 0.40f + r.Next() * 0.60f;
                p.sz = (4.2f + r.Next() * 5.2f) * p.depth * Clampf(h->H / 900.f, 0.55f, 1.5f);
                p.rot = r.Next() * 6.283f;
                p.spin = (r.Next() - 0.5f) * 1.8f;
                p.ph = r.Next() * 6.283f;
                p.tone = i % 3;
                petals.push_back(p);
            }
        }

        // Organik eğri + uçlara doğru incelen kiraz dalı
        void DrawBranch(const AetherHostApi* sh, float x, float y, float ang, float len, float w, int depth, Rng& r,
                        std::vector<D2D1_POINT_2F>& blPts) const
        {
            if (depth <= 0 || len < 8.f) return;
            float bend = (r.Next() - 0.5f) * 0.34f;
            float ex = x + cosf(ang) * len;
            float ey = y + sinf(ang) * len;
            float mx = (x + ex) * 0.5f + cosf(ang + 1.57f) * len * bend * 0.45f;
            float my = (y + ey) * 0.5f + sinf(ang + 1.57f) * len * bend * 0.45f;

            sh->solid->SetColor(CF(Hex(0x0b0614), 1.f));
            for (int s = 0; s < 6; s++)
            {
                float t0 = s / 6.f, t1 = (s + 1) / 6.f;
                float u0 = 1.f - t0, u1 = 1.f - t1;
                float x0 = u0 * u0 * x + 2 * u0 * t0 * mx + t0 * t0 * ex;
                float y0 = u0 * u0 * y + 2 * u0 * t0 * my + t0 * t0 * ey;
                float x1 = u1 * u1 * x + 2 * u1 * t1 * mx + t1 * t1 * ex;
                float y1 = u1 * u1 * y + 2 * u1 * t1 * my + t1 * t1 * ey;
                float sw = w * (1.f - t0 * 0.28f);
                sh->rt->DrawLine(Point2F(x0, y0), Point2F(x1, y1), sh->solid, sw, sh->roundCap);
            }

            if (depth <= 3) blPts.push_back(Point2F(ex, ey));
            if (depth == 1) return;

            int kids = (depth >= 4) ? 2 : (r.Next() < 0.72f ? 2 : 1);
            for (int i = 0; i < kids; i++)
            {
                float spread = (i == 0 ? -1.f : 1.f) * (0.24f + r.Next() * 0.36f);
                DrawBranch(sh, ex, ey, ang + spread, len * (0.67f + r.Next() * 0.14f), w * 0.64f, depth - 1, r, blPts);
            }
            if (depth >= 3 && r.Next() < 0.50f)
                DrawBranch(sh, mx, my, ang + (r.Next() < 0.5f ? -0.56f : 0.52f), len * 0.52f, w * 0.56f, depth - 2, r, blPts);
        }

        // Gerçek 5 yapraklı kiraz çiçeği
        void DrawFlower(const AetherHostApi* sh, float x, float y, float r, float rot, const AetherColor3& cBase, float alpha) const
        {
            for (int k = 0; k < 5; k++)
            {
                float a = rot + k * 1.256637f;
                float px = x + cosf(a) * r * 0.62f;
                float py = y + sinf(a) * r * 0.62f;
                auto m = D2D1::Matrix3x2F::Scale(r * 0.62f, r * 0.44f) *
                         D2D1::Matrix3x2F::Rotation(a * 57.29578f) *
                         D2D1::Matrix3x2F::Translation(px, py);
                sh->rt->SetTransform(m);
                sh->solid->SetColor(CF(cBase, alpha));
                sh->rt->FillEllipse(D2D1::Ellipse(Point2F(0, 0), 1.f, 1.f), sh->solid);
            }
            sh->rt->SetTransform(D2D1::Matrix3x2F::Identity());
            sh->solid->SetColor(CF(Hex(0xfff0f5), alpha * 0.85f));
            sh->rt->FillEllipse(D2D1::Ellipse(Point2F(x, y), r * 0.24f, r * 0.24f), sh->solid);
        }

        void BakeBg(const AetherHostApi* h)
        {
            float hy = h->H * 0.78f;
            float sc = Clampf(h->H / 1080.f, 0.35f, 2.0f);
            if (!stars.staticStars.geo) stars.Build(h, 190, hy * 0.80f, 0x5A1C0Au);

            auto drawBg = [&](const AetherHostApi* sh) {
                AetherColor3 cTop = Hex(cfg.colSkyTop), cBot = Hex(cfg.colSkyBot);
                AetherColor3 cMid = Lerp(cTop, cBot, 0.56f);
                AetherColor3 cHor = Lerp(cBot, Hex(cfg.colPetal), 0.14f);
                auto* sky = LinBrush(sh, 0, 0, 0, hy, {
                    { 0.00f, CF(cTop, 1.f) },
                    { 0.52f, CF(cMid, 1.f) },
                    { 0.86f, CF(cBot, 1.f) },
                    { 1.00f, CF(cHor, 1.f) }
                });
                if (sky) { sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, hy + 1.f), sky); sky->Release(); }

                stars.Draw(sh, 0.0, 0.f, 1);

                // Dolunay + yumuşak atmosfer halesi + hafif yüzey kraterleri
                float moonX = sh->W * 0.30f, moonY = sh->H * 0.31f, mr = fminf(sh->W, sh->H) * 0.088f;
                auto* mg = RadialStops(sh, {
                    { 0.00f, CF(Hex(cfg.colMoon), 0.40f) },
                    { 0.28f, CF(Hex(cfg.colPetal), 0.18f) },
                    { 0.65f, CF(cBot, 0.05f) },
                    { 1.00f, CF(cTop, 0.00f) }
                });
                FillGlow(sh, mg, moonX, moonY, mr * 4.4f, mr * 4.4f);
                SafeRelease(mg);

                auto* mDisc = RadialStops(sh, {
                    { 0.00f, CF(Hex(cfg.colMoon), 1.0f) },
                    { 0.82f, CF(Lerp(Hex(cfg.colMoon), Hex(cfg.colPetal), 0.12f), 0.98f) },
                    { 1.00f, CF(Lerp(Hex(cfg.colMoon), Hex(cfg.colPetal), 0.28f), 0.92f) }
                });
                FillGlow(sh, mDisc, moonX, moonY, mr, mr);
                SafeRelease(mDisc);

                // Çok silik ay gölgeleri
                sh->solid->SetColor(CF(Hex(0xcab6c8), 0.14f));
                sh->rt->FillEllipse(D2D1::Ellipse(Point2F(moonX - mr * 0.26f, moonY - mr * 0.14f), mr * 0.22f, mr * 0.16f), sh->solid);
                sh->rt->FillEllipse(D2D1::Ellipse(Point2F(moonX + mr * 0.18f, moonY + mr * 0.20f), mr * 0.18f, mr * 0.13f), sh->solid);
                sh->rt->FillEllipse(D2D1::Ellipse(Point2F(moonX + mr * 0.28f, moonY - mr * 0.28f), mr * 0.12f, mr * 0.10f), sh->solid);

                // 2 katmanlı sisli uzak dağ silüeti
                Shape r1, r2;
                BuildRidge(sh, r1, nullptr, hy, sh->H * 0.18f, 0x5A11A0u, false, 1.f);
                sh->solid->SetColor(CF(Lerp(cBot, cTop, 0.35f), 0.72f));
                DrawShape(sh, r1, sh->solid, D2D1::Matrix3x2F::Identity());
                r1.ReleaseAll();

                // Ufuk sisi
                auto* mist = LinBrush(sh, 0, hy - sh->H * 0.10f, 0, hy + 4.f, {
                    { 0.f, CF(Hex(cfg.colPetal), 0.00f) },
                    { 1.f, CF(Hex(cfg.colPetal), 0.10f) }
                });
                if (mist) { sh->rt->FillRectangle(D2D1::RectF(0, hy - sh->H * 0.10f, sh->W, hy + 4.f), mist); mist->Release(); }

                BuildRidge(sh, r2, nullptr, hy, sh->H * 0.09f, 0x7B22B0u, false, 1.f);
                sh->solid->SetColor(CF(Hex(0x110a1f), 0.96f));
                DrawShape(sh, r2, sh->solid, D2D1::Matrix3x2F::Identity());
                r2.ReleaseAll();

                // Sakin ayna göl yüzeyi
                auto* wat = LinBrush(sh, 0, hy, 0, sh->H, {
                    { 0.f, CF(Lerp(cBot, Hex(0x0b0618), 0.50f), 1.f) },
                    { 0.45f, CF(Hex(0x0b0718), 1.f) },
                    { 1.f, CF(Hex(0x04020a), 1.f) }
                });
                if (wat) { sh->rt->FillRectangle(D2D1::RectF(0, hy, sh->W, sh->H), wat); wat->Release(); }

                // Soldan sarkan zarif fraktal kiraz dalları
                Rng brng(0xC43211u);
                std::vector<D2D1_POINT_2F> blPts;
                DrawBranch(sh, -25.f, sh->H * 0.25f, -0.06f, sh->W * 0.18f, sh->H * 0.025f, 5, brng, blPts);
                DrawBranch(sh, -15.f, sh->H * 0.11f, 0.20f, sh->W * 0.13f, sh->H * 0.017f, 4, brng, blPts);

                // Önce yumuşak çiçek bulutu parıltısı, sonra net 5 yapraklı çiçekler
                AetherColor3 cP = Hex(cfg.colPetal);
                auto* bGlow = Radial(sh, cP, 0.18f);
                for (const auto& bp : blPts)
                    FillGlow(sh, bGlow, bp.x, bp.y, 34.f * sc, 26.f * sc);
                SafeRelease(bGlow);

                for (const auto& bp : blPts)
                {
                    int cl = 2 + static_cast<int>(brng.Next() * 3.f);
                    for (int c = 0; c < cl; c++)
                    {
                        float ox = (brng.Next() - 0.5f) * 34.f * sc;
                        float oy = (brng.Next() - 0.5f) * 26.f * sc;
                        float rr = (7.5f + brng.Next() * 6.5f) * sc;
                        AetherColor3 fc = (c == 0) ? Lighten(cP, 0.34f) : ((c == 1) ? cP : Lerp(cP, Hex(0xd85b92), 0.35f));
                        DrawFlower(sh, bp.x + ox, bp.y + oy, rr, brng.Next() * 6.28f, fc, 0.78f + brng.Next() * 0.20f);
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
    void PlgOnDeviceLost(void* inst) { auto* s = static_cast<SakuraInst*>(inst); s->ReleaseDevice(); s->stars.ReleaseRealization(); SafeRelease(s->petalGeo); }
    void PlgOnConfigReload(void* inst, const AetherHostApi* h) { auto* s = static_cast<SakuraInst*>(inst); bool d = false, c = false; s->ReadSettings(h, d, c); if (d) s->InitPetals(h); if (c) s->ReleaseDevice(); }

    void PlgUpdate(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<SakuraInst*>(inst);
        if (s->petals.empty() || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f) s->InitPetals(h);
        float dt = fs->dt * s->cfg.speed;
        float windX = (22.f + sinf(static_cast<float>(fs->t) * 0.30f) * 16.f) * s->cfg.wind +
                      (fs->mAct > 0.f ? (fs->mx / h->W - 0.5f) * 110.f * fs->mAct : 0.f);

        for (auto& p : s->petals)
        {
            p.x += (p.vx + windX * p.depth) * dt;
            p.y += (p.vy + sinf(static_cast<float>(fs->t) * 1.15f + p.ph) * 10.f) * dt;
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
        if (!s->moonGlow) s->moonGlow = Radial(h, Hex(s->cfg.colPetal), 0.22f);
        s->EnsurePetalGeo(h);
        s->BakeBg(h);
        if (!s->bgBaked.Draw(h)) h->rt->Clear(CF(Hex(s->cfg.colSkyTop), 1.f));

        float hy = h->H * 0.78f;
        float ft = static_cast<float>(fs->t) * s->cfg.speed;
        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        float moonX = h->W * 0.30f, moonY = h->H * 0.31f, mr = fminf(h->W, h->H) * 0.088f;

        if (bassF > 0.02f && s->moonGlow)
        {
            s->moonGlow->SetOpacity(fminf(1.f, bassF * 0.75f));
            FillGlow(h, s->moonGlow, moonX, moonY, mr * (3.2f + bassF * 1.1f), mr * (3.2f + bassF * 1.1f));
            s->moonGlow->SetOpacity(1.f);
        }

        s->stars.Draw(h, fs->t, 0.f, 2);

        // Yumuşak, doğal ay ışığı göl yansıması
        if (s->moonGlow)
        {
            s->moonGlow->SetOpacity(0.24f);
            FillGlow(h, s->moonGlow, moonX, hy + (h->H - hy) * 0.42f, mr * 2.2f, (h->H - hy) * 0.55f);
            s->moonGlow->SetOpacity(1.f);
        }
        AetherColor3 cM = Hex(s->cfg.colMoon);
        float scY = Clampf(h->H / 1080.f, 0.35f, 2.0f);
        for (int i = 0; i < 20; i++)
        {
            float k = i / 19.f;
            float ry = hy + 6.f * scY + k * k * (h->H - hy - 14.f * scY);
            float rw = mr * (0.95f + k * 0.45f) * (0.55f + 0.45f * fabsf(sinf(i * 1.7f + ft * 0.55f)));
            float ox = sinf(ft * 0.8f + i * 1.3f) * (8.f + k * 22.f) * scY;
            h->solid->SetColor(CF(cM, (0.20f - k * 0.14f) * (1.f + bassF * 0.2f)));
            h->rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(moonX + ox - rw, ry, moonX + ox + rw, ry + fmaxf(1.2f, 2.6f * scY)), 1.5f, 1.5f), h->solid);
        }

        // Çentikli 3B dönen sakura yaprakları
        AetherColor3 cP = Hex(s->cfg.colPetal);
        AetherColor3 tones[3] = { cP, Lighten(cP, 0.34f), Lerp(cP, Hex(0xe05d94), 0.38f) };
        for (const auto& p : s->petals)
        {
            float flip = 0.28f + 0.72f * fabsf(cosf(ft * 1.45f + p.ph));
            auto m = D2D1::Matrix3x2F::Scale(p.sz, p.sz * flip) *
                     D2D1::Matrix3x2F::Rotation(p.rot * 57.29578f) *
                     D2D1::Matrix3x2F::Translation(p.x, p.y);
            h->rt->SetTransform(m);
            h->solid->SetColor(CF(tones[p.tone], 0.50f + 0.45f * p.depth));
            if (s->petalGeo) h->rt->FillGeometry(s->petalGeo, h->solid);
            else h->rt->FillEllipse(D2D1::Ellipse(Point2F(0, 0), 1.f, 0.55f), h->solid);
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
