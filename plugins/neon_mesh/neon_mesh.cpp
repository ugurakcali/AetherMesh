// AetherMesh Eklentisi: Neon Ağ
#include "sdk/aether_plugin_helpers.h"
#include <cmath>
#include <vector>

using namespace AetherSdk;

namespace
{
    constexpr int kLinkBuckets = 6;
    constexpr int kMouseBuckets = 3;
    constexpr float kMouseR = 210.f;
    constexpr float kGridSize = 56.f;

    struct Particle { float x, y, vx, vy, bx, by, r; int tone; };
    struct TrailPt { float x, y; double t; };

    struct Settings
    {
        float speed = 1.0f;
        float linkDist = 150.f;
        float density = 1.0f;
        float bassReact = 1.0f;
        int showGrid = 1;
    };

    struct NeonMeshInst
    {
        Settings cfg;
        Rng rng{ 0x9E3779B9u };
        ID2D1LinearGradientBrush* lines[kLinkBuckets] = {};
        ID2D1LinearGradientBrush* mlines[kMouseBuckets] = {};
        GlowSprite glowSpr[2];
        GlowSprite cursorSpr;

        std::vector<Particle> ps;
        std::vector<TrailPt> trail;
        std::vector<D2D1_POINT_2F> lb[kLinkBuckets];
        std::vector<D2D1_POINT_2F> mb[kMouseBuckets];
        float builtW = 0.f, builtH = 0.f;

