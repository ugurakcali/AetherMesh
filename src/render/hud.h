#pragma once

#include "render/renderer.h"

class Hud
{
public:
    bool Init(IDWriteFactory* dw);
    void Shutdown();
    void InvalidateLayout();
    void Draw(RenderContext& rc, double musicVis, const float* bands);

private:
    IDWriteTextFormat* timeFmt_ = nullptr;
    IDWriteTextFormat* dateFmt_ = nullptr;
    IDWriteTextLayout* timeL_ = nullptr;
    IDWriteTextLayout* dateL_ = nullptr;
    int layoutKey_ = -1;
};
