// AetherMesh Eklentisi: Kuzey Işıkları (Aurora)
#include "sdk/aether_sky_helpers.h"
#include <cmath>

using namespace AetherSdk;

namespace
{
    struct Settings
    {
        float speed = 1.0f;
        float bassReact = 1.0f;
        uint32_t col1 = 0x58ffb4;
        uint32_t col2 = 0x2de0d0;
        uint32_t col3 = 0xa070ff;
    };

    struct AuroraInst
    {
        Settings cfg;
        Starfield stars;
        Shape mb, rb, trees;
        BakedLayer baked;
        ID2D1LinearGradientBrush *auSky = nullptr, *auRib[3] = {};
        ID2D1RadialGradientBrush *auGlow = nullptr;
        float builtW = 0.f, builtH = 0.f;

        void ReadSettings(const AetherHostApi* h, bool& cDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 1.0f), 0.1f, 3.0f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 1.0f), 0.0f, 3.0f);
            next.col1 = h->GetHex(h->configCtx, "color_1", 0x58ffb4);
            next.col2 = h->GetHex(h->configCtx, "color_2", 0x2de0d0);
            next.col3 = h->GetHex(h->configCtx, "color_3", 0xa070ff);
            cDirty = (next.col1 != cfg.col1) || (next.col2 != cfg.col2) || (next.col3 != cfg.col3);
            cfg = next;
        }

        void ReleaseBrushes() { SafeRelease(auSky); for (auto& b : auRib) SafeRelease(b); SafeRelease(auGlow); baked.Release(); }
        void ReleaseAll() { ReleaseBrushes(); stars.ReleaseAll(); mb.ReleaseAll(); rb.ReleaseAll(); trees.ReleaseAll(); builtW = builtH = 0.f; }

        void AuroraAt(const AetherHostApi* h, const AetherFrameState* fs, float x, int r, float& yb, float& hh) const
        {
            float ft = static_cast<float>(fs->t) * cfg.speed;
            float n1 = sinf(x * 0.0032f + ft * 0.10f + r * 1.7f) * 0.55f +
                       sinf(x * 0.0087f - ft * 0.16f + r * 0.9f) * 0.30f +
                       sinf(x * 0.019f + ft * 0.27f + r) * 0.15f;
            yb = h->H * (0.40f + 0.06f * r) + n1 * h->H * 0.07f;
            float n2 = 0.55f + 0.30f * sinf(x * 0.0052f - ft * 0.08f + r * 2.3f) +
                       0.15f * sinf(x * 0.013f + ft * 0.21f + r * 4.1f);
            if (fs->mAct > 0.f) { float d = (x - fs->mx) / 220.f; n2 += 0.45f * fs->mAct * expf(-d * d); }
            n2 *= 1.f + static_cast<float>(fs->bass) * cfg.bassReact * 0.6f;
            hh = h->H * (0.24f - 0.04f * r) * Clampf(n2, 0.12f, 1.5f);
        }

        void BuildTrees(const AetherHostApi* h, float gy)
        {
            Rng rng(0x7EE5u);
            ID2D1GeometrySink* s = nullptr;
            ID2D1PathGeometry* g = NewPath(h, &s);
            if (!g) return;
            s->SetFillMode(D2D1_FILL_MODE_WINDING);
            s->BeginFigure(Point2F(-10.f, h->H + 10.f), D2D1_FIGURE_BEGIN_FILLED);
            for (int i = 0; i <= 40; i++)
                s->AddLine(Point2F(-10.f + (h->W + 20.f) * i / 40.f, gy + sinf(i * 0.7f) * 6.f + sinf(i * 1.9f) * 3.f));
            s->AddLine(Point2F(h->W + 10.f, h->H + 10.f));
            s->EndFigure(D2D1_FIGURE_END_CLOSED);
            for (float x = -10.f; x < h->W + 10.f; x += 6.f + rng.Next() * 14.f)
            {
                float u = x / h->W, edge = powf(fabsf(2.f * u - 1.f), 2.f);
                float th = (14.f + rng.Next() * 30.f) * (0.6f + 1.6f * edge), tw = th * (0.28f + rng.Next() * 0.08f), by = gy + 10.f;
                for (int k = 0; k < 3; k++)
                {
                    float y0 = by - th * (0.15f + 0.28f * k), y1 = y0 - th * 0.55f, hw = tw * (1.f - 0.25f * k);
                    s->BeginFigure(Point2F(x - hw, y0), D2D1_FIGURE_BEGIN_FILLED);
                    s->AddLine(Point2F(x, y1)); s->AddLine(Point2F(x + hw, y0));
                    s->EndFigure(D2D1_FIGURE_END_CLOSED);
                }
                s->BeginFigure(Point2F(x - 1.f, by), D2D1_FIGURE_BEGIN_FILLED);
                s->AddLine(Point2F(x - 1.f, by - th * 0.2f)); s->AddLine(Point2F(x + 1.f, by - th * 0.2f)); s->AddLine(Point2F(x + 1.f, by));
                s->EndFigure(D2D1_FIGURE_END_CLOSED);
            }
            s->Close(); s->Release();
            trees.ReleaseAll(); trees.geo = g; trees.filled = true;
        }
    };

    void* PlgCreate(const AetherHostApi* h) { auto* s = new AuroraInst(); bool c = false; s->ReadSettings(h, c); return s; }
    void PlgDestroy(void* inst) { auto* s = static_cast<AuroraInst*>(inst); if (s) { s->ReleaseAll(); delete s; } }
    void PlgOnEnter(void* inst, const AetherHostApi* h) { auto* s = static_cast<AuroraInst*>(inst); bool c = false; s->ReadSettings(h, c); if (c) s->ReleaseBrushes(); s->stars.Reset(h->Now()); }
    void PlgOnExit(void* inst) { static_cast<AuroraInst*>(inst)->ReleaseAll(); }
    void PlgOnResize(void* inst, const AetherHostApi*) { static_cast<AuroraInst*>(inst)->ReleaseAll(); }
    void PlgOnDeviceLost(void* inst)
    {
        auto* s = static_cast<AuroraInst*>(inst);
        s->ReleaseBrushes(); s->stars.ReleaseRealization();
        s->mb.ReleaseRealization(); s->rb.ReleaseRealization(); s->trees.ReleaseRealization();
    }
    void PlgOnConfigReload(void* inst, const AetherHostApi* h) { auto* s = static_cast<AuroraInst*>(inst); bool c = false; s->ReadSettings(h, c); if (c) s->ReleaseBrushes(); }

    void PlgDraw(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<AuroraInst*>(inst);
        const unsigned c0[3] = { s->cfg.col1, s->cfg.col2, s->cfg.col3 };
        const unsigned c1[3] = { 0x2be0c8, 0x6a8cff, 0xff6ad5 };
        float hy = h->H * 0.80f;

        if (!s->stars.staticStars.geo || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f)
        {
            s->builtW = h->W; s->builtH = h->H;
            s->stars.Build(h, 240, hy * 0.85f, 0xA11CEu);
            BuildRidge(h, s->mb, &s->rb, hy, h->H * 0.18f, 0x5EED5u, false, 1.1f);
            s->BuildTrees(h, hy + h->H * 0.06f);
        }
        if (!s->auSky)
        {
            s->auSky = LinBrush(h, 0, 0, 0, hy, { GS(0.f, 0x010309, 1.f), GS(0.55f, 0x03101f, 1.f), GS(1.f, 0x0a2836, 1.f) });
            for (int r = 0; r < 3; r++)
            {
                float mean = h->H * (0.40f + 0.06f * r), bot = mean + h->H * 0.07f;
                float top = mean - h->H * 0.07f - h->H * (0.30f - 0.05f * r) * 1.2f;
                float k = (r == 2) ? 0.45f : 1.f;
                s->auRib[r] = LinBrush(h, 0, bot, 0, top, {
                    GS(0.f, c0[r], 0.f), GS(0.08f, c0[r], 0.30f * k), GS(0.35f, c1[r], 0.10f * k), GS(1.f, c1[r], 0.f)
                });
            }
            s->auGlow = Radial(h, Hex(s->cfg.col1), 0.10f);
        }
        if (!s->auSky) return;

        auto drawStatic = [&](const AetherHostApi* sh) {
            sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, hy + 1.f), s->auSky);
            s->stars.Draw(sh, fs->t, 0.f, 1);
            FillGlow(sh, s->auGlow, sh->W * 0.5f, hy - sh->H * 0.05f, sh->W * 0.7f, sh->H * 0.2f);
            sh->solid->SetColor(CF(Hex(0x0a1626), 1.f)); DrawShape(sh, s->mb, sh->solid, D2D1::Matrix3x2F::Identity());
            sh->solid->SetColor(CF(Hex(0xd8ecff), 0.30f)); DrawShape(sh, s->rb, sh->solid, D2D1::Matrix3x2F::Identity());
            sh->solid->SetColor(CF(Hex(0x01040a), 1.f)); DrawShape(sh, s->trees, sh->solid, D2D1::Matrix3x2F::Identity());
        };
        s->baked.Bake(h, drawStatic);
        if (!s->baked.Draw(h)) drawStatic(h);

        s->stars.Draw(h, fs->t, 0.f, 2);
        s->stars.DrawShootingStar(h, fs->t);

        constexpr int NP = 64;
        D2D1_POINT_2F bot[NP + 1], top[NP + 1];
        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        int skip = h->GetSkipMask ? h->GetSkipMask() : 0;

        for (int r = 2; r >= 0; r--)
        {
            if (!s->auRib[r]) continue;
            for (int i = 0; i <= NP; i++)
            {
                float x = -20.f + (h->W + 40.f) * i / NP, yb = 0.f, hh = 0.f;
                s->AuroraAt(h, fs, x, r, yb, hh);
                bot[i] = Point2F(x, yb); top[NP - i] = Point2F(x, yb - hh);
            }
            ID2D1GeometrySink* sink = nullptr;
            ID2D1PathGeometry* g = NewPath(h, &sink);
            if (!g) continue;
            sink->BeginFigure(bot[0], D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLines(bot + 1, NP); sink->AddLines(top, NP + 1);
            sink->EndFigure(D2D1_FIGURE_END_CLOSED); sink->Close(); sink->Release();
            if (!(skip & 1)) h->rt->FillGeometry(g, s->auRib[r]);
            g->Release();
            if (skip & 2) continue;

            int nr = (r == 0) ? 180 : ((r == 1) ? 120 : 0);
            for (int k = 0; k < 2; k++)
            {
                s->auRib[r]->SetOpacity(k ? 1.f : 0.7f);
                for (int i = k; i < nr; i += 2)
                {
                    float x = h->W * (i + 0.5f) / nr + sinf(i * 12.9898f) * 3.f, yb = 0.f, hh = 0.f;
                    s->AuroraAt(h, fs, x, r, yb, hh);
                    float L = hh * (0.55f + 0.45f * (0.5f + 0.5f * sinf(i * 7.31f + static_cast<float>(fs->t) * 0.6f * s->cfg.speed)));
                    float w = 1.0f + (i % 3 == 0 ? 1.0f : 0.0f);
                    h->rt->FillRectangle(D2D1::RectF(x, yb - L, x + w, yb), s->auRib[r]);
                }
            }
            s->auRib[r]->SetOpacity(1.f);
            if (r < 2)
            {
                h->solid->SetColor(CF(Hex(c0[r]), fminf(1.f, 0.28f * (1.f + bassF))));
                for (int i = 0; i < NP; i += 2) h->rt->DrawLine(bot[i], bot[i + 2], h->solid, 1.6f);
            }
        }
    }

    const AetherSceneDesc kDesc = {
        AETHER_PLUGIN_API_VERSION, sizeof(AetherSceneDesc),
        L"aurora", L"Kuzey Işıkları", AETHER_SCENE_NONE,
        PlgCreate, PlgDestroy, PlgOnEnter, PlgOnExit, PlgOnResize,
        PlgOnDeviceLost, nullptr, PlgOnConfigReload, nullptr, PlgDraw, nullptr
    };
}

AETHER_PLUGIN_EXPORT const AetherSceneDesc* AetherGetScene(uint32_t hostApiVersion)
{
    return (hostApiVersion == AETHER_PLUGIN_API_VERSION) ? &kDesc : nullptr;
}