        void ReadSettings(const AetherHostApi* h, bool& densityChanged)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 1.0f), 0.1f, 4.0f);
            next.linkDist = Clampf(h->GetFloat(h->configCtx, "link_dist", 150.f), 60.f, 260.f);
            next.density = Clampf(h->GetFloat(h->configCtx, "density", 1.0f), 0.4f, 1.8f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 1.0f), 0.0f, 3.0f);
            next.showGrid = h->GetBool(h->configCtx, "show_grid", 1);
            densityChanged = fabsf(next.density - cfg.density) > 0.01f;
            cfg = next;
        }

        void ReleaseBrushes()
        {
            for (auto& b : lines) SafeRelease(b);
            for (auto& b : mlines) SafeRelease(b);
            glowSpr[0].Release();
            glowSpr[1].Release();
            cursorSpr.Release();
        }

        void EnsureBrushes(const AetherHostApi* h)
        {
            if (lines[0] && mlines[0] && glowSpr[0].bmp && cursorSpr.bmp) return;
            if (!h->rt) return;
            ReleaseBrushes();

            ID2D1GradientStopCollection* s = nullptr;
            if ((s = Stops(h, h->theme.a1, 1.f, h->theme.a2, 1.f)))
            {
                for (int b = 0; b < kLinkBuckets; b++)
                {
                    float op = 0.06f + 0.5f * powf((b + 1.f) / kLinkBuckets, 1.4f);
                    h->rt->CreateLinearGradientBrush(
                        D2D1::LinearGradientBrushProperties(Point2F(0, 0), Point2F(h->W, h->H)),
                        D2D1::BrushProperties(op), s, &lines[b]);
                }
                s->Release();
            }
            if ((s = Stops(h, Lighten(h->theme.a2, 0.2f), 1.f, Lighten(h->theme.a1, 0.2f), 1.f)))
            {
                for (int b = 0; b < kMouseBuckets; b++)
                {
                    h->rt->CreateLinearGradientBrush(
                        D2D1::LinearGradientBrushProperties(Point2F(0, 0), Point2F(h->W, h->H)),
                        D2D1::BrushProperties(0.22f + 0.3f * b), s, &mlines[b]);
                }
                s->Release();
            }
            glowSpr[0].BakeRadial(h, h->theme.a1, 0.45f, 64);
            glowSpr[1].BakeRadial(h, h->theme.a2, 0.45f, 64);
            cursorSpr.BakeRadial(h, h->theme.a2, 0.16f, 128);
        }

        void SyncParticles(const AetherHostApi* h)
        {
            if (h->W <= 0 || h->H <= 0) return;
            builtW = h->W; builtH = h->H;
            size_t n = static_cast<size_t>(Clampf(h->W * h->H / 15000.f * cfg.density, 40.f, 220.f));
            while (ps.size() > n) ps.pop_back();
            while (ps.size() < n)
            {
                Particle p;
                p.x = rng.Next() * h->W;
                p.y = rng.Next() * h->H;
                float ang = rng.Next() * 6.2831853f;
                float sp = 6.f + rng.Next() * 16.f;
                p.bx = p.vx = cosf(ang) * sp;
                p.by = p.vy = sinf(ang) * sp;
                p.r = 1.1f + rng.Next() * 1.6f;
                p.tone = rng.Next() < 0.5f ? 0 : 1;
                ps.push_back(p);
            }
            for (auto& p : ps)
            {
                if (p.x > h->W) p.x = rng.Next() * h->W;
                if (p.y > h->H) p.y = rng.Next() * h->H;
            }
        }
    };

    void* PlgCreate(const AetherHostApi* h)
    {
        auto* s = new NeonMeshInst();
        bool d = false;
        s->ReadSettings(h, d);
        return s;
    }

    void PlgDestroy(void* inst)
    {
        auto* s = static_cast<NeonMeshInst*>(inst);
        if (!s) return;
        s->ReleaseBrushes();
        delete s;
    }

    void PlgOnEnter(void* inst, const AetherHostApi* h)
    {
        auto* s = static_cast<NeonMeshInst*>(inst);
        bool d = false;
        s->ReadSettings(h, d);
        s->SyncParticles(h);
    }

    void PlgOnExit(void* inst)
    {
        auto* s = static_cast<NeonMeshInst*>(inst);
        s->ReleaseBrushes();
        s->ps.clear();
        s->trail.clear();
        for (auto& v : s->lb) v.clear();
        for (auto& v : s->mb) v.clear();
    }

    void PlgOnResize(void* inst, const AetherHostApi* h)
    {
        auto* s = static_cast<NeonMeshInst*>(inst);
        s->ReleaseBrushes();
        s->SyncParticles(h);
    }

    void PlgOnDeviceLost(void* inst) { static_cast<NeonMeshInst*>(inst)->ReleaseBrushes(); }

    void PlgOnThemeChanged(void* inst, const AetherHostApi* h)
    {
        auto* s = static_cast<NeonMeshInst*>(inst);
        s->ReleaseBrushes();
        s->EnsureBrushes(h);
    }

    void PlgOnConfigReload(void* inst, const AetherHostApi* h)
    {
        auto* s = static_cast<NeonMeshInst*>(inst);
        bool d = false;
        s->ReadSettings(h, d);
        if (d) s->SyncParticles(h);
    }

    void PlgUpdate(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<NeonMeshInst*>(inst);
        if (s->ps.empty() || fabsf(s->builtW - h->W) > 1.f || fabsf(s->builtH - h->H) > 1.f)
            s->SyncParticles(h);

        if (fs->mouseMoved) s->trail.push_back({ fs->mx, fs->my, fs->t });
        size_t drop = 0;
        while (drop < s->trail.size() && fs->t - s->trail[drop].t > 0.55) drop++;
        if (drop) s->trail.erase(s->trail.begin(), s->trail.begin() + static_cast<ptrdiff_t>(drop));

        float fdt = fs->dt;
        float ease = fminf(1.f, fdt * 0.8f);
        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        float boost = s->cfg.speed * (1.0f + bassF * 1.2f);

        for (auto& p : s->ps)
        {
            p.vx += (p.bx - p.vx) * ease;
            p.vy += (p.by - p.vy) * ease;
            if (fs->mAct > 0.f)
            {
                float dx = p.x - fs->mx, dy = p.y - fs->my;
                float d2 = dx * dx + dy * dy;
                if (d2 < kMouseR * kMouseR && d2 > 1.f)
                {
                    float d = sqrtf(d2), fall = 1.f - d / kMouseR;
                    float radial = -(d - 120.f) * 1.1f * fall * fs->mAct;
                    float swirl = 28.f * fall * fs->mAct;
                    p.vx += (dx / d * radial - dy / d * swirl) * fdt;
                    p.vy += (dy / d * radial + dx / d * swirl) * fdt;
                }
            }
            float sp = sqrtf(p.vx * p.vx + p.vy * p.vy);
            if (sp > 140.f) { p.vx *= 140.f / sp; p.vy *= 140.f / sp; }
            p.x += p.vx * fdt * boost;
            p.y += p.vy * fdt * boost;
            if (p.x < -40.f) p.x = h->W + 40.f; else if (p.x > h->W + 40.f) p.x = -40.f;
            if (p.y < -40.f) p.y = h->H + 40.f; else if (p.y > h->H + 40.f) p.y = -40.f;
        }

        for (auto& v : s->lb) v.clear();
        for (auto& v : s->mb) v.clear();

        float L = s->cfg.linkDist * (1.0f + bassF * 0.3f);
        float L2 = L * L;
        size_t n = s->ps.size();
        for (size_t i = 0; i < n; i++)
        {
            const Particle& a = s->ps[i];
            for (size_t j = i + 1; j < n; j++)
            {
                const Particle& b = s->ps[j];
                float dx = a.x - b.x; if (dx > L || dx < -L) continue;
                float dy = a.y - b.y; if (dy > L || dy < -L) continue;
                float d2 = dx * dx + dy * dy; if (d2 >= L2) continue;
                float f = 1.f - sqrtf(d2) / L;
                int k = static_cast<int>(f * f * kLinkBuckets * 1.3f);
                if (k > kLinkBuckets - 1) k = kLinkBuckets - 1;
                s->lb[k].push_back(Point2F(a.x, a.y));
                s->lb[k].push_back(Point2F(b.x, b.y));
            }
        }

        if (fs->mAct > 0.01f)
        {
            float R = kMouseR * 1.1f;
            float R2 = R * R;
            for (const auto& p : s->ps)
            {
                float dx = p.x - fs->mx, dy = p.y - fs->my;
                float d2 = dx * dx + dy * dy;
                if (d2 >= R2) continue;
                float f = (1.f - sqrtf(d2) / R) * fs->mAct;
                int k = static_cast<int>(f * kMouseBuckets);
                if (k > kMouseBuckets - 1) k = kMouseBuckets - 1;
                s->mb[k].push_back(Point2F(fs->mx, fs->my));
                s->mb[k].push_back(Point2F(p.x, p.y));
            }
        }
    }

    void PlgWarmUp(void* inst, const AetherHostApi* h, double t)
    {
        AetherFrameState fs = {};
        fs.dt = 0.04f;
        for (int i = 0; i < 15; i++) { fs.t = t + i * 0.04; PlgUpdate(inst, h, &fs); }
    }

    void PlgDraw(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* s = static_cast<NeonMeshInst*>(inst);
        if (s->ps.empty()) s->SyncParticles(h);
        s->EnsureBrushes(h);

        if (s->cfg.showGrid)
        {
            h->solid->SetColor(D2D1::ColorF(1, 1, 1, 10.f / 255.f));
            float ox = -fmodf(static_cast<float>(fs->t * 5.0 * s->cfg.speed), kGridSize);
            float oy = -fmodf(static_cast<float>(fs->t * 2.5 * s->cfg.speed), kGridSize);
            for (float x = ox; x <= h->W + kGridSize; x += kGridSize)
                h->rt->DrawLine(Point2F(x, 0), Point2F(x, h->H), h->solid, 1.f);
            for (float y = oy; y <= h->H + kGridSize; y += kGridSize)
                h->rt->DrawLine(Point2F(0, y), Point2F(h->W, y), h->solid, 1.f);
        }

        for (int k = 0; k < kLinkBuckets; k++)
        {
            if (!s->lines[k]) continue;
            float w = k >= kLinkBuckets - 2 ? 1.2f : 1.0f;
            for (size_t i = 0; i < s->lb[k].size(); i += 2)
                h->rt->DrawLine(s->lb[k][i], s->lb[k][i + 1], s->lines[k], w);
        }
        for (int k = 0; k < kMouseBuckets; k++)
        {
            if (!s->mlines[k]) continue;
            for (size_t i = 0; i < s->mb[k].size(); i += 2)
                h->rt->DrawLine(s->mb[k][i], s->mb[k][i + 1], s->mlines[k], 1.2f);
        }

        float bassF = static_cast<float>(fs->bass) * s->cfg.bassReact;
        float pulse = 1.0f + bassF * 0.9f;
        for (const auto& p : s->ps)
        {
            float r = p.r * 4.2f * pulse;
            s->glowSpr[p.tone ? 1 : 0].Draw(h, p.x, p.y, r, r, 1.f);
        }

        h->solid->SetColor(CF(Lighten(h->theme.a1, 0.55f), 1.f));
        for (const auto& p : s->ps)
            if (!p.tone) h->rt->FillEllipse(D2D1::Ellipse(Point2F(p.x, p.y), p.r * 0.9f, p.r * 0.9f), h->solid);
        h->solid->SetColor(CF(Lighten(h->theme.a2, 0.55f), 1.f));
        for (const auto& p : s->ps)
            if (p.tone) h->rt->FillEllipse(D2D1::Ellipse(Point2F(p.x, p.y), p.r * 0.9f, p.r * 0.9f), h->solid);

        if (fs->mAct > 0.01f)
        {
            s->cursorSpr.Draw(h, fs->mx, fs->my, 150.f, 150.f, fs->mAct);
            AetherColor3 tc = Lighten(h->theme.a2, 0.35f);
            for (size_t i = 1; i < s->trail.size(); i++)
            {
                float life = static_cast<float>(1.0 - (fs->t - s->trail[i].t) / 0.55);
                if (life <= 0.f) continue;
                h->solid->SetColor(CF(tc, life * 0.85f * fs->mAct));
                h->rt->DrawLine(Point2F(s->trail[i - 1].x, s->trail[i - 1].y),
                                Point2F(s->trail[i].x, s->trail[i].y),
                                h->solid, 0.8f + 3.2f * life, h->roundCap);
            }
        }
    }

    const AetherSceneDesc kDesc = {
        AETHER_PLUGIN_API_VERSION, sizeof(AetherSceneDesc),
        L"neon_mesh", L"Neon Ağ", AETHER_SCENE_USES_THEME_BG,
        PlgCreate, PlgDestroy, PlgOnEnter, PlgOnExit, PlgOnResize,
        PlgOnDeviceLost, PlgOnThemeChanged, PlgOnConfigReload, PlgUpdate, PlgDraw, PlgWarmUp
    };
}

AETHER_PLUGIN_EXPORT const AetherSceneDesc* AetherGetScene(uint32_t hostApiVersion)
{
    return (hostApiVersion == AETHER_PLUGIN_API_VERSION) ? &kDesc : nullptr;
}
