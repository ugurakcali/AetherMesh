// AetherMesh Eklentisi: Kara Delik (Gargantua)
// Tek başına scenes\black_hole.dll olarak derlenir; ana programı yeniden derlemeye gerek yoktur.
// Canlı ayar dosyası: scenes\black_hole.ini (kaydettiğiniz an masaüstünde güncellenir).

#include "sdk/aether_plugin_helpers.h"

#include <cmath>
#include <vector>

using namespace AetherSdk;

namespace
{
    constexpr float kDiskFlat = 0.21f;
    constexpr int kArcLayers = 4;

    struct Twinkle { float x, y, ph, sp, r; int tint; };
    struct OrbitPart { float ang, rad, spd, len, sz; int band; };

    struct Settings
    {
        float speed = 1.0f;
        float size = 1.0f;
        float tilt = -10.5f;
        float stars = 1.0f;
        float bassReact = 1.0f;
        uint32_t colCore = 0xfff7dc;
        uint32_t colMid = 0xffd073;
        uint32_t colOuter = 0xf27a2c;
        uint32_t colEdge = 0xa82e3c;
    };

    struct BlackHoleInst
    {
        Settings cfg;
        Shape arcs[kArcLayers];
        Shape lensedStars[3];
        BakedLayer baked;

        ID2D1RectangleGeometry* upperMask = nullptr;
        ID2D1RectangleGeometry* lowerMask = nullptr;
        ID2D1Layer* clipLayer = nullptr;

        ID2D1RadialGradientBrush* bgGrad = nullptr;
        ID2D1RadialGradientBrush* neb[3] = {};
        ID2D1RadialGradientBrush* corona = nullptr;
        ID2D1RadialGradientBrush* lensUpper = nullptr;
        ID2D1RadialGradientBrush* lensLower = nullptr;
        ID2D1RadialGradientBrush* diskSheet = nullptr;
        ID2D1RadialGradientBrush* dopplerHot = nullptr;
        ID2D1RadialGradientBrush* dopplerCool = nullptr;
        ID2D1LinearGradientBrush* diskGrad = nullptr;
        ID2D1LinearGradientBrush* diskHotGrad = nullptr;
        ID2D1LinearGradientBrush* flareGrad = nullptr;

        std::vector<Twinkle> twinkles;
        std::vector<OrbitPart> parts;

        float baseCx = 0.f, baseCy = 0.f, baseR = 0.f;
        double spinPhase = 0.0;

