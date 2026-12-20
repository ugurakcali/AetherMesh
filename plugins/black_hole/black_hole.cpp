// AetherMesh Eklentisi: Kara Delik (Gargantua) — Optimize Edilmiş Sıfır-PushLayer Sürümü
// Tek başına scenes\black_hole.dll olarak derlenir; ana programı yeniden derlemeye gerek yoktur.
// Performans ilkesi: PushLayer/ID2D1Layer KULLANILMAZ. Durağan arka uzay ve yığılma diskinin
// arka/ön yarısı bir kez kompakt dokulara (Bitmap) fırınlanır; her karede yalnızca 3 DrawBitmap
// ve 3B açıyla sıralanmış (~sin(ang)) hareketli plazma izleri çizilir.
// Canlı ayar dosyası: scenes\black_hole.ini

#include "sdk/aether_plugin_helpers.h"

#include <cmath>
#include <vector>

using namespace AetherSdk;

namespace
{
    constexpr float kDiskFlat = 0.21f;

    struct Twinkle { float x, y, ph, sp, r; int tint; };
    struct OrbitArc { float ang, rad, spd, span, width; int band; float alpha; };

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
        Shape lensedStars[3];
        BakedLayer bgBaked;

        // Kompakt disk dokuları (PushLayer YOK — yalnızca 1 kez oluşturulur!)
        // backPlate: geniş korona + üst/alt merceklenme + arka yığılma diski + Doppler gölgesi
        ID2D1Bitmap* backPlate = nullptr;
        float backHalfW = 0.f, backHalfH = 0.f;

        // frontDisk: ön yığılma diski + Doppler sıcak parlaması + hafif anamorfik parıltı
        ID2D1Bitmap* frontDisk = nullptr;
        float frontHalfW = 0.f, frontTop = 0.f, frontBot = 0.f;

        // Foton halkası için hazır doğrusal gradyan
        ID2D1LinearGradientBrush* photonGrad = nullptr;

        std::vector<Twinkle> twinkles;
        std::vector<OrbitArc> arcs;

        float baseCx = 0.f, baseCy = 0.f, baseR = 0.f;
        float builtW = 0.f, builtH = 0.f;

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

        void ReleaseDevice()
        {
            bgBaked.Release();
            SafeRelease(backPlate);
            SafeRelease(frontDisk);
            SafeRelease(photonGrad);
        }

        void ReleaseShapes()
        {
            for (auto& s : lensedStars) s.ReleaseAll();
        }

        void ReleaseAll()
        {
            ReleaseDevice();
            ReleaseShapes();
            twinkles.clear();
            arcs.clear();
            builtW = builtH = 0.f;
        }

        void BuildGeometryAndArcs(const AetherHostApi* h)
        {
            builtW = h->W;
            builtH = h->H;
            baseCx = h->W * 0.455f;
            baseCy = h->H * 0.525f;
            baseR = fminf(h->W, h->H) * 0.145f * cfg.size;
            float R = baseR;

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

            // 2. Hareketli Kepler plazma izleri ve yayları (açıyla sin(ang) < 0 arka, >= 0 ön — SIFIR kırpma!)
            {
                arcs.clear();
                Rng rng(0xD15C901Du);
                int n = static_cast<int>(Clampf(h->W * h->H / 8800.f, 130.f, 210.f));
                arcs.reserve(static_cast<size_t>(n));
                for (int i = 0; i < n; i++)
                {
                    OrbitArc a;
                    a.ang = rng.Next() * 6.2831853f;
                    float u = powf(rng.Next(), 1.38f);
                    a.rad = R * (1.08f + u * 3.25f);
                    a.spd = (0.30f + 0.28f * rng.Next()) * powf(R * 1.6f / a.rad, 1.25f);
                    bool longRibbon = (i % 3 == 0);
                    a.span = longRibbon ? (0.18f + 0.26f * rng.Next()) : (0.055f + 0.085f * (1.f - u));
                    a.width = longRibbon ? (1.0f + (1.f - u) * 1.35f) : (0.85f + (1.f - u) * 1.15f);
                    a.band = (u < 0.28f) ? 0 : ((u < 0.66f) ? 1 : 2);
                    a.alpha = longRibbon ? (0.36f + 0.28f * (1.f - u)) : (0.58f + 0.34f * (1.f - u));
                    arcs.push_back(a);
                }
            }
        }

