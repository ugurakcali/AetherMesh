#pragma once

#include "scenes/scene_base.h"
#include <vector>

class NeonMeshScene final : public IScene
{
public:
    static constexpr int LinkBuckets = 6;
    static constexpr int MouseBuckets = 3;
    static constexpr float LinkDist = 150.f;
    static constexpr float MouseR = 210.f;
    static constexpr float GridSize = 56.f;

    const wchar_t* Id() const override { return L"neon_mesh"; }
    const wchar_t* Name() const override { return L"Neon Ağ"; }
    bool UsesThemeBackground() const override { return true; }

    void OnEnter(RenderContext& rc) override;
    void OnExit() override;
    void OnResize(RenderContext& rc) override;
    void OnDeviceLost() override;
    void OnThemeChanged(RenderContext& rc) override;

    void Update(RenderContext& rc, const FrameState& fs) override;
    void Draw(RenderContext& rc, const FrameState& fs) override;

private:
    struct Particle { float x, y, vx, vy, bx, by, r; int tone; };
    struct TrailPt { float x, y; double t; };

    void ReleaseBrushes();
    void EnsureBrushes(RenderContext& rc);
    void SyncParticles(RenderContext& rc);
    void DrawTrail(RenderContext& rc, const FrameState& fs);

    ID2D1LinearGradientBrush* lines_[LinkBuckets] = {};
    ID2D1LinearGradientBrush* mlines_[MouseBuckets] = {};
    ID2D1RadialGradientBrush* cglow_ = nullptr;

    std::vector<Particle> ps_;
    std::vector<TrailPt> trail_;
    std::vector<D2D1_POINT_2F> lb_[LinkBuckets];
    std::vector<D2D1_POINT_2F> mb_[MouseBuckets];
};