        void ReadSettings(const AetherHostApi* h, bool& geomDirty, bool& brushDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 1.0f), 0.05f, 5.0f);
            next.size = Clampf(h->GetFloat(h->configCtx, "size", 1.0f), 0.45f, 1.65f);
            next.tilt = Clampf(h->GetFloat(h->configCtx, "tilt", -10.5f), -45.0f, 45.0f);
            next.stars = Clampf(h->GetFloat(h->configCtx, "stars", 1.0f), 0.1f, 2.5f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 1.0f), 0.0f, 3.0f);
            next.colCore = h->GetHex(h->configCtx, "color_core", 0xfff7dc);
            next.colMid = h->GetHex(h->configCtx, "color_mid", 0xffd073);
            next.colOuter = h->GetHex(h->configCtx, "color_outer", 0xf27a2c);
            next.colEdge = h->GetHex(h->configCtx, "color_edge", 0xa82e3c);

            geomDirty = (fabsf(next.size - cfg.size) > 0.001f) || (fabsf(next.stars - cfg.stars) > 0.01f);
            brushDirty = geomDirty ||
                         (next.colCore != cfg.colCore) || (next.colMid != cfg.colMid) ||
                         (next.colOuter != cfg.colOuter) || (next.colEdge != cfg.colEdge);
            cfg = next;
        }

        void ReleaseBrushes()
        {
            SafeRelease(clipLayer);
            SafeRelease(bgGrad);
            for (auto& b : neb) SafeRelease(b);
            SafeRelease(corona);
            SafeRelease(lensUpper);
            SafeRelease(lensLower);
            SafeRelease(diskSheet);
            SafeRelease(dopplerHot);
            SafeRelease(dopplerCool);
            SafeRelease(diskGrad);
            SafeRelease(diskHotGrad);
            SafeRelease(flareGrad);
            baked.Release();
        }

        void ReleaseShapes()
        {
            for (auto& s : arcs) s.ReleaseAll();
            for (auto& s : lensedStars) s.ReleaseAll();
            SafeRelease(upperMask);
            SafeRelease(lowerMask);
        }

        void ReleaseAll()
        {
            ReleaseBrushes();
            ReleaseShapes();
            twinkles.clear();
            parts.clear();
        }

        void BuildGeometry(const AetherHostApi* h)
        {
            baseCx = h->W * 0.455f;
            baseCy = h->H * 0.525f;
            baseR = fminf(h->W, h->H) * 0.145f * cfg.size;
            float R = baseR;

            SafeRelease(upperMask);
            SafeRelease(lowerMask);
            float clipM = R * 6.0f;
            h->factory->CreateRectangleGeometry(D2D1::RectF(-clipM, -clipM, clipM, 0.5f), &upperMask);
            h->factory->CreateRectangleGeometry(D2D1::RectF(-clipM, -0.5f, clipM, clipM), &lowerMask);

            // 1. Merceklenmeye uğramış derin uzay yıldızları
            {
                Rng rng(0xB1AC401Eu);
                std::vector<ID2D1Geometry*> starGroups[3];
                float einsteinR = R * 1.55f;
                int totalStars = static_cast<int>(Clampf(h->W * h->H / 4200.f, 260.f, 500.f) * cfg.stars);

                for (int i = 0; i < totalStars; i++)
                {
                    float sx = rng.Next() * h->W;
                    float sy = rng.Next() * h->H;
                    float dx = sx - baseCx, dy = sy - baseCy;
                    float d = sqrtf(dx * dx + dy * dy);
                    if (d < 1.f) continue;

                    float bend = (einsteinR * einsteinR * 0.45f) / (d + R * 0.55f);
                    float lx = sx + (dx / d) * bend;
                    float ly = sy + (dy / d) * bend;
                    float ld = sqrtf((lx - baseCx) * (lx - baseCx) + (ly - baseCy) * (ly - baseCy));
                    if (ld < R * 1.32f) continue;

                    float sr = 0.40f + rng.Next() * rng.Next() * 1.25f;
                    float tr = rng.Next();
                    int tint = (tr < 0.42f) ? 0 : ((tr < 0.72f) ? 1 : 2);

                    ID2D1EllipseGeometry* e = nullptr;
                    if (SUCCEEDED(h->factory->CreateEllipseGeometry(D2D1::Ellipse(Point2F(lx, ly), sr, sr), &e)))
                        starGroups[tint].push_back(e);
                }
                for (int t = 0; t < 3; t++) Group(h, starGroups[t], lensedStars[t]);

                twinkles.clear();
                int twCount = static_cast<int>(24 * Clampf(cfg.stars, 0.4f, 1.8f));
                for (int i = 0; i < twCount; i++)
                {
                    float sx = rng.Next() * h->W;
                    float sy = rng.Next() * h->H;
                    float dx = sx - baseCx, dy = sy - baseCy;
                    if (sqrtf(dx * dx + dy * dy) < R * 2.2f) continue;
                    twinkles.push_back({
                        sx, sy,
                        rng.Next() * 6.2831853f,
                        0.6f + rng.Next() * 1.6f,
                        0.9f + rng.Next() * 0.9f,
                        i % 3
                    });
                }
            }

            // 2. Dönen plazma iplikçik yayları (4 hız katmanı)
            {
                Rng rng(0x6A26A47Au);
                const float rMin[kArcLayers] = { 1.08f, 1.48f, 2.08f, 2.85f };
                const float rMax[kArcLayers] = { 1.62f, 2.28f, 3.10f, 4.15f };
                const int arcCounts[kArcLayers] = { 26, 30, 30, 22 };
                const float widths[kArcLayers] = { 5.2f, 4.4f, 3.4f, 2.4f };

                for (int L = 0; L < kArcLayers; L++)
                {
                    ID2D1GeometrySink* sink = nullptr;
                    ID2D1PathGeometry* path = NewPath(h, &sink);
                    if (!path) continue;

                    for (int k = 0; k < arcCounts[L]; k++)
                    {
                        float rr = R * (rMin[L] + rng.Next() * (rMax[L] - rMin[L]));
                        float a0 = rng.Next() * 6.2831853f;
                        float span = 0.65f + rng.Next() * 1.85f;
                        int segs = 22;
                        sink->BeginFigure(Point2F(cosf(a0) * rr, sinf(a0) * rr), D2D1_FIGURE_BEGIN_HOLLOW);
                        for (int s = 1; s <= segs; s++)
                        {
                            float a = a0 + span * (static_cast<float>(s) / segs);
                            float rm = rr * (1.f + 0.012f * sinf(a * 3.f + k));
                            sink->AddLine(Point2F(cosf(a) * rm, sinf(a) * rm));
                        }
                        sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    }
                    sink->Close();
                    sink->Release();

                    arcs[L].ReleaseAll();
                    arcs[L].geo = path;
                    arcs[L].filled = false;
                    arcs[L].stroke = widths[L];
                }
            }
        }

        void InitParticles(const AetherHostApi* h)
        {
            parts.clear();
            Rng rng(0xD15C901Du);
            float R = fminf(h->W, h->H) * 0.145f * cfg.size;
            int n = static_cast<int>(Clampf(h->W * h->H / 14500.f, 90.f, 155.f));
            parts.reserve(static_cast<size_t>(n));

            for (int i = 0; i < n; i++)
            {
                OrbitPart p;
                p.ang = rng.Next() * 6.2831853f;
                float u = powf(rng.Next(), 1.45f);
                p.rad = R * (1.10f + u * 3.30f);
                p.spd = (0.34f + 0.30f * rng.Next()) * powf(R * 1.6f / p.rad, 1.25f);
                p.len = (0.045f + 0.075f * (1.f - u)) * (0.7f + 0.6f * rng.Next());
                p.sz = 0.9f + (1.f - u) * 1.35f;
                p.band = (u < 0.28f) ? 0 : ((u < 0.68f) ? 1 : 2);
                parts.push_back(p);
            }
        }

        void EnsureBrushes(const AetherHostApi* h)
        {
            if (bgGrad && diskSheet && lensUpper && clipLayer) return;
            ReleaseBrushes();

            float R = baseR;
            h->rt->CreateLayer(nullptr, &clipLayer);

            AetherColor3 cCore = Hex(cfg.colCore);
            AetherColor3 cMid = Hex(cfg.colMid);
            AetherColor3 cOuter = Hex(cfg.colOuter);
            AetherColor3 cEdge = Hex(cfg.colEdge);
            AetherColor3 cDeep = Lerp(cEdge, { 0.05f, 0.02f, 0.09f }, 0.72f);

            // Derin uzay arka planı
            {
                ID2D1GradientStopCollection* s = nullptr;
                D2D1_GRADIENT_STOP st[] = {
                    { 0.00f, CF(Lerp(cEdge, { 0.03f, 0.02f, 0.08f }, 0.84f), 1.f) },
                    { 0.32f, CF(Hex(0x080514), 1.f) },
                    { 0.72f, CF(Hex(0x03020a), 1.f) },
                    { 1.00f, CF(Hex(0x010104), 1.f) },
                };
                if (SUCCEEDED(h->rt->CreateGradientStopCollection(st, 4, &s)))
                {
                    h->rt->CreateRadialGradientBrush(
                        D2D1::RadialGradientBrushProperties(Point2F(baseCx, baseCy), Point2F(0, 0), h->W * 0.72f, h->H * 0.85f),
                        s, &bgGrad);
                    s->Release();
                }
            }

            neb[0] = Radial(h, Lerp(cEdge, Hex(0x28185a), 0.65f), 0.13f);
            neb[1] = Radial(h, Lerp(cOuter, Hex(0x541838), 0.65f), 0.10f);
            neb[2] = Radial(h, Lerp(cMid, Hex(0x0d2b48), 0.75f), 0.09f);

            corona = RadialStops(h, {
                { 0.00f, CF(cMid, 0.36f) },
                { 0.28f, CF(cOuter, 0.19f) },
                { 0.58f, CF(cEdge, 0.06f) },
                { 1.00f, CF(cDeep, 0.00f) },
            });

            lensUpper = RadialStops(h, {
                { 0.46f, CF(cCore, 0.00f) },
                { 0.49f, CF(cCore, 0.96f) },
                { 0.54f, CF(cMid, 0.74f) },
                { 0.64f, CF(cOuter, 0.42f) },
                { 0.77f, CF(cEdge, 0.16f) },
                { 0.90f, CF(cDeep, 0.04f) },
                { 1.00f, CF(cDeep, 0.00f) },
            });

            lensLower = RadialStops(h, {
                { 0.62f, CF(cCore, 0.00f) },
                { 0.65f, CF(Lerp(cCore, cMid, 0.35f), 0.80f) },
                { 0.72f, CF(cOuter, 0.46f) },
                { 0.84f, CF(cEdge, 0.16f) },
                { 1.00f, CF(cDeep, 0.00f) },
            });

            diskSheet = RadialStops(h, {
                { 0.21f, CF(Lighten(cCore, 0.35f), 0.00f) },
                { 0.24f, CF(Lighten(cCore, 0.25f), 0.96f) },
                { 0.32f, CF(cMid, 0.86f) },
                { 0.45f, CF(cOuter, 0.64f) },
                { 0.62f, CF(Lerp(cOuter, cEdge, 0.55f), 0.36f) },
                { 0.80f, CF(cEdge, 0.14f) },
                { 0.93f, CF(cDeep, 0.04f) },
                { 1.00f, CF(cDeep, 0.00f) },
            });

            dopplerHot = RadialStops(h, {
                { 0.00f, CF(Lighten(cCore, 0.35f), 0.65f) },
                { 0.32f, CF(cMid, 0.28f) },
                { 0.68f, CF(cOuter, 0.07f) },
                { 1.00f, CF(cOuter, 0.00f) },
            });

            dopplerCool = Radial(h, Hex(0x0c030a), 0.36f);

            float span = R * 4.3f;
            diskGrad = LinBrush(h, -span, 0, span, 0, {
                { 0.00f, CF(cOuter, 0.15f) },
                { 0.22f, CF(cCore, 0.95f) },
                { 0.45f, CF(cMid, 0.85f) },
                { 0.70f, CF(cOuter, 0.62f) },
                { 0.90f, CF(cEdge, 0.32f) },
                { 1.00f, CF(cDeep, 0.06f) },
            });

            diskHotGrad = LinBrush(h, -R * 2.4f, 0, R * 2.4f, 0, {
                { 0.00f, CF(cMid, 0.35f) },
                { 0.28f, CF(Lighten(cCore, 0.45f), 1.00f) },
                { 0.55f, CF(cMid, 0.86f) },
                { 0.82f, CF(cOuter, 0.56f) },
                { 1.00f, CF(cEdge, 0.16f) },
            });

            flareGrad = LinBrush(h, -R * 4.8f, 0, R * 4.8f, 0, {
                { 0.00f, CF(cOuter, 0.00f) },
                { 0.24f, CF(cMid, 0.22f) },
                { 0.38f, CF(Lighten(cCore, 0.3f), 0.38f) },
                { 0.62f, CF(cOuter, 0.14f) },
                { 1.00f, CF(cEdge, 0.00f) },
            });
        }

        void DrawDiskPass(const AetherHostApi* h, const D2D1::Matrix3x2F& diskXform,
                          ID2D1Geometry* maskGeo, bool frontHalf, float bassF)
        {
            if (!clipLayer || !maskGeo) return;
            float R = baseR;
            float diskR = R * 4.45f;

            h->rt->SetTransform(diskXform);
            D2D1_LAYER_PARAMETERS lp = D2D1::LayerParameters(
                D2D1::InfiniteRect(), maskGeo, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                D2D1::Matrix3x2F::Identity(), 1.f, nullptr, D2D1_LAYER_OPTIONS_NONE);
            h->rt->PushLayer(lp, clipLayer);

            if (diskSheet)
            {
                diskSheet->SetOpacity(fminf(1.f, (frontHalf ? 0.92f : 0.78f) + bassF * 0.16f));
                FillGlow(h, diskSheet, 0.f, 0.f, diskR, diskR * kDiskFlat);
                diskSheet->SetOpacity(1.f);
            }

            const float layerSpd[kArcLayers] = { 0.44f, 0.28f, 0.17f, 0.09f };
            const float layerOp[kArcLayers]  = {
                frontHalf ? 0.56f : 0.36f,
                frontHalf ? 0.42f : 0.28f,
                frontHalf ? 0.30f : 0.20f,
                frontHalf ? 0.20f : 0.14f
            };

            for (int L = kArcLayers - 1; L >= 0; L--)
            {
                float angDeg = static_cast<float>(fmod(spinPhase * layerSpd[L] * 57.29578, 360.0));
                auto m = D2D1::Matrix3x2F::Rotation(angDeg) * D2D1::Matrix3x2F::Scale(1.f, kDiskFlat) * diskXform;
                ID2D1LinearGradientBrush* br = (L == 0) ? diskHotGrad : diskGrad;
                br->SetTransform(D2D1::Matrix3x2F::Rotation(-angDeg));
                br->SetOpacity(fminf(1.f, layerOp[L] * (1.f + bassF * 0.30f)));
                DrawShape(h, arcs[L], br, m);
                br->SetTransform(D2D1::Matrix3x2F::Identity());
            }

            h->rt->SetTransform(diskXform);
            AetherColor3 cCore = Hex(cfg.colCore);
            AetherColor3 cMid = Hex(cfg.colMid);
            AetherColor3 cOuter = Hex(cfg.colOuter);
            for (const auto& p : parts)
            {
                bool isFront = sinf(p.ang) >= 0.f;
                if (isFront != frontHalf) continue;
                float x0 = cosf(p.ang) * p.rad;
                float y0 = sinf(p.ang) * p.rad * kDiskFlat;
                float a1 = p.ang - p.len;
                float x1 = cosf(a1) * p.rad;
                float y1 = sinf(a1) * p.rad * kDiskFlat;
                float dop = Clampf(0.62f - x0 / (R * 4.2f), 0.24f, 1.0f);
                float alphaBase = frontHalf ? 0.78f : 0.48f;
                h->solid->SetColor(p.band == 0 ? CF(cCore, alphaBase * dop)
                                               : (p.band == 1 ? CF(cMid, (alphaBase * 0.85f) * dop)
                                                              : CF(cOuter, (alphaBase * 0.62f) * dop)));
                h->rt->DrawLine(Point2F(x0, y0), Point2F(x1, y1), h->solid, p.sz, h->roundCap);
            }

            if (dopplerCool)
                FillGlow(h, dopplerCool, R * 2.25f, 0.f, R * 2.3f, R * 0.85f);

            h->rt->PopLayer();
        }
    };

    void* PlgCreate(const AetherHostApi* h)
    {
        auto* self = new BlackHoleInst();
        bool g = false, b = false;
        self->ReadSettings(h, g, b);
        return self;
    }

    void PlgDestroy(void* inst)
    {
        auto* self = static_cast<BlackHoleInst*>(inst);
        if (!self) return;
        self->ReleaseAll();
        delete self;
    }

    void PlgOnEnter(void* inst, const AetherHostApi* h)
    {
        auto* self = static_cast<BlackHoleInst*>(inst);
        bool g = false, b = false;
        self->ReadSettings(h, g, b);
        if (g) { self->ReleaseShapes(); self->parts.clear(); }
        if (b) self->ReleaseBrushes();
        self->spinPhase = 0.0;
    }

    void PlgOnExit(void* inst)
    {
        auto* self = static_cast<BlackHoleInst*>(inst);
        self->ReleaseAll();
        self->spinPhase = 0.0;
    }

    void PlgOnResize(void* inst, const AetherHostApi*)
    {
        auto* self = static_cast<BlackHoleInst*>(inst);
        self->ReleaseAll();
    }

    void PlgOnDeviceLost(void* inst)
    {
        auto* self = static_cast<BlackHoleInst*>(inst);
        self->ReleaseBrushes();
        for (auto& s : self->arcs) s.ReleaseRealization();
        for (auto& s : self->lensedStars) s.ReleaseRealization();
    }

    void PlgOnConfigReload(void* inst, const AetherHostApi* h)
    {
        auto* self = static_cast<BlackHoleInst*>(inst);
        bool g = false, b = false;
        self->ReadSettings(h, g, b);
        if (g) { self->ReleaseShapes(); self->parts.clear(); }
        if (b) self->ReleaseBrushes();
    }

    void PlgUpdate(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* self = static_cast<BlackHoleInst*>(inst);
        if (self->parts.empty()) self->InitParticles(h);

        float bassF = static_cast<float>(fs->bass) * self->cfg.bassReact;
        float speedMul = self->cfg.speed * (1.f + bassF * 0.95f + fs->mAct * 0.35f);
        self->spinPhase += fs->dt * speedMul;

        for (auto& p : self->parts)
        {
            p.ang += p.spd * fs->dt * speedMul;
            if (p.ang > 6.2831853f) p.ang -= 6.2831853f;
        }
    }

    void PlgWarmUp(void* inst, const AetherHostApi* h, double t)
    {
        AetherFrameState fs = {};
        fs.dt = 0.03f;
        for (int i = 0; i < 40; i++)
        {
            fs.t = t + i * 0.03;
            PlgUpdate(inst, h, &fs);
        }
    }

    void PlgDraw(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* self = static_cast<BlackHoleInst*>(inst);
        if (!self->arcs[0].geo) self->BuildGeometry(h);
        if (self->parts.empty()) self->InitParticles(h);
        self->EnsureBrushes(h);
        if (!self->bgGrad || !self->diskGrad || !self->diskHotGrad ||
            !self->diskSheet || !self->lensUpper || !self->clipLayer)
            return;

        int skip = h->GetSkipMask ? h->GetSkipMask() : 0;

        auto drawStatic = [&](const AetherHostApi* sh) {
            sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, sh->H), self->bgGrad);
            FillGlow(sh, self->neb[0], sh->W * 0.20f, sh->H * 0.28f, sh->W * 0.42f, sh->H * 0.46f);
            FillGlow(sh, self->neb[1], sh->W * 0.72f, sh->H * 0.68f, sh->W * 0.44f, sh->H * 0.42f);
            FillGlow(sh, self->neb[2], sh->W * 0.80f, sh->H * 0.22f, sh->W * 0.34f, sh->H * 0.36f);

            static const D2D1_COLOR_F starCols[3] = {
                D2D1::ColorF(0.78f, 0.89f, 1.00f, 0.68f),
                D2D1::ColorF(0.98f, 0.97f, 0.95f, 0.62f),
                D2D1::ColorF(1.00f, 0.86f, 0.68f, 0.60f),
            };
            auto I = D2D1::Matrix3x2F::Identity();
            for (int t = 0; t < 3; t++)
            {
                sh->solid->SetColor(starCols[t]);
                DrawShape(sh, self->lensedStars[t], sh->solid, I);
            }
        };
        self->baked.Bake(h, drawStatic);
        if (!self->baked.Draw(h)) drawStatic(h);

        static const AetherColor3 twCols[3] = { Hex(0xcce6ff), Hex(0xffffff), Hex(0xffe2b8) };
        for (const auto& s : self->twinkles)
        {
            float b = powf(0.5f + 0.5f * sinf(static_cast<float>(fs->t * s.sp) + s.ph), 3.f);
            h->solid->SetColor(CF(twCols[s.tint], 0.20f + 0.80f * b));
            h->rt->FillEllipse(D2D1::Ellipse(Point2F(s.x, s.y), s.r, s.r), h->solid);
            if (b > 0.62f)
            {
                h->solid->SetColor(CF(twCols[s.tint], (b - 0.62f) * 0.85f));
                float L = s.r * 5.2f * b;
                h->rt->DrawLine(Point2F(s.x - L, s.y), Point2F(s.x + L, s.y), h->solid, 0.65f);
                h->rt->DrawLine(Point2F(s.x, s.y - L), Point2F(s.x, s.y + L), h->solid, 0.65f);
            }
        }

        float px = fs->mAct * (fs->mx - h->W * 0.5f) / h->W;
        float py = fs->mAct * (fs->my - h->H * 0.5f) / h->H;
        float cx = self->baseCx - px * 28.f;
        float cy = self->baseCy - py * 18.f;
        float R = self->baseR;
        float tiltDeg = self->cfg.tilt + px * 6.5f;
        float bassF = static_cast<float>(fs->bass) * self->cfg.bassReact;
        float pulse = 1.f + bassF * 0.22f;

        auto diskXform = D2D1::Matrix3x2F::Rotation(tiltDeg) * D2D1::Matrix3x2F::Translation(cx, cy);
        h->rt->SetTransform(diskXform);

        if (self->corona)
        {
            self->corona->SetOpacity(fminf(1.f, 0.90f + bassF * 0.25f));
            FillGlow(h, self->corona, -R * 0.18f, 0.f, R * 4.9f * pulse, R * 2.6f * pulse);
            self->corona->SetOpacity(1.f);
        }

        if (!(skip & 1))
        {
            D2D1_LAYER_PARAMETERS lpUp = D2D1::LayerParameters(
                D2D1::InfiniteRect(), self->upperMask, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                D2D1::Matrix3x2F::Identity(), 1.f, nullptr, D2D1_LAYER_OPTIONS_NONE);
            h->rt->PushLayer(lpUp, self->clipLayer);
            self->lensUpper->SetOpacity(fminf(1.f, 0.92f + bassF * 0.18f));
            FillGlow(h, self->lensUpper, -R * 0.04f, -R * 0.02f, R * 2.08f, R * 2.02f);
            self->lensUpper->SetOpacity(1.f);
            if (self->dopplerCool)
                FillGlow(h, self->dopplerCool, R * 1.25f, -R * 0.85f, R * 1.45f, R * 1.45f);
            h->rt->PopLayer();

            D2D1_LAYER_PARAMETERS lpDn = D2D1::LayerParameters(
                D2D1::InfiniteRect(), self->lowerMask, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                D2D1::Matrix3x2F::Identity(), 1.f, nullptr, D2D1_LAYER_OPTIONS_NONE);
            h->rt->PushLayer(lpDn, self->clipLayer);
            self->lensLower->SetOpacity(fminf(1.f, 0.82f + bassF * 0.18f));
            FillGlow(h, self->lensLower, -R * 0.03f, R * 0.02f, R * 1.56f, R * 1.50f);
            self->lensLower->SetOpacity(1.f);
            h->rt->PopLayer();
        }

        if (!(skip & 2))
            self->DrawDiskPass(h, diskXform, self->upperMask, false, bassF);

        h->rt->SetTransform(diskXform);
        h->solid->SetColor(D2D1::ColorF(0.f, 0.f, 0.f, 1.f));
        h->rt->FillEllipse(D2D1::Ellipse(Point2F(0, 0), R, R), h->solid);

        self->diskHotGrad->SetOpacity(fminf(1.f, 0.96f + bassF * 0.25f));
        h->rt->DrawEllipse(D2D1::Ellipse(Point2F(0, 0), R * 1.008f, R * 1.008f), self->diskHotGrad, fmaxf(1.4f, 2.0f * (R / 140.f)));
        h->solid->SetColor(CF(Hex(self->cfg.colCore), fminf(1.f, 0.52f + bassF * 0.28f)));
        h->rt->DrawEllipse(D2D1::Ellipse(Point2F(0, 0), R * 1.002f, R * 1.002f), h->solid, 1.0f);

        if (!(skip & 4))
            self->DrawDiskPass(h, diskXform, self->lowerMask, true, bassF);

        h->rt->SetTransform(diskXform);
        if (self->dopplerHot)
        {
            self->dopplerHot->SetOpacity(fminf(1.f, 0.78f + bassF * 0.28f));
            FillGlow(h, self->dopplerHot, -R * 1.48f, R * 0.08f, R * 1.95f * pulse, R * 0.58f * pulse);
            self->dopplerHot->SetOpacity(1.f);
        }
        if (self->flareGrad)
        {
            self->flareGrad->SetOpacity(fminf(1.f, 0.36f + bassF * 0.32f));
            float fy = R * 0.22f;
            float fh = fmaxf(1.4f, R * 0.024f * pulse);
            h->rt->FillRectangle(D2D1::RectF(-R * 4.5f, fy - fh, R * 4.5f, fy + fh), self->flareGrad);
            self->flareGrad->SetOpacity(1.f);
        }

        self->diskGrad->SetOpacity(1.f);
        self->diskHotGrad->SetOpacity(1.f);
        h->rt->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    const AetherSceneDesc kDesc = {
        AETHER_PLUGIN_API_VERSION,
        sizeof(AetherSceneDesc),
        L"black_hole",
        L"Kara Delik",
        AETHER_SCENE_NONE,
        PlgCreate,
        PlgDestroy,
        PlgOnEnter,
        PlgOnExit,
        PlgOnResize,
        PlgOnDeviceLost,
        nullptr,
        PlgOnConfigReload,
        PlgUpdate,
        PlgDraw,
        PlgWarmUp
    };
}

AETHER_PLUGIN_EXPORT const AetherSceneDesc* AetherGetScene(uint32_t hostApiVersion)
{
    if (hostApiVersion != AETHER_PLUGIN_API_VERSION) return nullptr;
    return &kDesc;
}
