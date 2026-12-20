#pragma once

#include "scenes/scene_base.h"
#include "scenes/sky_helpers.h"

class SynthwaveScene final : public IScene
{
public:
    const wchar_t* Id() const override { return L"synthwave"; }
    const wchar_t* Name() const override { return L"Retro Gün Batımı"; }

    void OnEnter(RenderContext& rc) override;
    void OnExit() override;
    void OnResize(RenderContext& rc) override;
    void OnDeviceLost() override;

    void Draw(RenderContext& rc, const FrameState& fs) override;

private:
    void ReleaseBrushes();

    SkyHelpers::Starfield stars_;
    Shape mb_, rb_, mf_, rf_;

    ID2D1LinearGradientBrush* swSky_ = nullptr;
    ID2D1LinearGradientBrush* swGround_ = nullptr;
    ID2D1LinearGradientBrush* swSun_ = nullptr;
    ID2D1LinearGradientBrush* swGrid_ = nullptr;
    ID2D1RadialGradientBrush* swGlow_ = nullptr;

    double swZ_ = 0.0;
};
