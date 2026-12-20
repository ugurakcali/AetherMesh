#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <cmath>
#include <cstdint>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

using D2D1::Point2F;

template <class T>
inline void SafeRelease(T*& p)
{
    if (p) { p->Release(); p = nullptr; }
}

inline float Clampf(float v, float a, float b)
{
    return v < a ? a : (v > b ? b : v);
}

// Hızlı deterministik xorshift32 üreteci (prosedürel sahneler için tohumlanabilir)
extern unsigned g_rng;

inline float Rnd()
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return (g_rng & 0xFFFFFFu) / 16777216.f;
}

struct RngScope
{
    unsigned saved;
    explicit RngScope(unsigned seed) : saved(g_rng) { g_rng = seed; }
    ~RngScope() { g_rng = saved; }
};

struct C3
{
    float r, g, b;
};

inline C3 Hex(unsigned v)
{
    return { ((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f };
}

inline C3 Lerp(C3 a, C3 b, float f)
{
    return { a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f };
}

inline C3 Lighten(C3 c, float f)
{
    return Lerp(c, { 1.f, 1.f, 1.f }, f);
}

inline D2D1_COLOR_F CF(C3 c, float a)
{
    return D2D1::ColorF(c.r, c.g, c.b, a);
}

struct Theme
{
    C3 top, bottom, a1, a2;
};

Theme ThemeAt(double hour);
const Theme& DefaultTheme();
