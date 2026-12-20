// AetherMesh Eklentisi: Yağmurlu Şehir
#include "sdk/aether_sky_helpers.h"
#include <cmath>
#include <vector>

using namespace AetherSdk;

namespace
{
    struct Drop { float x, y, len, spd, end; int layer; };
    struct Splash { float x, y; double t0; };
    struct Sign { float x, y, w, h; int col; };
    struct Win { float x, y, w, h; int col; float ph; };

    struct Settings
    {
        float speed = 1.0f;
        float rainDensity = 1.0f;
        float bassReact = 1.0f;
        uint32_t colNeon1 = 0xff3da8;
        uint32_t colNeon2 = 0x29d9ff;
        uint32_t colNeon3 = 0xa77bff;
    };

    struct RainyCityInst
    {
        Settings cfg;
        Rng rng{ 0xC17Bu };
        Shape city[3], win[6];
        BakedLayer baked;
        ID2D1LinearGradientBrush *ctSky = nullptr, *ctStreet = nullptr;
        ID2D1RadialGradientBrush *ctGlow[3] = {}, *ctHaze = nullptr;
        std::vector<Drop> drops;
        std::vector<Splash> splashes;
        std::vector<Sign> signs;
        std::vector<Win> flick;
        float rainWind = -0.16f, builtW = 0.f, builtH = 0.f;

