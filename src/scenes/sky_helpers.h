#pragma once

#include "render/renderer.h"
#include <vector>

namespace SkyHelpers
{
    struct TwinkleStar
    {
        float x, y, ph, sp, r;
    };

    struct Starfield
    {
        Shape staticStars;
        std::vector<TwinkleStar> twinkles;

        double shootT = -100.0;
        double shootNext = 0.0;
        float shX = 0.f, shY = 0.f, shDX = 0.f, shDY = 0.f;

        void Reset(double now);
        void ReleaseRealization() { staticStars.ReleaseRealization(); }
        void ReleaseAll();

        void Build(RenderContext& rc, int count, float ymax, unsigned seed);
        // part: 1 durağan yıldızlar, 2 kırpışanlar, 3 ikisi
        void Draw(RenderContext& rc, double t, float dx, int part = 3);
        void DrawShootingStar(RenderContext& rc, double t);
    };

    // Dağ sırtı (orta nokta kaydırma fraktalı); valley: ortası alçak (güneş görünsün)
    void BuildRidge(RenderContext& rc, Shape& fillDst, Shape* rimDst,
                    float baseY, float maxH, unsigned seed, bool valley, float rimW);
}
