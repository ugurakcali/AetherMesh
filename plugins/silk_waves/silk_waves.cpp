// AetherMesh Eklentisi: Sıvı İpek Dalgalar (Liquid Silk)
// Minimal, yüksek kontrastlı katmanlı neon şerit dalgaları.

#include "sdk/aether_plugin_helpers.h"
#include <cmath>
#include <vector>

using namespace AetherSdk;

namespace
{
    constexpr int kWaveCount = 5;

    struct Settings
    {
        float speed = 1.0f;
        float amplitude = 1.0f;
        float bassReact = 1.0f;
        uint32_t colBg1 = 0x070518;
        uint32_t colBg2 = 0x051728;
        uint32_t col1 = 0x8b5cf6;
        uint32_t col2 = 0x22d3ee;
        uint32_t col3 = 0xf472b6;
    };

    struct SilkInst
    {
        Settings cfg;
        BakedLayer bgBaked;
        ID2D1LinearGradientBrush* fills[kWaveCount] = {};
        float builtW = 0.f, builtH = 0.f;

        void ReadSettings(const AetherHostApi* h, bool& cDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 1.0f), 0.1f, 3.0f);
            next.amplitude = Clampf(h->GetFloat(h->configCtx, "amplitude", 1.0f), 0.25f, 2.2f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 1.0f), 0.0f, 3.0f);
            next.colBg1 = h->GetHex(h->configCtx, "color_bg_top", 0x070518);
            next.colBg2 = h->GetHex(h->configCtx, "color_bg_bot", 0x051728);
            next.col1 = h->GetHex(h->configCtx, "color_1", 0x8b5cf6);
            next.col2 = h->GetHex(h->configCtx, "color_2", 0x22d3ee);
            next.col3 = h->GetHex(h->configCtx, "color_3", 0xf472b6);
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
            case 1: return c2;
            case 2: return c3;
            case 3: return Lerp(c2, Hex(0x34d399), 0.55f);
            default: return Lerp(c1, c2, 0.35f);
            }
        }

        void ReleaseDevice()
        {
            bgBaked.Release();
            for (auto& b : fills) SafeRelease(b);
            builtW = builtH = 0.f;
        }

        void EnsureBrushes(const AetherHostApi* h)
        {
            if (fills[0] && fabsf(builtW - h->W) < 1.f && fabsf(builtH - h->H) < 1.f) return;
            ReleaseDevice();
            builtW = h->W; builtH = h->H;
            for (int w = 0; w < kWaveCount; w++)
            {
                AetherColor3 c = WaveColor(w);
                float baseY = h->H * (0.34f + w * 0.115f);
                fills[w] = LinBrush(h, 0, baseY - 120.f, 0, h->H, {
                    { 0.00f, CF(c, 0.28f) },
                    { 0.45f, CF(c, 0.11f) },
                    { 1.00f, CF(c, 0.00f) }
                });
            }
        }

        void BakeBg(const AetherHostApi* h)
        {
            auto drawBg = [&](const AetherHostApi* sh) {
                auto* bg = LinBrush(sh, 0, 0, sh->W, sh->H, {
                    { 0.f, CF(Hex(cfg.colBg1), 1.f) },
                    { 1.f, CF(Hex(cfg.colBg2), 1.f) }
                });
                if (bg) { sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, sh->H), bg); bg->Release(); }
                auto* g1 = Radial(sh, Hex(cfg.col1), 0.12f);
                auto* g2 = Radial(sh, Hex(cfg.col2), 0.10f);
                FillGlow(sh, g1, sh->W * 0.25f, sh->H * 0.35f, sh->W * 0.48f, sh->H * 0.45f);
                FillGlow(sh, g2, sh->W * 0.78f, sh->H * 0.62f, sh->W * 0.46f, sh->H * 0.45f);
                SafeRelease(g1); SafeRelease(g2);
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
        constexpr int kPts = 64;
        std::vector<D2D1_POINT_2F> curve(kPts + 1);

        for (int w = 0; w < kWaveCount; w++)
        {
            float baseY = h->H * (0.34f + w * 0.115f);
            float amp = (h->H * 0.055f + w * h->H * 0.012f) * s->cfg.amplitude * (1.f + bassF * 0.72f);
            float mxU = fs->mx / h->W, myOff = (fs->my / h->H - 0.5f) * h->H * 0.24f;

            for (int i = 0; i <= kPts; i++)
            {
                float u = i / static_cast<float>(kPts);
                float y = baseY +
                          sinf(u * 4.4f + ft * (0.48f + w * 0.11f) + w * 1.45f) * amp +
                          cosf(u * 8.6f - ft * 0.34f + w * 0.8f) * (amp * 0.36f);
                if (fs->mAct > 0.f)
                {
                    float dx = (u - mxU) * 4.2f;
                    y += myOff * expf(-dx * dx) * fs->mAct;
                }
                curve[static_cast<size_t>(i)] = Point2F(u * h->W, y);
            }

            // İpek dolgu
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

            // Parlak neon sırt çizgisi
            ID2D1PathGeometry* lineGeo = NewPath(h, &sink);
            if (lineGeo)
            {
                sink->BeginFigure(curve[0], D2D1_FIGURE_BEGIN_HOLLOW);
                sink->AddLines(curve.data() + 1, kPts);
                sink->EndFigure(D2D1_FIGURE_END_OPEN);
                sink->Close(); sink->Release();

                AetherColor3 c = s->WaveColor(w);
                h->solid->SetColor(CF(c, 0.22f + bassF * 0.16f));
                h->rt->DrawGeometry(lineGeo, h->solid, 6.0f);
                h->solid->SetColor(CF(Lighten(c, 0.30f), 0.90f));
                h->rt->DrawGeometry(lineGeo, h->solid, 1.8f);
                lineGeo->Release();
            }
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
