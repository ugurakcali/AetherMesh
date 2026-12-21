// AetherMesh Eklentisi: Ateşböcekleri
#include "sdk/aether_plugin_helpers.h"
#include <cmath>
#include <vector>

using namespace AetherSdk;

namespace
{
    struct Fly { float x, y, ang, spd, ph, fr, sz, depth; bool warm; };

    struct Settings
    {
        float speed = 1.0f;
        float density = 1.0f;
        float bassReact = 1.0f;
        uint32_t colWarm = 0xffc46b;
    };

    struct FirefliesInst
    {
        Settings cfg;
        Rng rng{ 0xF12EF11Eu };
        Shape hill[2], moon;
        GlowSprite warmSpr;
        GlowSprite orbSpr[2];
        std::vector<Fly> flies;
        float builtW = 0.f, builtH = 0.f;

        void ReadSettings(const AetherHostApi* h, bool& dDirty, bool& cDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 1.0f), 0.1f, 3.0f);
            next.density = Clampf(h->GetFloat(h->configCtx, "density", 1.0f), 0.4f, 2.5f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 1.0f), 0.0f, 3.0f);
            next.colWarm = h->GetHex(h->configCtx, "color_warm", 0xffc46b);
            dDirty = fabsf(next.density - cfg.density) > 0.01f;
            cDirty = next.colWarm != cfg.colWarm;
            cfg = next;
        }

        void ReleaseAll()
        {
            hill[0].ReleaseAll();
            hill[1].ReleaseAll();
            moon.ReleaseAll();
            warmSpr.Release();
            orbSpr[0].Release();
            orbSpr[1].Release();
            flies.clear();
            builtW = builtH = 0.f;
        }

        void BuildHills(const AetherHostApi* h)
        {
            builtW = h->W; builtH = h->H;
            for (int k = 0; k < 2; k++)
            {
                ID2D1GeometrySink* s = nullptr;
                ID2D1PathGeometry* g = NewPath(h, &s);
                if (!g) return;
                float base = h->H * (k == 0 ? 0.80f : 0.88f);
                float amp = h->H * (k == 0 ? 0.06f : 0.04f);
                s->BeginFigure(Point2F(0, h->H), D2D1_FIGURE_BEGIN_FILLED);
                s->AddLine(Point2F(0, base));
                constexpr int seg = 5;
                for (int i = 0; i < seg; i++)
                {
                    float x0 = h->W * i / seg, x1 = h->W * (i + 1) / seg;
                    float y1 = base + amp * sinf(i * 1.7f + k * 2.3f + 1.0f);
                    s->AddBezier(D2D1::BezierSegment(
                        Point2F(x0 + (x1 - x0) * 0.4f, base - amp * (0.6f + 0.4f * sinf(i * 2.9f + k))),
                        Point2F(x0 + (x1 - x0) * 0.6f, y1 - amp),
                        Point2F(x1, y1)));
                    base = y1;
                }
                s->AddLine(Point2F(h->W, h->H));
                s->EndFigure(D2D1_FIGURE_END_CLOSED);
                s->Close(); s->Release();
                hill[k].ReleaseAll();
                hill[k].geo = g; hill[k].filled = true;
            }

            float mr = h->H * 0.045f;
            ID2D1EllipseGeometry *e1 = nullptr, *e2 = nullptr;
            h->factory->CreateEllipseGeometry(D2D1::Ellipse(Point2F(0, 0), mr, mr), &e1);
            h->factory->CreateEllipseGeometry(D2D1::Ellipse(Point2F(mr * 0.42f, -mr * 0.18f), mr * 0.9f, mr * 0.9f), &e2);
            if (e1 && e2)
            {
                ID2D1GeometrySink* s = nullptr;
                ID2D1PathGeometry* g = NewPath(h, &s);
                if (g)
                {
                    e1->CombineWithGeometry(e2, D2D1_COMBINE_MODE_EXCLUDE, nullptr, s);
                    s->Close(); s->Release();
                    moon.ReleaseAll();
                    moon.geo = g; moon.filled = true;
                }
            }
            SafeRelease(e1); SafeRelease(e2);
        }

        void InitFlies(const AetherHostApi* h)
        {
            flies.clear();
            int n = static_cast<int>(Clampf(h->W * h->H / 22000.f * cfg.density, 20.f, 120.f));
            flies.reserve(static_cast<size_t>(n));
            for (int i = 0; i < n; i++)
            {
                Fly f;
                f.x = rng.Next() * h->W;
                f.y = h->H * (0.25f + rng.Next() * 0.65f);
                f.ang = rng.Next() * 6.2831853f;
                f.spd = 8.f + rng.Next() * 14.f;
                f.ph = rng.Next() * 6.2831853f;
                f.fr = 0.6f + rng.Next() * 1.4f;
                f.sz = 1.2f + rng.Next() * 1.4f;
                f.depth = rng.Next();
                f.warm = rng.Next() < 0.7f;
                flies.push_back(f);
            }
        }

        void DrawFly(const AetherHostApi* h, const Fly& f, const AetherFrameState* fs)
        {
            float bassF = static_cast<float>(fs->bass) * cfg.bassReact;
            float b = 0.12f + 0.88f * powf(0.5f + 0.5f * sinf(static_cast<float>(fs->t * f.fr * 1.7) + f.ph), 6.f);
            b = fminf(1.f, b * (1.0f + bassF * 0.8f));

            const GlowSprite& g = f.warm ? warmSpr : orbSpr[1];
            float r = f.sz * (5.f + 4.f * b);
            g.Draw(h, f.x, f.y, r, r, b);

            h->solid->SetColor(f.warm
                ? CF(Lighten(Hex(cfg.colWarm), 0.35f), 0.35f + 0.65f * b)
                : CF(Lighten(h->theme.a2, 0.6f), 0.35f + 0.65f * b));
            h->rt->FillEllipse(D2D1::Ellipse(Point2F(f.x, f.y), f.sz * 0.8f, f.sz * 0.8f), h->solid);
        }
    };

    void* PlgCreate(const AetherHostApi* h) { auto* s = new FirefliesInst(); bool d = false, c = false; s->ReadSettings(h, d, c); return s; }
    void PlgDestroy(void* inst) { auto* s = static_cast<FirefliesInst*>(inst); if (s) { s->ReleaseAll(); delete s; } }
    void PlgOnEnter(void* inst, const AetherHostApi* h) { auto* s = static_cast<FirefliesInst*>(inst); bool d = false, c = false; s->ReadSettings(h, d, c); if (d) s->flies.clear(); if (c) s->warmSpr.Release(); }
    void PlgOnExit(void* inst) { static_cast<FirefliesInst*>(inst)->ReleaseAll(); }
    void PlgOnResize(void* inst, const AetherHostApi*) { static_cast<FirefliesInst*>(inst)->ReleaseAll(); }
    void PlgOnDeviceLost(void* inst)
    {
        auto* s = static_cast<FirefliesInst*>(inst);
        s->hill[0].ReleaseRealization(); s->hill[1].ReleaseRealization(); s->moon.ReleaseRealization();
        s->warmSpr.Release(); s->orbSpr[0].Release(); s->orbSpr[1].Release();
    }
    void PlgOnThemeChanged(void* inst, const AetherHostApi*)
    {
        auto* s = static_cast<FirefliesInst*>(inst);
        s->orbSpr[0].Release(); s->orbSpr[1].Release();
    }
    void PlgOnConfigReload(void* inst, const AetherHostApi* h)
    {
        auto* s = static_cast<FirefliesInst*>(inst);
        bool d = false, c = false; s->ReadSettings(h, d, c);
        if (d) s->flies.clear();
        if (c) s->warmSpr.Release();
    }

    void PlgUpdate(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<FirefliesInst*>(inst);
        if (s->flies.empty()) s->InitFlies(h);
        float dt = fs->dt * s->cfg.speed;
        for (auto& f : s->flies)
        {
            f.ang += sinf(static_cast<float>(fs->t * 0.7 * f.fr) + f.ph) * 1.2f * dt;
            float vx = cosf(f.ang) * f.spd, vy = sinf(f.ang) * f.spd * 0.6f;
            if (fs->mAct > 0.f)
            {
                float dx = f.x - fs->mx, dy = f.y - fs->my, d2 = dx * dx + dy * dy;
                if (d2 < 280.f * 280.f && d2 > 1.f)
                {
                    float d = sqrtf(d2), fall = (1.f - d / 280.f) * fs->mAct;
                    vx += (-(d - 70.f) * dx / d * 0.9f - dy / d * 30.f) * fall;
                    vy += (-(d - 70.f) * dy / d * 0.9f + dx / d * 30.f) * fall;
                }
            }
            f.x += vx * dt; f.y += vy * dt;
            if (f.x < -30.f) f.x = h->W + 30.f; else if (f.x > h->W + 30.f) f.x = -30.f;
            if (f.y < h->H * 0.12f) f.ang = fabsf(f.ang); else if (f.y > h->H * 0.95f) f.ang = -fabsf(f.ang);
        }
    }

    void PlgWarmUp(void* inst, const AetherHostApi* h, double t)
    {
        AetherFrameState fs = {}; fs.t = t; fs.dt = 0.05f;
        for (int i = 0; i < 30; i++) PlgUpdate(inst, h, &fs);
    }

    void PlgDraw(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<FirefliesInst*>(inst);
        if (!s->hill[0].geo || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f) s->BuildHills(h);
        if (!s->warmSpr.bmp) s->warmSpr.BakeRadial(h, Hex(s->cfg.colWarm), 0.5f, 64);
        if (!s->orbSpr[0].bmp) s->orbSpr[0].BakeRadial(h, h->theme.a1, 0.45f, 64);
        if (!s->orbSpr[1].bmp) s->orbSpr[1].BakeRadial(h, h->theme.a2, 0.45f, 64);

        for (int i = 0; i < 9; i++)
        {
            float fx = fmodf(i * 0.618f + 0.1f, 1.f) * h->W;
            float fy = h->H * (1.1f - fmodf(static_cast<float>(fs->t * 0.004 * (1 + i % 3)) + i * 0.37f, 1.2f));
            float r = 40.f + 70.f * fmodf(i * 0.41f, 1.f);
            s->orbSpr[i & 1].Draw(h, fx, fy, r, r, 0.12f);
        }

        float mxp = h->W * 0.14f, myp = h->H * 0.18f, mr = h->H * 0.045f;
        s->warmSpr.Draw(h, mxp, myp, mr * 3.2f, mr * 3.2f, 0.35f);
        h->solid->SetColor(D2D1::ColorF(1.0f, 0.97f, 0.86f, 0.92f));
        DrawShape(h, s->moon, h->solid, D2D1::Matrix3x2F::Translation(mxp, myp));

        h->solid->SetColor(CF(Lerp(h->theme.bottom, { 0, 0, 0 }, 0.35f), 1.f));
        DrawShape(h, s->hill[0], h->solid, D2D1::Matrix3x2F::Identity());
        for (const auto& f : s->flies) if (f.depth < 0.5f) s->DrawFly(h, f, fs);

        h->solid->SetColor(CF(Lerp(h->theme.bottom, { 0, 0, 0 }, 0.62f), 1.f));
        DrawShape(h, s->hill[1], h->solid, D2D1::Matrix3x2F::Identity());
        for (const auto& f : s->flies) if (f.depth >= 0.5f) s->DrawFly(h, f, fs);
    }

    const AetherSceneDesc kDesc = {
        AETHER_PLUGIN_API_VERSION, sizeof(AetherSceneDesc),
        L"fireflies", L"Ateşböcekleri", AETHER_SCENE_USES_THEME_BG,
        PlgCreate, PlgDestroy, PlgOnEnter, PlgOnExit, PlgOnResize,
        PlgOnDeviceLost, PlgOnThemeChanged, PlgOnConfigReload, PlgUpdate, PlgDraw, PlgWarmUp
    };
}

AETHER_PLUGIN_EXPORT const AetherSceneDesc* AetherGetScene(uint32_t hostApiVersion)
{
    return (hostApiVersion == AETHER_PLUGIN_API_VERSION) ? &kDesc : nullptr;
}
