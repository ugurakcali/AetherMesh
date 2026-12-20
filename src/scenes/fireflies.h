#pragma once

#include "scenes/scene_base.h"
#include <vector>

class FirefliesScene final : public IScene
{
public:
    const wchar_t* Id() const override { return L"fireflies"; }
    const wchar_t* Name() const override { return L"Ateşböcekleri"; }
    bool UsesThemeBackground() const override { return true; }

    void OnExit() override;
    void OnResize(RenderContext& rc) override;
    void OnDeviceLost() override;

    void Update(RenderContext& rc, const FrameState& fs) override;
    void Draw(RenderContext& rc, const FrameState& fs) override;
    void WarmUp(RenderContext& rc, double t) override;

private:
    struct Fly
    {
        float x, y, ang, spd, ph, fr, sz, depth;
        bool warm;
    };

    void BuildHills(RenderContext& rc);
    void InitFlies(RenderContext& rc);
    void DrawFly(RenderContext& rc, const Fly& f, const FrameState& fs);

    Shape hill_[2];
    Shape moon_;
    ID2D1RadialGradientBrush* warmGlow_ = nullptr;
    std::vector<Fly> flies_;
};
