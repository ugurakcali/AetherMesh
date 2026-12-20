// AetherMesh Eklentisi: Sıvı İpek (Ultra-Smooth Aurora Silk — Lüks Minimal Sürüm)
// 160 noktalı kadifemsi dalgalar, yumuşak saten parlaklık ve çok sakin nefes alan akış.

#include "sdk/aether_plugin_helpers.h"
#include <cmath>
#include <vector>

using namespace AetherSdk;

namespace
{
    constexpr int kWaveCount = 5;

    struct Settings
    {
        float speed = 0.42f;
        float amplitude = 0.90f;
        float bassReact = 0.70f;
        uint32_t colBg1 = 0x05040f;
        uint32_t colBg2 = 0x071324;
        uint32_t col1 = 0x7c5cff;
        uint32_t col2 = 0x22d3ee;
        uint32_t col3 = 0xe86ad0;
    };

    struct SilkInst
    {
        Settings cfg;
        BakedLayer bgBaked;
        ID2D1LinearGradientBrush* fills[kWaveCount] = {};
        ID2D1LinearGradientBrush* sheen[kWaveCount] = {};
        float builtW = 0.f, builtH = 0.f;

        void ReadSettings(const AetherHostApi* h, bool& cDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 0.42f), 0.08f, 3.0f);
            next.amplitude = Clampf(h->GetFloat(h->configCtx, "amplitude", 0.90f), 0.2f, 2.2f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 0.70f), 0.0f, 3.0f);
            next.colBg1 = h->GetHex(h->configCtx, "color_bg_top", 0x05040f);
            next.colBg2 = h->GetHex(h->configCtx, "color_bg_bot", 0x071324);
            next.col1 = h->GetHex(h->configCtx, "color_1", 0x7c5cff);
            next.col2 = h->GetHex(h->configCtx, "color_2", 0x22d3ee);
            next.col3 = h->GetHex(h->configCtx, "color_3", 0xe86ad0);
            cDirty = (next.colBg1 != cfg.colBg1) || (next.colBg2 != cfg.colBg2) ||
                     (next.col1 != cfg.col1) || (next.col2 != cfg.col2) || (next.col3 != cfg.col3);
            cfg = next;
        }

        AetherColor3 WaveColor(int w) const
        {
            AetherColor3 c1 = Hex(cfg.col1), c2 = Hex(cfg.col2), c3 = Hex(cfg.col3);
            switch (w)
            {
            case 0: return c1;
            case 1: return Lerp(c1, c2, 0.55f);
            case 2: return c3;
            case 3: return c2;
            default: return Lerp(c2, Hex(0x34d399), 0.45f);
            }
        }

        void ReleaseDevice()
        {
            bgBaked.Release();
            for (auto& b : fills) SafeRelease(b);
            for (auto& b : sheen) SafeRelease(b);
            builtW = builtH = 0.f;
        }

        void EnsureBrushes(const AetherHostApi* h)
        {
            if (fills[0] && sheen[0] && fabsf(builtW - h->W) < 1.f && fabsf(builtH - h->H) < 1.f) return;
            ReleaseDevice();
            builtW = h->W; builtH = h->H;
            for (int w = 0; w < kWaveCount; w++)
            {
                AetherColor3 c = WaveColor(w);
                float baseY = h->H * (0.36f + w * 0.112f);
                fills[w] = LinBrush(h, 0, baseY - h->H * 0.14f, 0, h->H, {
                    { 0.00f, CF(c, 0.24f) },
                    { 0.28f, CF(c, 0.12f) },
                    { 0.70f, CF(Lerp(c, Hex(cfg.colBg2), 0.65f), 0.04f) },
                    { 1.00f, CF(Hex(cfg.colBg2), 0.00f) }
                });
                sheen[w] = LinBrush(h, 0, 0, h->W, 0, {
                    { 0.00f, CF(c, 0.18f) },
                    { 0.30f, CF(Lighten(c, 0.45f), 0.85f) },
                    { 0.55f, CF(Lighten(c, 0.25f), 0.55f) },
                    { 0.80f, CF(Lighten(c, 0.50f), 0.80f) },
                    { 1.00f, CF(c, 0.16f) }
                });
            }
        }

        void BakeBg(const AetherHostApi* h)
        {
            auto drawBg = [&](const AetherHostApi* sh) {
                auto* bg = LinBrush(sh, 0, 0, sh->W * 0.85f, sh->H, {
                    { 0.0f, CF(Hex(cfg.colBg1), 1.f) },
                    { 0.6f, CF(Lerp(Hex(cfg.colBg1), Hex(cfg.colBg2), 0.6f), 1.f) },
                    { 1.0f, CF(Hex(cfg.colBg2), 1.f) }
                });
                if (bg) { sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, sh->H), bg); bg->Release(); }
                auto* g1 = Radial(sh, Hex(cfg.col1), 0.16f);
                auto* g2 = Radial(sh, Hex(cfg.col2), 0.13f);
                auto* g3 = Radial(sh, Hex(cfg.col3), 0.09f);
                FillGlow(sh, g1, sh->W * 0.22f, sh->H * 0.32f, sh->W * 0.52f, sh->H * 0.48f);
                FillGlow(sh, g2, sh->W * 0.80f, sh->H * 0.62f, sh->W * 0.50f, sh->H * 0.48f);
                FillGlow(sh, g3, sh->W * 0.50f, sh->H * 0.50f, sh->W * 0.42f, sh->H * 0.36f);
                SafeRelease(g1); SafeRelease(g2); SafeRelease(g3);
            };
            bgBaked.Bake(h, drawBg);
        }
    };

    void* PlgCreate(const AetherHostApi* h) { auto* s = new SilkInst(); bool c = false; s->ReadSettings(h, c); return s; }
    void PlgDestroy(void* inst) { auto* s = static_cast<SilkInst*>(inst); if (s) { s->ReleaseDevice(); delete s; } }
    void PlgOnEnter(void* inst, const AetherHostApi* h) { auto* s = static_cast<SilkInst*>(inst); bool c = false; s->ReadSettings(h, c); if (c) s->ReleaseDevice(); }
    void PlgOnExit(void* inst) { static_cast<SilkInst*>(inst)->ReleaseDevice(); }
    void PlgOnResize(void* inst, const AetherHostApi*) { static_cast<SilkInst*>(inst)->ReleaseDevice(); }
    void PlgOnDeviceLost(void* inst) { static_cast<SilkInst*>(inst)->ReleaseDevice(); }
    void PlgOnConfigReload(void* inst, const AetherHostApi* h) { auto* s = static_cast<SilkInst*>(inst); bool c = false; s->ReadSettings(h, c); if (c) s->ReleaseDevice(); }

    void PlgDraw(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<SilkInst*>(inst);
        s->EnsureBrushes(h);
        s->BakeBg(h);
        if (!s->bgBaked.Draw(h)) h->rt->Clear(CF(Hex(s->cfg.colBg1), 1.f));

        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        float ft = static_cast<float>(fs->t) * s->cfg.speed;
        // Ultra pürüzsüz eğri: 160 nokta + sakin frekanslar
        constexpr int kPts = 160;
        std::vector<D2D1_POINT_2F> curve(kPts + 1);

        for (int w = 0; w < kWaveCount; w++)
        {
            float baseY = h->H * (0.36f + w * 0.112f);
            float amp = (h->H * 0.052f + w * h->H * 0.011f) * s->cfg.amplitude * (1.f + bassF * 0.55f);
            float mxU = fs->mx / h->W, myOff = (fs->my / h->H - 0.5f) * h->H * 0.18f;

            for (int i = 0; i <= kPts; i++)
            {
                float u = i / static_cast<float>(kPts);
                float y = baseY +
                          sinf(u * 3.4f + ft * (0.42f + w * 0.09f) + w * 1.5f) * amp +
                          cosf(u * 6.2f - ft * 0.28f + w * 0.9f) * (amp * 0.34f) +
                          sinf(u * 1.9f + ft * 0.18f - w * 0.7f) * (amp * 0.25f);
                if (fs->mAct > 0.f)
                {
                    float dx = (u - mxU) * 3.8f;
                    y += myOff * expf(-dx * dx) * fs->mAct;
                }
                curve[static_cast<size_t>(i)] = Point2F(u * h->W, y);
            }

            // İpek dolgu katmanı
            ID2D1GeometrySink* sink = nullptr;
            ID2D1PathGeometry* fillGeo = NewPath(h, &sink);
            if (fillGeo && s->fills[w])
            {
                sink->BeginFigure(curve[0], D2D1_FIGURE_BEGIN_FILLED);
                sink->AddLines(curve.data() + 1, kPts);
                sink->AddLine(Point2F(h->W, h->H));
                sink->AddLine(Point2F(0.f, h->H));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->Close(); sink->Release();
                h->rt->FillGeometry(fillGeo, s->fills[w]);
            }
            SafeRelease(fillGeo);

            // Çok katmanlı saten parlaklık (geniş yumuşak hale + ince net kenar)
            ID2D1PathGeometry* lineGeo = NewPath(h, &sink);
            if (lineGeo && s->sheen[w])
            {
                sink->BeginFigure(curve[0], D2D1_FIGURE_BEGIN_HOLLOW);
                sink->AddLines(curve.data() + 1, kPts);
                sink->EndFigure(D2D1_FIGURE_END_OPEN);
                sink->Close(); sink->Release();

                float shift = sinf(ft * 0.32f + w * 1.1f) * h->W * 0.18f;
                s->sheen[w]->SetTransform(D2D1::Matrix3x2F::Translation(shift, 0.f));

                s->sheen[w]->SetOpacity(0.11f + bassF * 0.08f);
                h->rt->DrawGeometry(lineGeo, s->sheen[w], 18.0f);
                s->sheen[w]->SetOpacity(0.24f + bassF * 0.10f);
                h->rt->DrawGeometry(lineGeo, s->sheen[w], 6.0f);
                s->sheen[w]->SetOpacity(0.88f);
                h->rt->DrawGeometry(lineGeo, s->sheen[w], 1.4f);

                s->sheen[w]->SetTransform(D2D1::Matrix3x2F::Identity());
                lineGeo->Release();
            }
            else SafeRelease(lineGeo);
        }
    }

    const AetherSceneDesc kDesc = {
        AETHER_PLUGIN_API_VERSION, sizeof(AetherSceneDesc),
        L"silk_waves", L"Sıvı İpek", AETHER_SCENE_NONE,
        PlgCreate, PlgDestroy, PlgOnEnter, PlgOnExit, PlgOnResize,
        PlgOnDeviceLost, nullptr, PlgOnConfigReload, nullptr, PlgDraw, nullptr
    };
}

AETHER_PLUGIN_EXPORT const AetherSceneDesc* AetherGetScene(uint32_t hostApiVersion)
{
    return (hostApiVersion == AETHER_PLUGIN_API_VERSION) ? &kDesc : nullptr;
}