        // Yardımcı: disk üzerinde pürüzsüz eşmerkezli ince plazma halkaları çizer (yalnızca fırınlama sırasında 1 kez)
        void DrawBakedPlasmaRings(const AetherHostApi* sh, bool frontHalf) const
        {
            float R = baseR;
            AetherColor3 cCore = Hex(cfg.colCore);
            AetherColor3 cMid = Hex(cfg.colMid);
            AetherColor3 cOuter = Hex(cfg.colOuter);
            AetherColor3 cEdge = Hex(cfg.colEdge);

            ID2D1LinearGradientBrush* ringGrad = LinBrush(sh, -R * 4.3f, 0, R * 4.3f, 0, {
                { 0.00f, CF(cOuter, 0.14f) },
                { 0.24f, CF(cCore, 0.90f) },
                { 0.46f, CF(cMid, 0.78f) },
                { 0.72f, CF(cOuter, 0.50f) },
                { 0.92f, CF(cEdge, 0.22f) },
                { 1.00f, CF(cEdge, 0.04f) },
            });
            if (!ringGrad) return;

            Rng rng(frontHalf ? 0xF001u : 0xB002u);
            for (int i = 0; i < 34; i++)
            {
                float u = i / 33.f;
                float rx = R * (1.10f + powf(u, 1.18f) * 3.15f);
                float ry = rx * kDiskFlat;
                float op = (frontHalf ? 0.34f : 0.22f) * powf(1.f - u * 0.85f, 1.1f) * (0.55f + 0.45f * rng.Next());
                ringGrad->SetOpacity(op);
                sh->rt->DrawEllipse(D2D1::Ellipse(Point2F(0, 0), rx, ry), ringGrad, 1.1f + (1.f - u) * 1.9f);
            }
            ringGrad->Release();
        }

        void BakeBackground(const AetherHostApi* h)
        {
            AetherColor3 cMid = Hex(cfg.colMid);
            AetherColor3 cOuter = Hex(cfg.colOuter);
            AetherColor3 cEdge = Hex(cfg.colEdge);

            auto drawStatic = [&](const AetherHostApi* sh) {
                ID2D1GradientStopCollection* s = nullptr;
                D2D1_GRADIENT_STOP st[] = {
                    { 0.00f, CF(Lerp(cEdge, { 0.03f, 0.02f, 0.08f }, 0.84f), 1.f) },
                    { 0.32f, CF(Hex(0x080514), 1.f) },
                    { 0.72f, CF(Hex(0x03020a), 1.f) },
                    { 1.00f, CF(Hex(0x010104), 1.f) },
                };
                if (SUCCEEDED(sh->rt->CreateGradientStopCollection(st, 4, &s)))
                {
                    ID2D1RadialGradientBrush* bg = nullptr;
                    if (SUCCEEDED(sh->rt->CreateRadialGradientBrush(
                            D2D1::RadialGradientBrushProperties(Point2F(baseCx, baseCy), Point2F(0, 0), sh->W * 0.72f, sh->H * 0.85f),
                            s, &bg)))
                    {
                        sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, sh->H), bg);
                        bg->Release();
                    }
                    s->Release();
                }

                ID2D1RadialGradientBrush* n0 = Radial(sh, Lerp(cEdge, Hex(0x28185a), 0.65f), 0.13f);
                ID2D1RadialGradientBrush* n1 = Radial(sh, Lerp(cOuter, Hex(0x541838), 0.65f), 0.10f);
                ID2D1RadialGradientBrush* n2 = Radial(sh, Lerp(cMid, Hex(0x0d2b48), 0.75f), 0.09f);
                FillGlow(sh, n0, sh->W * 0.20f, sh->H * 0.28f, sh->W * 0.42f, sh->H * 0.46f);
                FillGlow(sh, n1, sh->W * 0.72f, sh->H * 0.68f, sh->W * 0.44f, sh->H * 0.42f);
                FillGlow(sh, n2, sh->W * 0.80f, sh->H * 0.22f, sh->W * 0.34f, sh->H * 0.36f);
                SafeRelease(n0); SafeRelease(n1); SafeRelease(n2);

