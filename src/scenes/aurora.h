#pragma once

#include "scenes/scene_base.h"
#include "scenes/sky_helpers.h"

class AuroraScene final : public IScene
{
public:
    const wchar_t* Id() const override { return L"aurora"; }
    const wchar_t* Name() const override { return L"Kuzey Işıkları"; }

    void OnEnter(RenderContext& rc) override;
    void OnExit() override;
    void OnResize(RenderContext& rc) override;
    void OnDeviceLost() override;

    void Draw(RenderContext& rc, const FrameState& fs) override;

private:
    void ReleaseBrushes();
    void BuildTrees(RenderContext& rc, float gy);
    void AuroraAt(const RenderContext& rc, const FrameState& fs, float x, int r, float& yb, float& hh) const;

    SkyHelpers::Starfield stars_;
    Shape mb_, rb_, trees_;
    BakedLayer baked_;

    ID2D1LinearGradientBrush* auSky_ = nullptr;
    ID2D1LinearGradientBrush* auRib_[3] = {};
    ID2D1RadialGradientBrush* auGlow_ = nullptr;
};