        void ReadSettings(const AetherHostApi* h, bool& rDirty, bool& cDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 1.0f), 0.2f, 3.0f);
            next.rainDensity = Clampf(h->GetFloat(h->configCtx, "rain_density", 1.0f), 0.2f, 2.5f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 1.0f), 0.0f, 3.0f);
            next.colNeon1 = h->GetHex(h->configCtx, "color_neon_1", 0xff3da8);
            next.colNeon2 = h->GetHex(h->configCtx, "color_neon_2", 0x29d9ff);
            next.colNeon3 = h->GetHex(h->configCtx, "color_neon_3", 0xa77bff);
            rDirty = fabsf(next.rainDensity - cfg.rainDensity) > 0.01f;
            cDirty = (next.colNeon1 != cfg.colNeon1) || (next.colNeon2 != cfg.colNeon2) || (next.colNeon3 != cfg.colNeon3);
            cfg = next;
        }

        void ReleaseBrushes() { SafeRelease(ctSky); SafeRelease(ctStreet); for (auto& b : ctGlow) SafeRelease(b); SafeRelease(ctHaze); baked.Release(); }
        void ReleaseAll() { ReleaseBrushes(); for (auto& s : city) s.ReleaseAll(); for (auto& s : win) s.ReleaseAll(); drops.clear(); splashes.clear(); signs.clear(); flick.clear(); builtW = builtH = 0.f; }

        void BuildCity(const AetherHostApi* h)
        {
            builtW = h->W; builtH = h->H;
            Rng crng(0xC17Bu);
            constexpr float tops[3][2] = { { 0.30f, 0.58f }, { 0.42f, 0.72f }, { 0.58f, 0.86f } };
            constexpr float wmin[3] = { 26.f, 40.f, 60.f }, wmax[3] = { 70.f, 110.f, 150.f };
            float street = h->H * 0.9f;
            std::vector<ID2D1Geometry*> winGeo[6];
            signs.clear(); flick.clear();

            for (int L = 0; L < 3; L++)
            {
                std::vector<ID2D1Geometry*> parts;
                for (float x = -20.f - crng.Next() * 30.f; x < h->W + 20.f;)
                {
                    float w = wmin[L] + crng.Next() * (wmax[L] - wmin[L]);
                    float top = h->H * (tops[L][0] + crng.Next() * (tops[L][1] - tops[L][0]));
                    AddRect(h, parts, x, top, x + w, street + 2.f);
                    if (crng.Next() < 0.3f) AddRect(h, parts, x + w * 0.3f, top - h->H * 0.03f, x + w * 0.7f, top + 1.f);
                    if (crng.Next() < 0.25f) AddRect(h, parts, x + w * 0.5f - 0.8f, top - h->H * 0.07f, x + w * 0.5f + 0.8f, top);
                    if (L > 0)
                    {
                        float cw = L == 1 ? 7.f : 9.f, ch = L == 1 ? 9.f : 12.f, ww = L == 1 ? 3.f : 4.f, wh = L == 1 ? 4.f : 6.f;
                        float lit = L == 1 ? 0.18f : 0.26f;
                        for (float wy = top + 8.f; wy < street - 10.f; wy += ch)
                            for (float wx = x + 5.f; wx < x + w - 5.f - ww; wx += cw)
                            {
                                if (crng.Next() > lit) continue;
                                float c = crng.Next(); int col = c < 0.68f ? 0 : (c < 0.9f ? 1 : 2);
                                if (L == 2 && flick.size() < 18 && crng.Next() < 0.05f) { flick.push_back({ wx, wy, ww, wh, col, crng.Next() * 100.f }); continue; }
                                AddRect(h, winGeo[(L - 1) * 3 + col], wx, wy, wx + ww, wy + wh);
                            }
                        if (L == 2 && crng.Next() < 0.7f && signs.size() < 8)
                        {
                            bool vert = crng.Next() < 0.6f;
                            float sw = vert ? 7.f : w * 0.5f, sh = vert ? 40.f + crng.Next() * 60.f : 9.f;
                            float sxp = vert ? (crng.Next() < 0.5f ? x + 3.f : x + w - 10.f) : x + w * 0.25f;
                            float syp = top + 20.f + crng.Next() * fmaxf(0.f, street - top - 80.f - sh);
                            signs.push_back({ sxp, syp, sw, sh, static_cast<int>(crng.Next() * 2.999f) });
                        }
                    }
                    x += w + (L == 0 ? crng.Next() * 10.f : crng.Next() * 24.f);
                }
                Group(h, parts, city[L]);
            }
            for (int i = 0; i < 6; i++) Group(h, winGeo[i], win[i]);
        }

        void InitRain(const AetherHostApi* h)
        {
            drops.clear(); splashes.clear();
            int n = static_cast<int>(Clampf(h->W * h->H / 4200.f * cfg.rainDensity, 60.f, 520.f));
            drops.reserve(static_cast<size_t>(n));
            for (int i = 0; i < n; i++)
            {
                Drop d; d.layer = i % 3;
                d.x = rng.Next() * (h->W + 200.f) - 100.f; d.y = rng.Next() * h->H;
                d.len = (8.f + rng.Next() * 8.f) * (1.f + d.layer * 0.6f);
                d.spd = (520.f + rng.Next() * 260.f) * (1.f + d.layer * 0.45f);
                d.end = h->H * 0.9f + rng.Next() * h->H * 0.1f * (d.layer == 2 ? 1.f : 0.5f);
                drops.push_back(d);
            }
        }
    };

    void* PlgCreate(const AetherHostApi* h) { auto* s = new RainyCityInst(); bool r = false, c = false; s->ReadSettings(h, r, c); return s; }
    void PlgDestroy(void* inst) { auto* s = static_cast<RainyCityInst*>(inst); if (s) { s->ReleaseAll(); delete s; } }
    void PlgOnEnter(void* inst, const AetherHostApi* h) { auto* s = static_cast<RainyCityInst*>(inst); bool r = false, c = false; s->ReadSettings(h, r, c); if (r) s->drops.clear(); if (c) s->ReleaseBrushes(); }
    void PlgOnExit(void* inst) { static_cast<RainyCityInst*>(inst)->ReleaseAll(); }
    void PlgOnResize(void* inst, const AetherHostApi*) { static_cast<RainyCityInst*>(inst)->ReleaseAll(); }
    void PlgOnDeviceLost(void* inst)
    {
        auto* s = static_cast<RainyCityInst*>(inst);
        s->ReleaseBrushes();
        for (auto& g : s->city) g.ReleaseRealization();
        for (auto& g : s->win) g.ReleaseRealization();
    }
    void PlgOnConfigReload(void* inst, const AetherHostApi* h)
    {
        auto* s = static_cast<RainyCityInst*>(inst);
        bool r = false, c = false; s->ReadSettings(h, r, c);
        if (r) s->drops.clear();
        if (c) s->ReleaseBrushes();
    }

    void PlgUpdate(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<RainyCityInst*>(inst);
        if (s->drops.empty()) s->InitRain(h);
        float dt = fs->dt * s->cfg.speed;
        float wind = -0.16f + (fs->mAct > 0.f ? fs->mAct * (fs->mx / h->W - 0.5f) * 0.7f : 0.f);
        s->rainWind += (wind - s->rainWind) * fminf(1.f, fs->dt * 2.f);
        for (auto& d : s->drops)
        {
            d.y += d.spd * dt; d.x += s->rainWind * d.spd * dt;
            if (d.x < -100.f) d.x += h->W + 200.f; else if (d.x > h->W + 100.f) d.x -= h->W + 200.f;
            if (d.y >= d.end)
            {
                if (d.layer > 0 && s->splashes.size() < 60) s->splashes.push_back({ d.x, d.end, fs->t });
                d.y = -d.len - s->rng.Next() * 80.f; d.x = s->rng.Next() * (h->W + 200.f) - 100.f;
                d.end = h->H * 0.9f + s->rng.Next() * h->H * 0.1f * (d.layer == 2 ? 1.f : 0.5f);
            }
        }
        for (size_t i = 0; i < s->splashes.size();)
            if (fs->t - s->splashes[i].t0 > 0.35) { s->splashes[i] = s->splashes.back(); s->splashes.pop_back(); } else i++;
    }

    void PlgWarmUp(void* inst, const AetherHostApi* h, double t)
    {
        AetherFrameState fs = {}; fs.dt = 0.02f;
        for (int i = 0; i < 20; i++) { fs.t = t + i * 0.02; PlgUpdate(inst, h, &fs); }
    }

    void PlgDraw(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<RainyCityInst*>(inst);
        const AetherColor3 neon[3] = { Hex(s->cfg.colNeon1), Hex(s->cfg.colNeon2), Hex(s->cfg.colNeon3) };
        static const AetherColor3 winc[3] = { Hex(0xffc46b), Hex(0x8fe8ff), Hex(0xff8fd8) };
        float street = h->H * 0.9f;

        if (!s->city[0].geo || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f) s->BuildCity(h);
        if (!s->ctSky)
        {
            s->ctSky = LinBrush(h, 0, 0, 0, street, { GS(0.f, 0x04030b, 1.f), GS(0.45f, 0x120a24, 1.f), GS(0.75f, 0x2a1238, 1.f), GS(1.f, 0x4a1a4c, 1.f) });
            s->ctStreet = LinBrush(h, 0, street, 0, h->H, { GS(0.f, 0x140b22, 1.f), GS(1.f, 0x030208, 1.f) });
            for (int c = 0; c < 3; c++) s->ctGlow[c] = Radial(h, neon[c], 0.55f);
            s->ctHaze = Radial(h, neon[0], 0.16f);
        }
        if (!s->ctSky || !s->ctStreet) return;

        auto drawStatic = [&](const AetherHostApi* sh) {
            sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, street + 1.f), s->ctSky);
            auto I = D2D1::Matrix3x2F::Identity();
            sh->solid->SetColor(CF(Hex(0x1a1030), 1.f)); DrawShape(sh, s->city[0], sh->solid, I);
            sh->solid->SetColor(CF(Hex(0x0f0a1f), 1.f)); DrawShape(sh, s->city[1], sh->solid, I);
            for (int c = 0; c < 3; c++) { sh->solid->SetColor(CF(winc[c], 0.45f)); DrawShape(sh, s->win[c], sh->solid, I); }
            sh->solid->SetColor(CF(Hex(0x07050f), 1.f)); DrawShape(sh, s->city[2], sh->solid, I);
            for (int c = 0; c < 3; c++) { sh->solid->SetColor(CF(winc[c], 0.85f)); DrawShape(sh, s->win[3 + c], sh->solid, I); }
            sh->rt->FillRectangle(D2D1::RectF(0, street, sh->W, sh->H), s->ctStreet);
        };
        s->baked.Bake(h, drawStatic);
        if (!s->baked.Draw(h)) drawStatic(h);

        for (const auto& f : s->flick)
        {
            float v = sinf(static_cast<float>(fs->t) * 0.21f + f.ph) + sinf(static_cast<float>(fs->t) * 0.077f + f.ph * 1.7f);
            if (v < 0.4f) continue;
            h->solid->SetColor(CF(winc[f.col], 0.85f));
            h->rt->FillRectangle(D2D1::RectF(f.x, f.y, f.x + f.w, f.y + f.h), h->solid);
        }

        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        int skip = h->GetSkipMask ? h->GetSkipMask() : 0;

        for (size_t i = 0; i < s->signs.size() && !(skip & 4); i++)
        {
            const auto& sg = s->signs[i];
            if (!s->ctGlow[sg.col]) continue;
            float cyc = fmodf(static_cast<float>(fs->t) * 0.37f + i * 1.618f, 9.f);
            bool off = cyc > 8.6f && fmodf(static_cast<float>(fs->t) * 23.f, 1.f) < 0.5f;
            float b = (off ? 0.12f : 1.f) * (1.f + bassF * 0.5f);
            float cx = sg.x + sg.w / 2.f, cy = sg.y + sg.h / 2.f;

            s->ctGlow[sg.col]->SetOpacity(fminf(1.f, 0.55f * b));
            FillGlow(h, s->ctGlow[sg.col], cx, cy, sg.w * 0.9f + 26.f, sg.h * 0.7f + 26.f);
            s->ctGlow[sg.col]->SetOpacity(fminf(1.f, 0.35f * b));
            FillGlow(h, s->ctGlow[sg.col], cx + sinf(static_cast<float>(fs->t) * 1.7f + i) * 3.f,
                     street + (h->H - street) * 0.45f, sg.w * 0.8f + 10.f, (h->H - street) * 0.55f);
            s->ctGlow[sg.col]->SetOpacity(1.f);

            h->solid->SetColor(CF(Lighten(neon[sg.col], 0.45f), fminf(1.f, 0.95f * b)));
            h->rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(sg.x, sg.y, sg.x + sg.w, sg.y + sg.h), 2, 2), h->solid);
        }

        constexpr float al[3] = { 0.10f, 0.17f, 0.28f }, wd[3] = { 0.7f, 0.9f, 1.2f };
        for (int L = 0; L < 3 && !(skip & 1); L++)
        {
            h->solid->SetColor(D2D1::ColorF(0.70f, 0.80f, 1.0f, al[L]));
            for (const auto& d : s->drops)
                if (d.layer == L) h->rt->DrawLine(Point2F(d.x, d.y), Point2F(d.x - s->rainWind * d.len, d.y - d.len), h->solid, wd[L]);
        }
        for (const auto& sp : s->splashes)
        {
            if (skip & 2) break;
            float p = static_cast<float>((fs->t - sp.t0) / 0.35), r = 2.f + 9.f * p;
            h->solid->SetColor(D2D1::ColorF(0.75f, 0.85f, 1.0f, (1.f - p) * 0.35f));
            h->rt->DrawEllipse(D2D1::Ellipse(Point2F(sp.x, sp.y), r, r * 0.28f), h->solid, 0.8f);
        }
    }

    const AetherSceneDesc kDesc = {
        AETHER_PLUGIN_API_VERSION, sizeof(AetherSceneDesc),
        L"rainy_city", L"Yağmurlu Şehir", AETHER_SCENE_NONE,
        PlgCreate, PlgDestroy, PlgOnEnter, PlgOnExit, PlgOnResize,
        PlgOnDeviceLost, nullptr, PlgOnConfigReload, PlgUpdate, PlgDraw, PlgWarmUp
    };
}

AETHER_PLUGIN_EXPORT const AetherSceneDesc* AetherGetScene(uint32_t hostApiVersion)
{
    return (hostApiVersion == AETHER_PLUGIN_API_VERSION) ? &kDesc : nullptr;
}