                static const D2D1_COLOR_F starCols[3] = {
                    D2D1::ColorF(0.78f, 0.89f, 1.00f, 0.68f),
                    D2D1::ColorF(0.98f, 0.97f, 0.95f, 0.62f),
                    D2D1::ColorF(1.00f, 0.86f, 0.68f, 0.60f),
                };
                auto I = D2D1::Matrix3x2F::Identity();
                for (int t = 0; t < 3; t++)
                {
                    sh->solid->SetColor(starCols[t]);
                    DrawShape(sh, lensedStars[t], sh->solid, I);
                }
            };
            bgBaked.Bake(h, drawStatic);
        }

        // Kompakt disk dokularını bir kez fırınla (çalışma zamanında SIFIR PushLayer!)
        void BakeDiskBitmaps(const AetherHostApi* h)
        {
            float R = baseR;
            AetherColor3 cCore = Hex(cfg.colCore);
            AetherColor3 cMid = Hex(cfg.colMid);
            AetherColor3 cOuter = Hex(cfg.colOuter);
            AetherColor3 cEdge = Hex(cfg.colEdge);
            AetherColor3 cDeep = Lerp(cEdge, { 0.05f, 0.02f, 0.09f }, 0.72f);

            // DIP başına en çok 1 piksel: yumuşak plazmada 4x daha az VRAM, görsel olarak ayırt edilmez
            float k = fminf(1.f, h->scale * h->renderK);

            // 1. Arka plaka (korona + üst/alt merceklenme + arka yığılma diski)
            if (!backPlate)
            {
                backHalfW = R * 5.05f;
                backHalfH = R * 2.65f;
                float bw = backHalfW * 2.f, bh = backHalfH * 2.f;
                ID2D1BitmapRenderTarget* rt = nullptr;
                if (SUCCEEDED(h->rt->CreateCompatibleRenderTarget(
                        D2D1::SizeF(bw, bh),
                        D2D1::SizeU(static_cast<UINT32>(bw * k + 0.5f), static_cast<UINT32>(bh * k + 0.5f)),
                        &rt)))
                {
                    AetherHostApi tmp = *h;
                    tmp.rt = rt;
                    tmp.dc1 = nullptr;
                    const AetherHostApi* sh = &tmp;

                    rt->BeginDraw();
                    rt->Clear(D2D1::ColorF(0, 0, 0, 0));
                    rt->SetTransform(D2D1::Matrix3x2F::Translation(backHalfW, backHalfH));

                    // Geniş dış korona
                    auto* corona = RadialStops(sh, {
                        { 0.00f, CF(cMid, 0.36f) },
                        { 0.28f, CF(cOuter, 0.19f) },
                        { 0.58f, CF(cEdge, 0.06f) },
                        { 1.00f, CF(cDeep, 0.00f) },
                    });
                    FillGlow(sh, corona, -R * 0.18f, 0.f, R * 4.85f, R * 2.55f);
                    SafeRelease(corona);

                    auto* dopCool = Radial(sh, Hex(0x0c030a), 0.36f);

                    // Üst merceklenme kuşağı (tek seferlik eksene hizalı kırpma!)
                    rt->PushAxisAlignedClip(D2D1::RectF(-backHalfW, -backHalfH, backHalfW, 0.5f), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                    auto* lensUp = RadialStops(sh, {
                        { 0.46f, CF(cCore, 0.00f) },
                        { 0.49f, CF(cCore, 0.96f) },
                        { 0.54f, CF(cMid, 0.74f) },
                        { 0.64f, CF(cOuter, 0.42f) },
                        { 0.77f, CF(cEdge, 0.16f) },
                        { 0.90f, CF(cDeep, 0.04f) },
                        { 1.00f, CF(cDeep, 0.00f) },
                    });
                    FillGlow(sh, lensUp, -R * 0.04f, -R * 0.02f, R * 2.08f, R * 2.02f);
                    SafeRelease(lensUp);
                    FillGlow(sh, dopCool, R * 1.25f, -R * 0.85f, R * 1.45f, R * 1.45f);

                    // Arka yığılma diski (sürekli plazma + halkalar)
                    auto* diskSheet = RadialStops(sh, {
                        { 0.21f, CF(Lighten(cCore, 0.35f), 0.00f) },
                        { 0.24f, CF(Lighten(cCore, 0.25f), 0.96f) },
                        { 0.32f, CF(cMid, 0.86f) },
                        { 0.45f, CF(cOuter, 0.64f) },
                        { 0.62f, CF(Lerp(cOuter, cEdge, 0.55f), 0.36f) },
                        { 0.80f, CF(cEdge, 0.14f) },
                        { 0.93f, CF(cDeep, 0.04f) },
                        { 1.00f, CF(cDeep, 0.00f) },
                    });
                    if (diskSheet) { diskSheet->SetOpacity(0.80f); FillGlow(sh, diskSheet, 0.f, 0.f, R * 4.45f, R * 4.45f * kDiskFlat); }
                    DrawBakedPlasmaRings(sh, false);
                    FillGlow(sh, dopCool, R * 2.25f, 0.f, R * 2.3f, R * 0.85f);
                    rt->PopAxisAlignedClip();

                    // Alt merceklenme kuşağı
                    rt->PushAxisAlignedClip(D2D1::RectF(-backHalfW, -0.5f, backHalfW, backHalfH), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                    auto* lensDn = RadialStops(sh, {
                        { 0.62f, CF(cCore, 0.00f) },
                        { 0.65f, CF(Lerp(cCore, cMid, 0.35f), 0.80f) },
                        { 0.72f, CF(cOuter, 0.46f) },
                        { 0.84f, CF(cEdge, 0.16f) },
                        { 1.00f, CF(cDeep, 0.00f) },
                    });
                    FillGlow(sh, lensDn, -R * 0.03f, R * 0.02f, R * 1.56f, R * 1.50f);
                    SafeRelease(lensDn);
                    rt->PopAxisAlignedClip();

                    SafeRelease(diskSheet);
                    SafeRelease(dopCool);

                    HRESULT hr = rt->EndDraw();
                    if (SUCCEEDED(hr)) rt->GetBitmap(&backPlate);
                    rt->Release();
                }
            }

            // 2. Ön yığılma diski (yalnızca y >= -0.5, yüksek verimli şerit)
            if (!frontDisk)
            {
                frontHalfW = R * 4.85f;
                frontTop = -R * 0.62f;
                frontBot = R * 1.15f;
                float fw = frontHalfW * 2.f, fh = frontBot - frontTop;
                ID2D1BitmapRenderTarget* rt = nullptr;
                if (SUCCEEDED(h->rt->CreateCompatibleRenderTarget(
                        D2D1::SizeF(fw, fh),
                        D2D1::SizeU(static_cast<UINT32>(fw * k + 0.5f), static_cast<UINT32>(fh * k + 0.5f)),
                        &rt)))
                {
                    AetherHostApi tmp = *h;
                    tmp.rt = rt;
                    tmp.dc1 = nullptr;
                    const AetherHostApi* sh = &tmp;

                    rt->BeginDraw();
                    rt->Clear(D2D1::ColorF(0, 0, 0, 0));
                    rt->SetTransform(D2D1::Matrix3x2F::Translation(frontHalfW, -frontTop));

                    rt->PushAxisAlignedClip(D2D1::RectF(-frontHalfW, -0.5f, frontHalfW, frontBot), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                    auto* diskSheet = RadialStops(sh, {
                        { 0.21f, CF(Lighten(cCore, 0.35f), 0.00f) },
                        { 0.24f, CF(Lighten(cCore, 0.25f), 0.96f) },
                        { 0.32f, CF(cMid, 0.86f) },
                        { 0.45f, CF(cOuter, 0.64f) },
                        { 0.62f, CF(Lerp(cOuter, cEdge, 0.55f), 0.36f) },
                        { 0.80f, CF(cEdge, 0.14f) },
                        { 0.93f, CF(cDeep, 0.04f) },
                        { 1.00f, CF(cDeep, 0.00f) },
                    });
                    if (diskSheet) { diskSheet->SetOpacity(0.94f); FillGlow(sh, diskSheet, 0.f, 0.f, R * 4.45f, R * 4.45f * kDiskFlat); }
                    SafeRelease(diskSheet);

                    DrawBakedPlasmaRings(sh, true);

                    auto* dopCool = Radial(sh, Hex(0x0c030a), 0.34f);
                    FillGlow(sh, dopCool, R * 2.25f, 0.f, R * 2.3f, R * 0.85f);
                    SafeRelease(dopCool);
                    rt->PopAxisAlignedClip();

                    // Sol taraftaki göreli Doppler sıcak parlaması + ince anamorfik mercek parıltısı
                    auto* dopHot = RadialStops(sh, {
                        { 0.00f, CF(Lighten(cCore, 0.35f), 0.62f) },
                        { 0.32f, CF(cMid, 0.26f) },
                        { 0.68f, CF(cOuter, 0.06f) },
                        { 1.00f, CF(cOuter, 0.00f) },
                    });
                    FillGlow(sh, dopHot, -R * 1.48f, R * 0.08f, R * 1.95f, R * 0.58f);
                    SafeRelease(dopHot);

                    auto* flare = LinBrush(sh, -R * 4.5f, 0, R * 4.5f, 0, {
                        { 0.00f, CF(cOuter, 0.00f) },
                        { 0.24f, CF(cMid, 0.22f) },
                        { 0.38f, CF(Lighten(cCore, 0.3f), 0.38f) },
                        { 0.62f, CF(cOuter, 0.14f) },
                        { 1.00f, CF(cEdge, 0.00f) },
                    });
                    if (flare)
                    {
                        flare->SetOpacity(0.40f);
                        float fy = R * 0.22f, fhh = fmaxf(1.4f, R * 0.024f);
                        rt->FillRectangle(D2D1::RectF(-R * 4.5f, fy - fhh, R * 4.5f, fy + fhh), flare);
                        flare->Release();
                    }

                    HRESULT hr = rt->EndDraw();
                    if (SUCCEEDED(hr)) rt->GetBitmap(&frontDisk);
                    rt->Release();
                }
            }

            if (!photonGrad)
            {
                photonGrad = LinBrush(h, -R * 2.4f, 0, R * 2.4f, 0, {
                    { 0.00f, CF(cMid, 0.35f) },
                    { 0.28f, CF(Lighten(cCore, 0.45f), 1.00f) },
                    { 0.55f, CF(cMid, 0.86f) },
                    { 0.82f, CF(cOuter, 0.56f) },
                    { 1.00f, CF(cEdge, 0.16f) },
                });
            }
        }

        // Açıyla sıralanmış Kepler plazma yayları (sin(ang) < 0: arka yarı, >= 0: ön yarı — sıfır kırpma!)
        void DrawOrbitArcs(const AetherHostApi* h, bool frontHalf, float bassF) const
        {
            float R = baseR;
            AetherColor3 cCore = Hex(cfg.colCore);
            AetherColor3 cMid = Hex(cfg.colMid);
            AetherColor3 cOuter = Hex(cfg.colOuter);
            float alphaBoost = 1.f + bassF * 0.28f;

            for (const auto& a : arcs)
            {
                float sMid = sinf(a.ang);
                bool isFront = (sMid >= 0.f);
                if (isFront != frontHalf) continue;

                // Ufuk çizgisine çok yakın yayları yumuşakça sönümle ki çekirdek kenarında keskin sıçrama olmasın
                float x0 = cosf(a.ang) * a.rad;
                float y0 = sMid * a.rad * kDiskFlat;
                float dop = Clampf(0.66f - x0 / (R * 4.2f), 0.22f, 1.0f);
                float alpha = fminf(1.f, a.alpha * (frontHalf ? 1.0f : 0.62f) * dop * alphaBoost);

                h->solid->SetColor(a.band == 0 ? CF(cCore, alpha)
                                               : (a.band == 1 ? CF(cMid, alpha * 0.90f)
                                                              : CF(cOuter, alpha * 0.72f)));

                // 3 segmentli eğik plazma yayı (gerçek kavisli yörünge hissi, ultra hafif!)
                int segs = (a.span > 0.15f) ? 3 : 1;
                float px = x0, py = y0;
                for (int s = 1; s <= segs; s++)
                {
                    float ang = a.ang - a.span * (static_cast<float>(s) / segs);
                    float nx = cosf(ang) * a.rad;
                    float ny = sinf(ang) * a.rad * kDiskFlat;
                    h->rt->DrawLine(Point2F(px, py), Point2F(nx, ny), h->solid, a.width, h->roundCap);
                    px = nx;
                    py = ny;
                }
            }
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
        if (g) { self->ReleaseShapes(); self->arcs.clear(); }
        if (b) self->ReleaseDevice();
    }

    void PlgOnExit(void* inst)
    {
        static_cast<BlackHoleInst*>(inst)->ReleaseAll();
    }

    void PlgOnResize(void* inst, const AetherHostApi*)
    {
        static_cast<BlackHoleInst*>(inst)->ReleaseAll();
    }

    void PlgOnDeviceLost(void* inst)
    {
        auto* self = static_cast<BlackHoleInst*>(inst);
        self->ReleaseDevice();
        for (auto& s : self->lensedStars) s.ReleaseRealization();
    }

    void PlgOnConfigReload(void* inst, const AetherHostApi* h)
    {
        auto* self = static_cast<BlackHoleInst*>(inst);
        bool g = false, b = false;
        self->ReadSettings(h, g, b);
        if (g) { self->ReleaseShapes(); self->arcs.clear(); }
        if (b) self->ReleaseDevice();
    }

    void PlgUpdate(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* self = static_cast<BlackHoleInst*>(inst);
        if (self->arcs.empty() || fabsf(self->builtW - h->W) > 1.f || fabsf(self->builtH - h->H) > 1.f)
            self->BuildGeometryAndArcs(h);

        float bassF = static_cast<float>(fs->bass) * self->cfg.bassReact;
        float speedMul = self->cfg.speed * (1.f + bassF * 0.95f + fs->mAct * 0.35f);

        for (auto& a : self->arcs)
        {
            a.ang += a.spd * fs->dt * speedMul;
            if (a.ang > 6.2831853f) a.ang -= 6.2831853f;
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
        if (self->arcs.empty() || fabsf(self->builtW - h->W) > 1.f || fabsf(self->builtH - h->H) > 1.f)
            self->BuildGeometryAndArcs(h);

        self->BakeBackground(h);
        self->BakeDiskBitmaps(h);

        // 1. Durağan derin uzay + bulutsu + merceklenmiş yıldızlar (1 DrawBitmap)
        if (!self->bgBaked.Draw(h))
            h->rt->Clear(D2D1::ColorF(0.01f, 0.01f, 0.03f, 1.f));

        // 2. Kırpışan parlak yıldızlar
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

        // Fare paralaksı ve müzik bası
        float px = fs->mAct * (fs->mx - h->W * 0.5f) / h->W;
        float py = fs->mAct * (fs->my - h->H * 0.5f) / h->H;
        float cx = self->baseCx - px * 28.f;
        float cy = self->baseCy - py * 18.f;
        float R = self->baseR;
        float tiltDeg = self->cfg.tilt + px * 6.5f;
        float bassF = static_cast<float>(fs->bass) * self->cfg.bassReact;
        float pulse = 1.f + bassF * 0.08f;

        auto diskXform = D2D1::Matrix3x2F::Rotation(tiltDeg) * D2D1::Matrix3x2F::Translation(cx, cy);
        h->rt->SetTransform(diskXform);

        // 3. Arka plaka: korona + üst/alt merceklenme + arka yığılma diski (1 DrawBitmap, SIFIR PushLayer!)
        if (self->backPlate)
        {
            float bw = self->backHalfW * pulse;
            float bh = self->backHalfH * pulse;
            h->rt->DrawBitmap(self->backPlate,
                              D2D1::RectF(-bw, -bh, bw, bh),
                              fminf(1.f, 0.94f + bassF * 0.14f),
                              D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        }

        // 4. Dönen plazma yayları (arka yarı: sin(ang) < 0)
        self->DrawOrbitArcs(h, false, bassF);

        // 5. Olay Ufku Gölgesi (saf siyah çekirdek) + keskin ince Foton Halkası
        h->solid->SetColor(D2D1::ColorF(0.f, 0.f, 0.f, 1.f));
        h->rt->FillEllipse(D2D1::Ellipse(Point2F(0, 0), R, R), h->solid);
        if (self->photonGrad)
        {
            self->photonGrad->SetOpacity(fminf(1.f, 0.96f + bassF * 0.25f));
            h->rt->DrawEllipse(D2D1::Ellipse(Point2F(0, 0), R * 1.008f, R * 1.008f),
                               self->photonGrad, fmaxf(1.4f, 2.0f * (R / 140.f)));
        }
        h->solid->SetColor(CF(Hex(self->cfg.colCore), fminf(1.f, 0.52f + bassF * 0.28f)));
        h->rt->DrawEllipse(D2D1::Ellipse(Point2F(0, 0), R * 1.002f, R * 1.002f), h->solid, 1.0f);

        // 6. Ön yığılma diski + Doppler parlaması + mercek parıltısı (1 DrawBitmap, SIFIR PushLayer!)
        if (self->frontDisk)
        {
            float fw = self->frontHalfW * pulse;
            float ft = self->frontTop * pulse;
            float fb = self->frontBot * pulse;
            h->rt->DrawBitmap(self->frontDisk,
                              D2D1::RectF(-fw, ft, fw, fb),
                              fminf(1.f, 0.96f + bassF * 0.14f),
                              D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        }

        // 7. Dönen plazma yayları (ön yarı: sin(ang) >= 0)
        self->DrawOrbitArcs(h, true, bassF);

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
