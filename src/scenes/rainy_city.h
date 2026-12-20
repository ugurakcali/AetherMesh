#pragma once

#include "scenes/scene_base.h"
#include <vector>

class RainyCityScene final : public IScene
{
public:
    const wchar_t* Id() const override { return L"rainy_city"; }
    const wchar_t* Name() const override { return L"Yağmurlu Şehir"; }

    void OnExit() override;
    void OnResize(RenderContext& rc) override;
    void OnDeviceLost() override;

    void Update(RenderContext& rc, const FrameState& fs) override;
    void Draw(RenderContext& rc, const FrameState& fs) override;
    void WarmUp(RenderContext& rc, double t) override;

private:
    struct Drop { float x, y, len, spd, end; int layer; };
    struct Splash { float x, y; double t0; };
    struct Sign { float x, y, w, h; int col; };
    struct Win { float x, y, w, h; int col; float ph; };

    void ReleaseBrushes();
    void BuildCity(RenderContext& rc);
    void InitRain(RenderContext& rc);

    Shape city_[3];
    Shape win_[6];
    BakedLayer baked_;

    ID2D1LinearGradientBrush* ctSky_ = nullptr;
    ID2D1LinearGradientBrush* ctStreet_ = nullptr;
    ID2D1RadialGradientBrush* ctGlow_[3] = {};
    ID2D1RadialGradientBrush* ctHaze_ = nullptr;

    std::vector<Drop> drops_;
    std::vector<Splash> splashes_;
    std::vector<Sign> signs_;
    std::vector<Win> flick_;
    float rainWind_ = -0.16f;
};
