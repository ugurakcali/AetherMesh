#include "core/common.h"

unsigned g_rng = 0x9E3779B9u;

namespace
{
    constexpr double kHours[] = { 0, 5, 8, 13, 18, 21, 24 };
    const Theme kThemes[] = {
        { Hex(0x04030c), Hex(0x110a2b), Hex(0x7b5cff), Hex(0x00e5ff) }, // gece
        { Hex(0x0a0e2a), Hex(0x34183f), Hex(0xff7ab6), Hex(0xffb36b) }, // şafak
        { Hex(0x05202e), Hex(0x0a4660), Hex(0x3ff0ff), Hex(0x7dffb0) }, // sabah
        { Hex(0x041c36), Hex(0x0a3864), Hex(0x00d4ff), Hex(0x8a7dff) }, // gündüz
        { Hex(0x160a28), Hex(0x431433), Hex(0xff4fd8), Hex(0xffa94d) }, // gün batımı
        { Hex(0x080719), Hex(0x1b0e3a), Hex(0x9b6bff), Hex(0x00e0ff) }, // akşam
        { Hex(0x04030c), Hex(0x110a2b), Hex(0x7b5cff), Hex(0x00e5ff) }, // gece (döngü)
    };
}

Theme ThemeAt(double hour)
{
    for (int i = 0; i < 6; i++)
    {
        if (hour >= kHours[i] && hour < kHours[i + 1])
        {
            float f = static_cast<float>((hour - kHours[i]) / (kHours[i + 1] - kHours[i]));
            f = f * f * (3.f - 2.f * f);
            const Theme& a = kThemes[i];
            const Theme& b = kThemes[i + 1];
            return { Lerp(a.top, b.top, f), Lerp(a.bottom, b.bottom, f), Lerp(a.a1, b.a1, f), Lerp(a.a2, b.a2, f) };
        }
    }
    return kThemes[0];
}

const Theme& DefaultTheme()
{
    return kThemes[0];
}
