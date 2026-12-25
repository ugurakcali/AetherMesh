// AetherMesh Scene Plugin: escher_citadel ("İmkânsız Mimari")
//
// M. C. Escher'in üç fikri tek yapıda:
//   • Sonsuz merdiven: çatıdaki yürüyüşçüler hep yukarı çıkar, hiç yükselmez.
//   • Yukarı akan su: kanal kendi şelalesinin tepesine döner (Penrose üçgeni).
//   • Gece ve gündüz: gökte alacakaranlık vardır, denizin yansımasında aynı yapı gün ışığındadır.
//
// Yapı, sahne açılırken arka planda bir kez ışın izlemeyle hesaplanır (escher_render.h) ve bitmap olarak saklanır.
// Her karede yalnızca birkaç DrawBitmap yapılır: bellek tahsisi, canlı gradyan ve PushLayer yoktur.

#include "sdk/aether_plugin_helpers.h"
#include "escher_world.h"

#include <cmath>
#include <cstdint>
#include <new>

using namespace AetherSdk;
using Escher::Image;
using Escher::V3;

namespace
{
    constexpr float kTau = 6.28318530718f;
    constexpr int kFrames = 8;       // yürüyüş karesi
    constexpr int kCloaks = 2;       // iki pelerin rengi
    constexpr int kMaxWalkers = 22;
    constexpr int kMaxBirds = 11;
    constexpr int kTwinkles = 22;
    constexpr int kSpin = 30;        // altın cismin çeyrek dönüşündeki kare sayısı

    struct Settings
    {
        float speed = 1.f, waterfall = 1.f, walkers = 1.f, glow = 1.f, bass = 1.f, parallax = 1.f, ripple = 1.f;
        bool day = true, birds = true, monuments = true;
        uint32_t skyTop = 0x0A0F28, skyBot = 0xE58A72, moon = 0xFFF1DC;
        uint32_t dayTop = 0xF6C08A, dayBot = 0x0F3F5C;
        uint32_t stone = 0xDDBFA8, dome = 0x2F8A90, water = 0x45CFCB, lamp = 0xFFB25C;

        bool SameImage(const Settings& o) const
        {
            return day == o.day && monuments == o.monuments && skyTop == o.skyTop && skyBot == o.skyBot && moon == o.moon && dayTop == o.dayTop &&
                   dayBot == o.dayBot && stone == o.stone && dome == o.dome && water == o.water && lamp == o.lamp;
        }
    };

    Settings ReadSettings(const AetherHostApi* h)
    {
        Settings s;
        void* c = h->configCtx;
        if (!c) return s;
        auto f = [&](const char* k, float d, float lo, float hi) { return Clampf(h->GetFloat(c, k, d), lo, hi); };
        s.speed = f("speed", 1.f, 0.1f, 3.5f);
        s.waterfall = f("waterfall_speed", 1.f, 0.1f, 3.f);
        s.walkers = f("walker_density", 1.f, 0.f, 2.f);
        s.glow = f("glow", 1.f, 0.f, 2.f);
        s.bass = f("bass_react", 1.f, 0.f, 3.f);
        s.parallax = f("parallax", 1.f, 0.f, 3.f);
        s.ripple = f("ripple", 1.f, 0.f, 3.f);
        s.day = h->GetBool(c, "show_day_reflection", 1) != 0;
        s.birds = h->GetBool(c, "show_birds", 1) != 0;
        s.monuments = h->GetBool(c, "show_far_monuments", 1) != 0;
        s.skyTop = h->GetHex(c, "color_sky_top", s.skyTop);
        s.skyBot = h->GetHex(c, "color_sky_bot", s.skyBot);
        s.moon = h->GetHex(c, "color_moon", s.moon);
        s.dayTop = h->GetHex(c, "color_day_top", s.dayTop);
        s.dayBot = h->GetHex(c, "color_day_bot", s.dayBot);
        s.stone = h->GetHex(c, "color_stone", s.stone);
        s.dome = h->GetHex(c, "color_dome", s.dome);
        s.water = h->GetHex(c, "color_water", s.water);
        s.lamp = h->GetHex(c, "color_lamp", s.lamp);
        return s;
    }

    // Ekran yerleşimi (DIP). Yapı 17.6 × 19 birimlik bir çerçeveye sığar.
    struct Layout
    {
        float W = 0.f, H = 0.f;
        float S = 40.f;            // birim başına DIP
        float ox = 0.f, oy = 0.f;  // dünya (0,0,0)'ın ekrandaki yeri
        float horizon = 0.f;
        float moonX = 0.f, moonY = 0.f, moonR = 0.f;
        float farS = 0.f, farX[2] = {}, farY = 0.f;

        static Layout For(float W, float H)
        {
            Layout l;
            l.W = W;
            l.H = H;
            l.S = fminf(H * 0.0408f, W * 0.0535f);
            bool tall = H > W;
            float cx = tall ? 0.53f : 0.535f;
            l.ox = W * cx + l.S * 0.95f;
            l.oy = H * (tall ? 0.72f : 0.868f) - l.S * 8.0f;
            l.horizon = l.oy + l.S * 0.75f;
            l.moonR = l.S * 3.35f;
            l.moonX = l.ox - l.S * 5.1f;
            l.moonY = l.oy - l.S * 7.1f;
            l.farS = l.S * 0.215f;
            l.farX[0] = l.ox - fmaxf(l.S * 11.6f, W * 0.315f);
            l.farX[1] = l.ox + fmaxf(l.S * 9.6f, W * 0.315f);
            l.farY = l.horizon + l.S * 0.20f;
            return l;
        }
    };

    // ────────────────────────── Arka planda hesaplanan görüntüler (CPU) ──────────────────────────

    struct Art
    {
        Image sky;
        Escher::Layers cit;
        Image farArt[2], farDay[2];
        Image walkers;  // atlas: sütun = kare, satır = pelerin × yön
        Image solid;    // dönen altın cisim (yan yana kareler)
        Image flow;     // akan su dokusu (düşeyde kesintisiz tekrarlanır)
        float k = 1.f;  // DIP → piksel
        float citX = 0.f, citY = 0.f;       // yapı bitmap'inin sol üst köşesi (DIP)
        float farX[2] = {}, farYY[2] = {};
        int cell[2] = {};                   // yürüyüşçü hücresi (piksel)
        float cellOx = 0.f, cellOy = 0.f;   // ayak noktası (piksel)

        void Drop()
        {
            sky.Drop(); cit.base.Drop(); cit.light.Drop(); cit.front.Drop(); cit.day.Drop();
            for (int i = 0; i < 2; i++) { farArt[i].Drop(); farDay[i].Drop(); }
            walkers.Drop(); flow.Drop(); solid.Drop();
        }
    };

    struct ThreadPool final : Escher::Pool
    {
        int threads = 1;

        struct Task
        {
            std::atomic<int> next{ 0 };
            int n = 0;
            void (*fn)(void*, int) = nullptr;
            void* ctx = nullptr;
            const Escher::Pool* pool = nullptr;
        };

        static void Drain(Task& t)
        {
            int y;
            while (!t.pool->Cancelled() && (y = t.next.fetch_add(1)) < t.n) t.fn(t.ctx, y);
        }

        static DWORD WINAPI Proc(LPVOID p)
        {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
            Drain(*static_cast<Task*>(p));
            return 0;
        }

        void Rows(int n, void (*fn)(void*, int), void* ctx) override
        {
            Task t;
            t.n = n; t.fn = fn; t.ctx = ctx; t.pool = this;
            HANDLE h[16];
            int cnt = 0;
            for (int i = 1; i < threads && i < 16; i++)
                if (HANDLE x = CreateThread(nullptr, 0, Proc, &t, 0, nullptr)) h[cnt++] = x;
            Drain(t);
            for (int i = 0; i < cnt; i++) { WaitForSingleObject(h[i], INFINITE); CloseHandle(h[i]); }
        }
    };

    float Noise(float x, float y, int seed)
    {
        float fx = floorf(x), fy = floorf(y);
        int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
        float a = x - fx, b = y - fy;
        a = a * a * (3.f - 2.f * a);
        b = b * b * (3.f - 2.f * b);
        float p = Escher::Hash01(ix, iy, seed), q = Escher::Hash01(ix + 1, iy, seed);
        float r = Escher::Hash01(ix, iy + 1, seed), s = Escher::Hash01(ix + 1, iy + 1, seed);
        return p + (q - p) * a + (r - p + (p - q - r + s) * a) * b;
    }
    float Fbm(float x, float y, int seed, int oct)
    {
        float v = 0.f, a = 0.5f, n = 0.f;
        for (int i = 0; i < oct; i++)
        {
            v += a * Noise(x, y, seed + i);
            n += a;
            a *= 0.5f;
            x = x * 2.03f + 13.7f;
            y = y * 2.03f + 7.1f;
        }
        return v / n;
    }

    V3 Srgb(uint32_t v) { AetherColor3 c = Hex(v); return { c.r, c.g, c.b }; }
    V3 Screen(V3 a, V3 b) { return { 1.f - (1.f - a.x) * (1.f - b.x), 1.f - (1.f - a.y) * (1.f - b.y), 1.f - (1.f - a.z) * (1.f - b.z) }; }

    Escher::Look MakeLook(const Settings& c, bool preview)
    {
        using namespace Escher;
        Look l;
        V3 bot = Lin(c.skyBot), top = Lin(c.skyTop);
        l.key = Mix({ 1.f, 0.60f, 0.39f }, bot * (1.f / fmaxf(0.05f, bot.x)), 0.25f) * 1.65f;
        l.sky = Mix({ 0.12f, 0.17f, 0.46f }, top * (0.5f / fmaxf(0.01f, top.z)), 0.25f) * 0.95f;
        l.horizon = V3{ 0.95f, 0.36f, 0.30f } * 0.22f;
        l.ground = V3{ 0.16f, 0.12f, 0.28f } * 0.8f;
        l.dKey = V3{ 1.0f, 0.72f, 0.40f } * 2.3f;
        l.dSky = V3{ 0.44f, 0.52f, 0.62f } * 0.80f;
        V3 lamp = Lin(c.lamp);
        l.lamp = lamp * (1.f / fmaxf(0.05f, lamp.x));
        V3 st = Lin(c.stone);
        l.albedo[M_STONE] = st;
        l.albedo[M_TRIM] = Mix(st, { 1.f, 0.97f, 0.92f }, 0.36f);
        l.albedo[M_ROOF] = Lin(c.dome);
        l.albedo[M_GOLD] = Lin(0xF2B44C);
        l.albedo[M_WATER] = Lin(c.water);
        l.albedo[M_GLOW] = Lin(0xFFD9A0);
        l.albedo[M_DARK] = Lin(0x40364A);
        l.albedo[M_CLOAK] = Lin(0x9C3E48);
        l.albedo[M_SKIN] = Lin(0xE8B48E);
        l.albedo[M_LEAF] = Lin(0x2F6E58);
        l.ao = preview ? 5 : 14;
        l.shadow = preview ? 1 : 6;
        return l;
    }

    // Gök, ay, bulutlar ve gündüzü yansıtan deniz
    void PaintSky(Escher::Pool& pool, const Settings& c, const Layout& l, float k, Image& out)
    {
        using namespace Escher;
        const int W = static_cast<int>(l.W * k + 0.5f), H = static_cast<int>(l.H * k + 0.5f);
        out.Size(W, H);
        const V3 top = Srgb(c.skyTop), bot = Srgb(c.skyBot), moon = Srgb(c.moon);
        const V3 mid = Mix(top, V3{ 0.27f, 0.22f, 0.46f }, 0.72f), rose = Mix(mid, bot, 0.62f);
        const V3 dayT = c.day ? Srgb(c.dayTop) : bot, dayB = c.day ? Srgb(c.dayBot) : Mix(top, V3{ 0.10f, 0.12f, 0.26f }, 0.5f);
        const V3 dayM = c.day ? Mix(Mix(dayT, dayB, 0.55f), V3{ 0.36f, 0.66f, 0.70f }, 0.55f) : Mix(rose, dayB, 0.55f);
        const float S = l.S;

        ForRows(pool, H, [&](int y) {
            const float Y = (static_cast<float>(y) + 0.5f) / k;
            for (int x = 0; x < W; x++)
            {
                const float X = (static_cast<float>(x) + 0.5f) / k;
                V3 col;
                const float sx = (X - l.ox) / S;
                if (Y < l.horizon)
                {
                    float t = Y / l.horizon;
                    col = t < 0.45f ? Mix(top, mid, Smooth(0.f, 0.45f, t)) : (t < 0.80f ? Mix(mid, rose, Smooth(0.45f, 0.80f, t)) : Mix(rose, bot, Smooth(0.80f, 1.0f, t)));
                    // ay: gerçek küre gölgesi, krater dokusu ve geniş hale
                    float dx = (X - l.moonX) / l.moonR, dy = (Y - l.moonY) / l.moonR;
                    float r = sqrtf(dx * dx + dy * dy);
                    float halo = expf(-fmaxf(0.f, r - 1.f) * 1.35f) * 0.34f + expf(-fmaxf(0.f, r - 1.f) * 5.5f) * 0.16f;
                    float edge = 1.f - Smooth(1.f - 1.2f / (l.moonR * k), 1.f + 1.2f / (l.moonR * k), r);
                    col = Screen(col, moon * V3{ 1.f, 0.80f, 0.74f } * (halo * (1.f - edge)));
                    if (edge > 0.f)
                    {
                        float z = sqrtf(fmaxf(0.f, 1.f - r * r));
                        float u = dx / (0.55f + 0.45f * z), v = dy / (0.55f + 0.45f * z);
                        float mare = Smooth(0.46f, 0.66f, Fbm(u * 1.7f + 4.2f, v * 1.7f + 1.3f, 71, 5));
                        float fine = Fbm(u * 7.f, v * 7.f, 91, 4) - 0.5f;
                        float crater = 0.f;
                        for (int i = 0; i < 26; i++)
                        {
                            float cx = Hash01(i, 3, 8) * 1.8f - 0.9f, cy = Hash01(i, 5, 8) * 1.8f - 0.9f, cr = 0.022f + 0.075f * Hash01(i, 7, 8) * Hash01(i, 9, 8);
                            float q = sqrtf((u - cx) * (u - cx) + (v - cy) * (v - cy)) / cr;
                            if (q > 2.6f) continue;
                            float rim = expf(-(q - 1.f) * (q - 1.f) * 9.f), bowl = 1.f - Smooth(0.5f, 1.05f, q);
                            crater += rim * 0.035f + bowl * (-0.035f + 0.030f * (u - cx) / cr);
                        }
                        float lum = 0.985f - 0.19f * mare + 0.09f * fine + crater - 0.10f * (1.f - z);
                        V3 m = moon * lum;
                        m = Mix(m, m * V3{ 0.93f, 0.86f, 0.95f }, mare * 0.8f);
                        // ufka yakın kısmı alacakaranlığa karışır
                        m = Mix(m, Mix(col, bot, 0.4f), Smooth(0.0f, 1.15f, dy) * 0.42f);
                        col = Mix(col, m, edge);
                    }
                    // ince uzun bulut kuşakları
                    float h = (l.horizon - Y) / S;
                    float cl = Fbm(sx * 0.13f + 3.f, h * 0.85f, 21, 5) * 0.75f + Fbm(sx * 0.42f, h * 2.6f, 33, 4) * 0.25f;
                    float band = Smooth(0.f, 1.6f, h) * (1.f - Smooth(4.5f, 10.f, h));
                    float d = Smooth(0.50f, 0.74f, cl) * band;
                    V3 lit = Mix(bot, V3{ 1.f, 0.84f, 0.72f }, 0.45f), shade = Mix(mid, rose, 0.55f);
                    float under = Smooth(0.50f, 0.74f, Fbm(sx * 0.13f + 3.f, (h - 0.28f) * 0.85f, 21, 5));
                    col = Mix(col, Mix(lit, shade, under * 0.8f), d * 0.62f);
                }
                else
                {
                    float t = (Y - l.horizon) / fmaxf(1.f, l.H - l.horizon);
                    col = t < 0.42f ? Mix(dayT, dayM, Smooth(0.02f, 0.42f, t)) : Mix(dayM, dayB, Smooth(0.42f, 1.f, t));
                    float h = (Y - l.horizon) / S;
                    // gündüz bulutlarının yansıması
                    float wob = (Noise(sx * 0.6f, h * 7.f, 55) - 0.5f) * 0.55f;
                    float cl = Fbm((sx + wob) * 0.17f + 9.f, h * 0.55f + 2.f, 41, 5);
                    float d = Smooth(0.50f, 0.72f, cl) * Smooth(0.15f, 1.4f, h) * (1.f - Smooth(3.5f, 9.f, h));
                    col = Mix(col, c.day ? V3{ 1.f, 0.93f, 0.84f } : Mix(rose, bot, 0.4f), d * 0.40f);
                    // ayın yerinde güneş: suda titreyen ışık yolu
                    float path = fabsf(X - l.moonX) / (S * (1.0f + h * 0.34f));
                    float gl = Noise(sx * 2.6f + 40.f, 81.f * logf(1.f + 0.16f * h), 61);
                    float g = expf(-path * path * 0.9f) * (0.30f + 0.70f * Smooth(0.52f, 0.80f, gl)) * expf(-h * 0.27f);
                    col = Screen(col, (c.day ? V3{ 1.f, 0.86f, 0.58f } : moon * 0.7f) * (g * 0.95f));
                    // çok ince yatay dalga çizgileri
                    float ln = Noise(sx * 0.9f, 73.f * logf(1.f + 0.22f * h), 77);
                    col = col * (1.f + (ln - 0.5f) * 0.075f);
                }
                // ufuk sisi: iki dünyayı birbirine bağlar
                float fd = (Y - l.horizon) / S;
                float fog = expf(-fd * fd * (fd < 0.f ? 0.55f : 1.5f));
                float fn = 0.70f + 0.6f * Fbm(sx * 0.22f, fd * 0.8f + 5.f, 13, 4);
                col = Mix(col, Mix(bot, V3{ 1.f, 0.86f, 0.74f }, 0.55f), Sat(fog * fn * 0.62f));
                // sağ üstteki saat ve kenarlar için sakin karartma
                float ex = X / l.W - 0.5f, ey = Y / l.H - 0.47f;
                float vig = Smooth(0.28f, 0.80f, sqrtf(ex * ex * 0.85f + ey * ey * 1.15f));
                col = col * (1.f - 0.46f * vig);
                out.Put(x, y, col, 1.f, (Hash01(x, y, 3) + Hash01(x, y, 4) - 1.f) * 0.9f);
            }
        });
        if (pool.Cancelled()) return;

        // yıldızlar (ayın ve ufkun dışında)
        const int n = static_cast<int>(Clampf(l.W * l.H / 7600.f, 90.f, 420.f));
        for (int i = 0; i < n; i++)
        {
            float X = Hash01(i, 1, 501) * l.W, Y = powf(Hash01(i, 2, 502), 1.35f) * l.horizon * 0.82f;
            float dx = X - l.moonX, dy = Y - l.moonY, md = sqrtf(dx * dx + dy * dy) / l.moonR;
            float a = (0.20f + 0.75f * powf(Hash01(i, 3, 503), 2.5f)) * (1.f - Smooth(0.45f, 0.82f, Y / l.horizon)) * Smooth(1.1f, 2.1f, md);
            float r = (0.55f + 0.75f * powf(Hash01(i, 4, 504), 4.f)) * k;
            if (a < 0.04f) continue;
            float tint = Hash01(i, 5, 505);
            V3 c2 = Mix({ 0.78f, 0.86f, 1.f }, { 1.f, 0.90f, 0.78f }, tint);
            int px = static_cast<int>(X * k), py = static_cast<int>(Y * k), R = static_cast<int>(r + 1.5f);
            for (int yy = py - R; yy <= py + R; yy++)
                for (int xx = px - R; xx <= px + R; xx++)
                {
                    if (xx < 0 || yy < 0 || xx >= W || yy >= H) continue;
                    float ddx = static_cast<float>(xx) + 0.5f - X * k, ddy = static_cast<float>(yy) + 0.5f - Y * k;
                    float q = Sat(r + 0.5f - sqrtf(ddx * ddx + ddy * ddy)) * a;
                    if (q <= 0.f) continue;
                    uint32_t& p = out.px[static_cast<size_t>(yy) * static_cast<size_t>(W) + static_cast<size_t>(xx)];
                    V3 o = { static_cast<float>((p >> 16) & 255) / 255.f, static_cast<float>((p >> 8) & 255) / 255.f, static_cast<float>(p & 255) / 255.f };
                    out.Put(xx, yy, Screen(o, c2 * q), 1.f);
                }
        }
    }

    // Uzaktaki anıt: ufuk sisine karışır; suda gündüz hâli görünür
    void Fade(Image& im, V3 fog, float amt, float yFoot, float S, bool below)
    {
        for (int y = 0; y < im.h; y++)
        {
            float d = (below ? static_cast<float>(y + im.y) - yFoot : yFoot - static_cast<float>(y + im.y)) / S;
            float a = below ? 0.55f * (1.f - Escher::Smooth(0.f, 9.f, d)) : 1.f;
            float f = Escher::Sat(amt + 0.34f * expf(-fmaxf(0.f, d) * 0.42f));
            for (int x = 0; x < im.w; x++)
            {
                uint32_t& p = im.px[static_cast<size_t>(y) * static_cast<size_t>(im.w) + static_cast<size_t>(x)];
                float al = static_cast<float>(p >> 24) / 255.f;
                if (al <= 0.f) continue;
                V3 c = { static_cast<float>((p >> 16) & 255) / 255.f, static_cast<float>((p >> 8) & 255) / 255.f, static_cast<float>(p & 255) / 255.f };
                im.Put(x, y, Escher::Mix(c, fog * al, f) * a, al * a);
            }
        }
    }

    // Bir görüntüyü atlasa toplamalı olarak ekler (gece + lamba katmanları tek karede birleşir)
    void Blend(Image& dst, const Image& im, int x0, int y0)
    {
        for (int y = 0; y < im.h; y++)
            for (int x = 0; x < im.w; x++)
            {
                uint32_t s = im.px[static_cast<size_t>(y) * static_cast<size_t>(im.w) + static_cast<size_t>(x)];
                uint32_t& o = dst.px[static_cast<size_t>(y0 + y + im.y) * static_cast<size_t>(dst.w) + static_cast<size_t>(x0 + x + im.x)];
                uint32_t r = 0;
                for (int sh = 0; sh < 32; sh += 8)
                {
                    uint32_t v = ((s >> sh) & 255) + ((o >> sh) & 255);
                    r |= (v > 255 ? 255 : v) << sh;
                }
                o = r;
            }
    }

    bool RenderArt(Escher::Pool& pool, const Settings& c, const Layout& l, float k, bool preview, Art& a)
    {
        using namespace Escher;
        a.k = k;
        PaintSky(pool, c, l, k, a.sky);
        if (pool.Cancelled()) return false;
        const Look look = MakeLook(c, preview);

        // yapı
        {
            Scene sc;
            BuildCitadel(sc);
            const float S = l.S * k;
            const float left = 10.0f, right = 8.1f, up = 11.9f;
            const float x0 = floorf((l.ox - left * l.S) * k), y0 = floorf((l.oy - up * l.S) * k);
            const int W = static_cast<int>((left + right) * S) + 2;
            const int H = static_cast<int>(fminf((l.H + l.S * 0.4f) * k - y0, (up + 23.f) * S)) + 1;
            a.citX = x0 / k;
            a.citY = y0 / k;
            Tracer t{ sc, look, S, l.ox * k - x0, l.oy * k - y0 };
            if (!t.Render(pool, W, H, a.cit, true, false)) return false;
        }

        // uzak anıtlar
        for (int i = 0; i < 2 && c.monuments; i++)
        {
            Scene sc;
            BuildFar(sc, i);
            const float S = l.farS * k;
            const float left = i ? 3.f : 9.f, right = i ? 10.f : 3.f, up = i ? 15.f : 9.f, down = 12.f;
            Tracer t{ sc, look, S, floorf(left * S) + 0.5f, floorf(up * S) + 0.5f };
            Layers L;
            if (!t.Render(pool, static_cast<int>((left + right) * S), static_cast<int>((up + down) * S), L, true, false)) return false;
            V3 fogN = Mix(Srgb(c.skyBot), V3{ 0.42f, 0.32f, 0.52f }, 0.42f), fogD = Mix(Srgb(c.dayTop), V3{ 1.f, 0.92f, 0.82f }, 0.5f);
            Fade(L.base, fogN, 0.46f, t.oy, S, false);
            Fade(L.day, fogD, 0.40f, t.oy, S, true);
            a.farX[i] = l.farX[i] - t.ox / k;
            a.farYY[i] = l.farY - t.oy / k;
            a.farArt[i] = static_cast<Image&&>(L.base);
            a.farDay[i] = static_cast<Image&&>(L.day);
        }

        // yürüyüşçüler: 2 pelerin × 4 yön × 8 adım karesi
        {
            const float S = l.S * k;
            const int cw = static_cast<int>(1.30f * S) + 2, ch = static_cast<int>(1.42f * S) + 2;
            a.cell[0] = cw;
            a.cell[1] = ch;
            a.cellOx = floorf(static_cast<float>(cw) * 0.5f) + 0.5f;
            a.cellOy = floorf(static_cast<float>(ch) * 0.76f) + 0.5f;
            a.walkers.Size(cw * kFrames, ch * 4 * kCloaks);
            Look lw = look;
            lw.ao = preview ? 4 : 10;
            lw.shadow = 1;
            for (int q = 0; q < kCloaks; q++)
            {
                lw.albedo[M_CLOAK] = Lin(q ? 0x335C82 : 0x9C4030);
                for (int d = 0; d < 4; d++)
                    for (int f = 0; f < kFrames; f++)
                    {
                        if (pool.Cancelled()) return false;
                        Scene sc;
                        BuildWalker(sc, d, static_cast<float>(f) / kFrames, true);
                        Tracer t{ sc, lw, S, a.cellOx, a.cellOy };
                        Layers L;
                        if (!t.Render(pool, cw, ch, L, false, false)) return false;
                        Blend(a.walkers, L.base, f * cw, (q * 4 + d) * ch);
                        Blend(a.walkers, L.light, f * cw, (q * 4 + d) * ch);
                    }
            }
        }

        // avlunun üstünde dönen üç küp bileşimi (Escher'in "Şelale"sindeki kule başlığı)
        {
            const float S = l.S * k;
            const int c0 = static_cast<int>(1.40f * S) + 2, cols = 6;
            a.solid.Size(c0 * cols, c0 * ((kSpin + cols - 1) / cols));
            Look lw = look;
            lw.ao = preview ? 4 : 10;
            for (int f = 0; f < kSpin; f++)
            {
                if (pool.Cancelled()) return false;
                Scene sc;
                BuildSolid(sc, 1.57079633f * static_cast<float>(f) / kSpin);
                Tracer t{ sc, lw, S, static_cast<float>(c0) * 0.5f, static_cast<float>(c0) * 0.5f };
                Layers L;
                if (!t.Render(pool, c0, c0, L, false, false)) return false;
                Blend(a.solid, L.base, (f % cols) * c0, (f / cols) * c0);
                Blend(a.solid, L.light, (f % cols) * c0, (f / cols) * c0);
            }
        }

        // akan su dokusu: ince uzun parıltı telleri
        {
            const int w = 48, h = 256;
            a.flow.Size(w, h);
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                {
                    float v = 0.f;
                    for (int i = 0; i < 46; i++)
                    {
                        float cx = Hash01(i, 1, 900) * w, cy = Hash01(i, 2, 900) * h, len = 18.f + 46.f * Hash01(i, 3, 900), wd = 0.8f + 1.5f * Hash01(i, 4, 900);
                        float dy = fabsf(static_cast<float>(y) - cy);
                        if (dy > h * 0.5f) dy = static_cast<float>(h) - dy;
                        float dx = static_cast<float>(x) - cx;
                        float e = 1.f - dy / len;
                        if (e > 0.f) v += e * e * expf(-dx * dx / (wd * wd)) * (0.25f + 0.75f * Hash01(i, 5, 900));
                    }
                    float side = Smooth(0.f, 5.f, static_cast<float>(x)) * Smooth(0.f, 5.f, static_cast<float>(w - 1 - x));
                    v = Sat(v) * side;
                    a.flow.Put(x, y, V3{ v, v, v }, v);
                }
        }
        return !pool.Cancelled();
    }

    // Tek seferlik arka plan işi
    struct Job
    {
        Settings cfg;
        Layout lay;
        float k = 1.f;
        Art art;
        std::atomic<bool> cancel{ false }, done{ false };
        bool ok = false;
        HANDLE thread = nullptr;

        static int Cores()
        {
            SYSTEM_INFO si;
            GetSystemInfo(&si);
            int n = static_cast<int>(si.dwNumberOfProcessors) - 1;
            return n < 1 ? 1 : (n > 10 ? 10 : n);
        }

        void Run(bool preview)
        {
            ThreadPool pool;
            pool.threads = Cores();
            pool.cancel = &cancel;
            ok = RenderArt(pool, cfg, lay, k, preview, art);
            done.store(true);
        }

        static DWORD WINAPI Proc(LPVOID p)
        {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
            static_cast<Job*>(p)->Run(false);
            return 0;
        }

        void Start()
        {
            thread = CreateThread(nullptr, 0, Proc, this, 0, nullptr);
            if (!thread) Run(false);
        }

        void Stop()
        {
            cancel.store(true);
            if (thread) { WaitForSingleObject(thread, INFINITE); CloseHandle(thread); thread = nullptr; }
        }
    };

    // ────────────────────────── Ekran kartındaki kopyalar ──────────────────────────

    struct Sprite
    {
        ID2D1Bitmap* bmp = nullptr;
        float x = 0.f, y = 0.f, w = 0.f, h = 0.f; // DIP
        float pw = 0.f, ph = 0.f;                 // piksel
        void Release() { SafeRelease(bmp); }

        void Upload(const AetherHostApi* h_, const Image& im, float ox, float oy, float k)
        {
            Release();
            if (im.w < 1 || im.h < 1 || im.px.empty()) return;
            D2D1_BITMAP_PROPERTIES bp = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            h_->rt->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(im.w), static_cast<UINT32>(im.h)), im.px.data(), static_cast<UINT32>(im.w) * 4u, bp, &bmp);
            x = ox + static_cast<float>(im.x) / k;
            y = oy + static_cast<float>(im.y) / k;
            w = static_cast<float>(im.w) / k;
            h = static_cast<float>(im.h) / k;
            pw = static_cast<float>(im.w);
            ph = static_cast<float>(im.h);
        }

        void Draw(ID2D1RenderTarget* rt, float dx, float dy, float op) const
        {
            if (!bmp || op <= 0.003f) return;
            rt->DrawBitmap(bmp, D2D1::RectF(x + dx, y + dy, x + dx + w, y + dy + h), op > 1.f ? 1.f : op, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        }
    };

    struct ArtGpu
    {
        Sprite sky, base, light, day, farArt[2], farDay[2], walkers, flow, solid;
        float k = 1.f, cellOx = 0.f, cellOy = 0.f;
        int cell[2] = {};
        bool ready = false;

        void Release()
        {
            for (Sprite* s : { &sky, &base, &light, &day, &farArt[0], &farArt[1], &farDay[0], &farDay[1], &walkers, &flow, &solid }) s->Release();
            ready = false;
        }

        void Upload(const AetherHostApi* h, const Art& a)
        {
            Release();
            k = a.k;
            sky.Upload(h, a.sky, 0.f, 0.f, k);
            sky.w = h->W;
            sky.h = h->H;
            base.Upload(h, a.cit.base, a.citX, a.citY, k);
            light.Upload(h, a.cit.light, a.citX, a.citY, k);
            day.Upload(h, a.cit.day, a.citX, a.citY, k);
            for (int i = 0; i < 2; i++)
            {
                farArt[i].Upload(h, a.farArt[i], a.farX[i], a.farYY[i], k);
                farDay[i].Upload(h, a.farDay[i], a.farX[i], a.farYY[i], k);
            }
            walkers.Upload(h, a.walkers, 0.f, 0.f, 1.f);
            flow.Upload(h, a.flow, 0.f, 0.f, 1.f);
            solid.Upload(h, a.solid, 0.f, 0.f, 1.f);
            cell[0] = a.cell[0];
            cell[1] = a.cell[1];
            cellOx = a.cellOx;
            cellOy = a.cellOy;
            ready = sky.bmp && base.bmp;
        }
    };

    struct Walker { float s, speed, stride; int cloak; bool down; };
    struct Bird { float x, y, phase, size; };
    struct Twinkle { float x, y, phase, speed, r; };

    struct EscherScene
    {
        Settings cfg;
        Layout lay;
        Job* job = nullptr;        // çalışan ya da sonucu saklanan iş
        ArtGpu art, old;           // yeni görüntü eskisinin üstüne yumuşakça gelir
        float blend = 1.f;
        bool sync = false;         // önizleme/ekran görüntüsü üretimi: hazır olmadan kare çizilmez
        bool active = false;

        GlowSprite glow, soft, mist, shade;
        ID2D1PathGeometry* bird = nullptr;

        Walker walkers[kMaxWalkers];
        Bird birds[kMaxBirds];
        Twinkle twinkles[kTwinkles];
        int walkerN = 13;
        bool simInit = false;

        float t = 0.f, flow = 0.f, fall = 0.f, bass = 0.f, px = 0.f, py = 0.f;
        float birdT = -6.f;
    };

    float BakeScale(const AetherHostApi* h, const Layout& l)
    {
        float k = Clampf(h->scale * h->renderK, 0.5f, 2.5f);
        // 4K ve üstünde yapı en çok ~3,2 milyon piksel; sonrasında çift doğrusal büyütme yeterlidir
        float px = l.S * l.S * k * k * 18.f * 24.f;
        if (px > 3.2e6f) k *= sqrtf(3.2e6f / px);
        return k;
    }

    void StopJob(EscherScene* s)
    {
        if (!s->job) return;
        s->job->Stop();
        delete s->job;
        s->job = nullptr;
    }

    void ReleaseDevice(EscherScene* s)
    {
        s->art.Release();
        s->old.Release();
        s->glow.Release();
        s->soft.Release();
        s->mist.Release();
        s->shade.Release();
        s->blend = 1.f;
    }

    // Hızlı, düşük çözünürlüklü ilk görüntü: tam kalite arka planda hesaplanırken ekran boş kalmaz
    void ShowPreview(EscherScene* s, const AetherHostApi* h, float k)
    {
        Job* p = new (std::nothrow) Job();
        if (!p) return;
        p->cfg = s->cfg;
        p->lay = s->lay;
        p->k = k * 0.25f;
        p->Run(true);
        if (p->ok) s->art.Upload(h, p->art);
        delete p;
    }

    void StartArt(EscherScene* s, const AetherHostApi* h)
    {
        StopJob(s);
        s->lay = Layout::For(h->W, h->H);
        Job* j = new (std::nothrow) Job();
        if (!j) return;
        j->cfg = s->cfg;
        j->lay = s->lay;
        j->k = BakeScale(h, s->lay);
        s->job = j;
        if (s->sync) { j->Run(false); return; }
        if (!s->art.ready) ShowPreview(s, h, j->k);
        j->Start();
    }

    void EnsureDevice(EscherScene* s, const AetherHostApi* h)
    {
        if (!h->rt || h->W < 16.f || h->H < 16.f) return;
        if (!s->glow.bmp) s->glow.Bake(h, { { 0.f, CF(Hex(s->cfg.lamp), 0.95f) }, { 0.22f, CF(Hex(s->cfg.lamp), 0.42f) }, { 0.55f, CF(Hex(s->cfg.lamp), 0.11f) }, { 1.f, CF(Hex(s->cfg.lamp), 0.f) } }, 128);
        if (!s->soft.bmp) s->soft.BakeRadial(h, { 1.f, 1.f, 1.f }, 0.9f, 64);
        if (!s->mist.bmp)
        {
            AetherColor3 m = Lerp(Hex(s->cfg.skyBot), { 1.f, 0.90f, 0.84f }, 0.62f);
            s->mist.Bake(h, { { 0.f, CF(m, 0.55f) }, { 0.45f, CF(m, 0.24f) }, { 1.f, CF(m, 0.f) } }, 128);
        }
        if (!s->shade.bmp) s->shade.BakeRadial(h, { 0.07f, 0.03f, 0.12f }, 0.80f, 64);

        const bool stale = s->lay.W != h->W || s->lay.H != h->H;
        if (stale && s->job) StopJob(s);
        if (stale || (!s->job && !s->art.ready))
        {
            if (stale) { s->art.Release(); s->old.Release(); s->blend = 1.f; }
            StartArt(s, h);
        }
        if (s->job && s->job->done.load())
        {
            Job* j = s->job;
            const bool fresh = !s->sync || !s->art.ready;
            if (j->ok && fresh)
            {
                s->old.Release();
                s->old = s->art;
                s->art = ArtGpu();
                s->art.Upload(h, j->art);
                s->blend = s->old.ready && !s->sync ? 0.f : 1.f;
            }
            if (!s->sync) StopJob(s); // büyük CPU kopyaları bırakılır; cihaz kaybında yeniden hesaplanır
        }
    }

    void InitSim(EscherScene* s)
    {
        Rng r(0xE5C4E8u);
        for (int i = 0; i < kMaxWalkers; i++)
        {
            Walker& w = s->walkers[i];
            w.down = i % 4 == 3;
            w.speed = w.down ? 0.42f : 0.46f;
            w.stride = r.Next();
            w.cloak = w.down ? 1 : (r.Next() < 0.25f ? 1 : 0);
        }
        for (int i = 0; i < kMaxBirds; i++)
        {
            float side = i & 1 ? 1.f : -1.f, rank = static_cast<float>((i + 1) / 2);
            s->birds[i] = { -rank * 0.62f + (r.Next() - 0.5f) * 0.18f, side * rank * 0.30f + (r.Next() - 0.5f) * 0.16f, r.Next() * kTau, 0.85f + 0.3f * r.Next() };
        }
        for (Twinkle& w : s->twinkles) w = { r.Next(), powf(r.Next(), 1.3f) * 0.42f, r.Next() * kTau, 0.5f + r.Next() * 1.1f, 0.8f + r.Next() * 0.7f };
        s->simInit = true;
    }

    void ApplyCounts(EscherScene* s)
    {
        s->walkerN = static_cast<int>(Clampf(13.f * s->cfg.walkers + 0.5f, 0.f, static_cast<float>(kMaxWalkers)));
        // çıkanlar ve inenler kendi şeritlerinde eşit aralıkla yürür
        int up = 0, down = 0, iu = 0, id = 0;
        for (int i = 0; i < s->walkerN; i++) (s->walkers[i].down ? down : up)++;
        for (int i = 0; i < s->walkerN; i++)
        {
            Walker& w = s->walkers[i];
            float f = w.down ? (static_cast<float>(id++) + 0.35f) / static_cast<float>(down) : static_cast<float>(iu++) / static_cast<float>(up);
            w.s = Escher::kLoop * (f - floorf(f));
        }
    }

    void Step(EscherScene* s, float dt, float bass, float tx, float ty)
    {
        dt = Clampf(dt, 0.f, 0.1f);
        const float d = dt * s->cfg.speed;
        s->t += d;
        s->flow += d * s->cfg.waterfall;
        s->fall += d * s->cfg.waterfall;
        if (s->flow > 4096.f) s->flow -= 4096.f;
        if (s->fall > 4096.f) s->fall -= 4096.f;
        bass = Clampf(bass, 0.f, 1.f) * s->cfg.bass;
        s->bass += (bass - s->bass) * (1.f - expf(-dt * (bass > s->bass ? 12.f : 3.5f)));
        const float e = 1.f - expf(-dt * 2.6f);
        s->px += (tx - s->px) * e;
        s->py += (ty - s->py) * e;
        for (int i = 0; i < kMaxWalkers; i++)
        {
            Walker& w = s->walkers[i];
            float m = w.speed * d;
            w.s += w.down ? -m : m;
            if (w.s >= Escher::kLoop) w.s -= Escher::kLoop;
            if (w.s < 0.f) w.s += Escher::kLoop;
            w.stride += m / 0.46f;
            w.stride -= floorf(w.stride);
        }
        s->birdT += d;
        if (s->birdT > 62.f) s->birdT = 0.f;
        if (s->blend < 1.f) s->blend = fminf(1.f, s->blend + dt / 1.1f);
        else if (s->old.ready) s->old.Release();
    }

    // ────────────────────────── Çizim ──────────────────────────

    struct View
    {
        ID2D1RenderTarget* rt;
        const Layout& l;
        float dx, dy; // yapının paralaks kayması
        D2D1_POINT_2F At(V3 p) const
        {
            float x, y;
            Escher::Project(p, x, y);
            return Point2F(l.ox + x * l.S + dx, l.oy + y * l.S + dy);
        }
    };

    // Dokuyu dünya düzlemine serer: o köşesinden a (akış) ve b (genişlik) yönlerinde
    void DrawFlow(EscherScene* s, const View& v, V3 o, V3 along, V3 across, float repeat, float scroll, float op)
    {
        const Sprite& f = s->art.flow;
        if (!f.bmp) return;
        D2D1_POINT_2F p = v.At(o), a = v.At(o + along), b = v.At(o + across);
        const float tw = f.w, th = f.h;
        float span = th * repeat;                      // yüzey boyunca doku uzunluğu
        float off = scroll - floorf(scroll);
        off *= th;
        D2D1::Matrix3x2F m((b.x - p.x) / tw, (b.y - p.y) / tw, (a.x - p.x) / span, (a.y - p.y) / span, p.x, p.y);
        v.rt->SetTransform(m);
        // doku aşağı doğru kayar; dikişte iki parça halinde çizilir
        float y = 0.f, src = th - off;
        while (y < span - 0.01f)
        {
            float n = fminf(th - src, span - y);
            if (n > 0.01f)
            {
                D2D1_RECT_F sr = D2D1::RectF(0.f, src, tw, src + n);
                v.rt->DrawBitmap(f.bmp, D2D1::RectF(0.f, y, tw, y + n), op, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &sr);
            }
            y += n;
            src = 0.f;
        }
        v.rt->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    void DrawWalkerSprite(EscherScene* s, ID2D1RenderTarget* rt, D2D1_POINT_2F foot, int dir, int cloak, float stride, float op)
    {
        const ArtGpu& a = s->art;
        if (!a.walkers.bmp) return;
        int f = static_cast<int>(stride * kFrames) % kFrames;
        D2D1_RECT_F src = D2D1::RectF(static_cast<float>(f * a.cell[0]), static_cast<float>((cloak * 4 + dir) * a.cell[1]),
                                      static_cast<float>((f + 1) * a.cell[0]), static_cast<float>((cloak * 4 + dir + 1) * a.cell[1]));
        float x = foot.x - a.cellOx / a.k, y = foot.y - a.cellOy / a.k;
        rt->DrawBitmap(a.walkers.bmp, D2D1::RectF(x, y, x + static_cast<float>(a.cell[0]) / a.k, y + static_cast<float>(a.cell[1]) / a.k), op, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &src);
    }

    void DrawWalkers(EscherScene* s, const AetherHostApi* h, const View& v, float lamp)
    {
        struct Item { float key; D2D1_POINT_2F p; int dir, cloak; float stride; bool down; };
        Item it[kMaxWalkers];
        int n = 0;
        for (int i = 0; i < s->walkerN; i++)
        {
            const Walker& w = s->walkers[i];
            int dir = 0;
            V3 p = Escher::RingPoint(w.s, dir);
            // inenler iç şeritten, çıkanlar dış şeritten yürür
            float lane = w.down ? -0.20f : 0.17f;
            if (dir == 0) p.y -= lane;
            else if (dir == 1) p.x += lane;
            else if (dir == 2) p.y += lane;
            else p.x -= lane;
            Item q = { 0.f, v.At(p), w.down ? (dir + 2) & 3 : dir, w.cloak, w.stride, w.down };
            q.key = q.p.y;
            int j = n++;
            while (j > 0 && it[j - 1].key > q.key) { it[j] = it[j - 1]; j--; }
            it[j] = q;
        }
        const float S = v.l.S;
        for (int i = 0; i < n; i++)
        {
            s->shade.Draw(h, it[i].p.x + S * 0.10f, it[i].p.y - S * 0.02f, S * 0.30f, S * 0.15f, 0.55f);
            s->glow.Draw(h, it[i].p.x, it[i].p.y, S * 0.95f, S * 0.52f, 0.34f * lamp);
        }
        for (int i = 0; i < n; i++)
        {
            DrawWalkerSprite(s, v.rt, it[i].p, it[i].dir, it[i].cloak, it[i].stride, 1.f);
            const float c[4] = { 1.f, -1.f, -1.f, 1.f };
            s->glow.Draw(h, it[i].p.x + c[it[i].dir] * S * 0.22f, it[i].p.y - S * 0.42f, S * 0.40f, S * 0.40f, 0.62f * lamp);
        }
    }

    // Kulenin duvarında dümdüz yukarı yürüyen kişi: izometride eksenler yer değiştirince figür 120° döner
    void DrawWallWalker(EscherScene* s, const AetherHostApi* h, const View& v, float lamp)
    {
        const float zLo = Escher::kCourtZ + 0.75f, zHi = Escher::kCourtZ + 5.0f, len = zHi - zLo;
        float u = s->t * 0.30f + 1.4f;
        float c = u / (len + 1.6f);
        float z = (c - floorf(c)) * (len + 1.6f) - 0.8f;
        float op = Escher::Smooth(-0.5f, 0.35f, z) * (1.f - Escher::Smooth(len - 0.35f, len + 0.5f, z));
        if (op <= 0.01f) return;
        D2D1_POINT_2F p = v.At({ 1.02f, 5.42f, zLo + z });
        const float S = v.l.S;
        s->shade.Draw(h, p.x, p.y + S * 0.08f, S * 0.16f, S * 0.26f, 0.5f * op);
        s->glow.Draw(h, p.x, p.y, S * 0.6f, S * 0.8f, 0.26f * lamp * op);
        v.rt->SetTransform(D2D1::Matrix3x2F::Rotation(-120.f, p));
        DrawWalkerSprite(s, v.rt, p, 0, 0, u / 0.46f - floorf(u / 0.46f), op);
        v.rt->SetTransform(D2D1::Matrix3x2F::Identity());
        s->glow.Draw(h, p.x - S * 0.36f, p.y - S * 0.05f, S * 0.40f, S * 0.40f, 0.55f * lamp * op);
    }

    void DrawWater(EscherScene* s, const AetherHostApi* h, const View& v)
    {
        using namespace Escher;
        const V3 b = kPool;
        const float w = kBeam - 0.16f, L = kTri, S = v.l.S;
        const float q = s->flow * 0.16f;
        // havuzdan köşeye, köşeden tepeye: su düz akar, göz onu yükseliyor görür
        DrawFlow(s, v, { b.x - kBeam - 2.f * w, b.y - w, b.z }, { -(L - kBeam - 3.f * w), 0.f, 0.f }, { 0.f, 2.f * w, 0.f }, 2.0f, q, 0.62f);
        DrawFlow(s, v, { b.x - L - w, b.y + w, b.z }, { 0.f, -(L + w), 0.f }, { 2.f * w, 0.f, 0.f }, 2.9f, q + 0.35f, 0.62f);
        // şelale: dudaktan havuza düşen iki kat tül
        {
            const float f = kFall - 0.02f;
            V3 top = { b.x + kBeam + 0.10f, b.y + f, b.z + L };
            V3 down = { 0.10f, 0.f, -L + 0.02f }, side = { 0.f, -2.f * f, 0.f };
            D2D1_POINT_2F p = v.At(top), a = v.At(top + side), z = v.At(top + down);
            AetherColor3 wc = Lerp(Hex(s->cfg.water), { 1.f, 1.f, 1.f }, 0.42f);
            // gövde: tek renk eğik dörtgen (yumuşak doku olarak soft yerine düz fırça)
            h->solid->SetColor(CF(wc, 0.50f));
            v.rt->SetTransform(D2D1::Matrix3x2F(a.x - p.x, a.y - p.y, z.x - p.x, z.y - p.y, p.x, p.y));
            v.rt->FillRectangle(D2D1::RectF(0.f, 0.f, 1.f, 1.f), h->solid);
            v.rt->SetTransform(D2D1::Matrix3x2F::Identity());
            DrawFlow(s, v, top, down, side, 1.5f, s->fall * 0.72f, 0.85f);
            DrawFlow(s, v, top, down, side, 0.9f, s->fall * 0.52f + 0.4f, 0.60f);
        }
        // köpük ve ince serpinti
        V3 foot = { b.x + kBeam + 0.24f, b.y, b.z };
        for (int i = 0; i < 6; i++)
        {
            float ph = s->fall * 0.9f + static_cast<float>(i) / 6.f;
            ph -= floorf(ph);
            float o = (static_cast<float>(i) / 5.f - 0.5f) * 2.f;
            D2D1_POINT_2F p = v.At(foot + V3{ 0.10f + ph * 0.22f, o * (kFall + ph * 0.14f), 0.f });
            float r = S * (0.10f + 0.24f * ph);
            s->soft.Draw(h, p.x, p.y, r, r * 0.55f, 0.60f * (1.f - ph));
        }
        D2D1_POINT_2F p = v.At(foot);
        s->soft.Draw(h, p.x, p.y - S * 0.12f, S * 0.80f, S * 0.55f, 0.24f + 0.04f * sinf(s->t * 2.1f));
    }

    // Yansımayı ince yatay şeritlere bölüp her birini hafifçe kaydırır: canlı su dalgası, tek bitmap
    void DrawRippled(const Sprite& sp, ID2D1RenderTarget* rt, float dx, float dy, float t, float S, float amp, float op, float yTop)
    {
        if (!sp.bmp || op <= 0.f) return;
        const float kx = sp.pw / sp.w, ky = sp.ph / sp.h;
        // Şerit sınırları tam piksele oturur ve kenar yumuşatma kapatılır: şeritler arasında çizgi görünmez
        const float step = floorf(fmaxf(2.f, S * 0.075f * ky) + 0.5f) / ky;
        const float oy = floorf((sp.y + dy) * ky + 0.5f) / ky;
        rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
        for (float a = 0.f; a < sp.h - 0.01f; a += step)
        {
            float b = fminf(a + step, sp.h);
            float d = fmaxf(0.f, (sp.y + a - yTop) / S);
            float g = amp * S * (0.008f + 0.013f * d / (1.f + 0.22f * d));
            float off = g * (sinf(d * 3.3f - t * 1.15f) + 0.55f * sinf(d * 7.1f + t * 1.6f + 1.3f));
            D2D1_RECT_F src = D2D1::RectF(0.f, a * ky, sp.w * kx, b * ky);
            rt->DrawBitmap(sp.bmp, D2D1::RectF(sp.x + dx + off, oy + a, sp.x + dx + off + sp.w, oy + b), op, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &src);
        }
        rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    }

    void DrawBack(const AetherHostApi* h, const ArtGpu& a, float op, float mx, float my)
    {
        a.sky.Draw(h->rt, 0.f, 0.f, op);
        for (int i = 0; i < 2; i++)
        {
            a.farArt[i].Draw(h->rt, mx * 0.35f, my * 0.25f, op);
            a.farDay[i].Draw(h->rt, mx * 0.35f, my * 0.25f, op);
        }
    }

    void DrawCitadel(EscherScene* s, const AetherHostApi* h, const ArtGpu& a, float op, float light, float mx, float my)
    {
        const Layout& l = s->lay;
        DrawRippled(a.day, h->rt, mx, my, s->t, l.S, s->cfg.ripple, op * (s->cfg.day ? 1.f : 0.56f), l.horizon);
        a.base.Draw(h->rt, mx, my, op);
        a.light.Draw(h->rt, mx, my, op * light);
    }

    // Altın cisim: avlunun üstünde ağır ağır döner, müzikle parlar
    void DrawSolid(EscherScene* s, const AetherHostApi* h, float mx, float my, float lamp)
    {
        const ArtGpu& a = s->art;
        if (!a.solid.bmp) return;
        const Layout& l = s->lay;
        float x, y;
        Escher::Project(Escher::kSolidAt, x, y);
        x = l.ox + x * l.S + mx;
        y = l.oy + (y - 0.10f * sinf(s->t * 0.8f)) * l.S + my;
        s->glow.Draw(h, x, y + l.S * 0.25f, l.S * 1.9f, l.S * 1.3f, 0.46f * lamp);
        float f = s->t * 5.0f;
        int i = static_cast<int>(f) % kSpin;
        float mix = f - floorf(f);
        const float c = a.solid.w / 6.f, r = c * 0.5f / a.k;
        for (int q = 0; q < 2; q++)
        {
            int j = (i + q) % kSpin;
            D2D1_RECT_F src = D2D1::RectF(static_cast<float>(j % 6) * c, static_cast<float>(j / 6) * c, static_cast<float>(j % 6 + 1) * c, static_cast<float>(j / 6 + 1) * c);
            h->rt->DrawBitmap(a.solid.bmp, D2D1::RectF(x - r, y - r, x + r, y + r), q ? mix : 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &src);
        }
    }

    void EnsureBird(EscherScene* s, const AetherHostApi* h)
    {
        if (s->bird) return;
        ID2D1GeometrySink* k = nullptr;
        ID2D1PathGeometry* g = NewPath(h, &k);
        if (!g) return;
        // Escher'in kuşları gibi köşeli: gövde + iki kanat (y yönünde ölçeklenince kanat çırpar)
        k->SetFillMode(D2D1_FILL_MODE_WINDING);
        k->BeginFigure(Point2F(1.0f, 0.02f), D2D1_FIGURE_BEGIN_FILLED);
        k->AddBezier(D2D1::BezierSegment(Point2F(0.75f, -0.10f), Point2F(0.45f, -0.10f), Point2F(0.28f, -0.08f)));
        k->AddBezier(D2D1::BezierSegment(Point2F(0.10f, -0.45f), Point2F(-0.25f, -0.95f), Point2F(-0.70f, -1.25f)));
        k->AddBezier(D2D1::BezierSegment(Point2F(-0.55f, -0.75f), Point2F(-0.42f, -0.35f), Point2F(-0.35f, -0.03f)));
        k->AddLine(Point2F(-1.05f, 0.10f));
        k->AddLine(Point2F(-0.72f, 0.16f));
        k->AddLine(Point2F(-0.98f, 0.30f));
        k->AddBezier(D2D1::BezierSegment(Point2F(-0.40f, 0.26f), Point2F(0.55f, 0.24f), Point2F(1.0f, 0.02f)));
        k->EndFigure(D2D1_FIGURE_END_CLOSED);
        k->Close();
        k->Release();
        s->bird = g;
    }

    void DrawBirds(EscherScene* s, const AetherHostApi* h, float mx, float my)
    {
        if (!s->cfg.birds || s->birdT < 0.f || s->birdT > 34.f) return;
        EnsureBird(s, h);
        if (!s->bird) return;
        const Layout& l = s->lay;
        const float S = l.S;
        float p = s->birdT / 34.f;
        float x0 = l.moonX - S * 12.f + p * (l.W * 0.35f + S * 24.f), y0 = l.moonY + S * (1.4f - 3.2f * p) + sinf(s->t * 0.35f) * S * 0.25f;
        float fade = Escher::Smooth(0.f, 0.10f, p) * (1.f - Escher::Smooth(0.72f, 1.f, p));
        for (int i = 0; i < kMaxBirds; i++)
        {
            const Bird& b = s->birds[i];
            float x = x0 + b.x * S * 1.5f + mx * 0.6f + sinf(s->t * 0.5f + b.phase) * S * 0.08f, y = y0 + b.y * S * 1.5f + my * 0.6f;
            // Gündüz ve Gece: ayın önünde koyu, gökte açık
            float dx = (x - l.moonX) / l.moonR, dy = (y - l.moonY) / l.moonR;
            float in = 1.f - Escher::Smooth(0.92f, 1.06f, sqrtf(dx * dx + dy * dy));
            AetherColor3 c = Lerp({ 0.98f, 0.93f, 0.88f }, { 0.16f, 0.13f, 0.27f }, in);
            float beat = sinf(s->t * (5.2f + b.size) + b.phase);
            float glide = 0.5f + 0.5f * sinf(s->t * 0.6f + b.phase);
            float flap = 0.25f + 0.75f * (0.5f + 0.5f * beat) * (0.35f + 0.65f * glide);
            float z = S * 0.21f * b.size;
            h->solid->SetColor(CF(c, 0.92f * fade));
            h->rt->SetTransform(D2D1::Matrix3x2F(z, -z * 0.10f, 0.f, z * flap, x, y));
            h->rt->FillGeometry(s->bird, h->solid);
        }
        h->rt->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    void DrawScene(EscherScene* s, const AetherHostApi* h)
    {
        EnsureDevice(s, h);
        ID2D1RenderTarget* rt = h->rt;
        if (!s->art.ready)
        {
            rt->Clear(CF(Hex(s->cfg.skyTop), 1.f));
            return;
        }
        const Layout& l = s->lay;
        const float S = l.S;
        const float mx = -s->px * S * 0.34f, my = -s->py * S * 0.18f;
        const float breath = 0.5f + 0.5f * sinf(s->t * 0.55f);
        const float lamp = s->cfg.glow * (0.90f + 0.08f * breath + 0.03f * sinf(s->t * 3.7f) + 0.35f * s->bass);
        const float light = Clampf(s->cfg.glow * (0.74f + 0.06f * breath + 0.42f * s->bass), 0.f, 1.f);

        const bool fading = s->blend < 1.f && s->old.ready;
        if (fading) DrawBack(h, s->old, 1.f, mx, my);
        DrawBack(h, s->art, s->blend, mx, my);

        // göz kırpan yıldızlar
        for (const Twinkle& w : s->twinkles)
        {
            float x = w.x * l.W, y = w.y * l.H, dx = x - l.moonX, dy = y - l.moonY;
            if (dx * dx + dy * dy < l.moonR * l.moonR * 2.2f) continue;
            float b = 0.5f + 0.5f * sinf(s->t * w.speed + w.phase);
            b *= b * b;
            s->soft.Draw(h, x, y, w.r * 2.6f, w.r * 2.6f, 0.75f * b);
        }

        View v = { rt, l, mx, my };
        DrawBirds(s, h, mx, my);
        if (fading) DrawCitadel(s, h, s->old, 1.f, light, mx, my);
        DrawCitadel(s, h, s->art, s->blend, light, mx, my);
        DrawSolid(s, h, mx, my, lamp);
        DrawWallWalker(s, h, v, lamp);
        DrawWater(s, h, v);
        DrawWalkers(s, h, v, lamp);

        // kule feneri ve suda süzülen ince sis
        D2D1_POINT_2F top = v.At({ 1.55f, 4.55f, Escher::kCourtZ + 6.36f });
        s->glow.Draw(h, top.x, top.y, S * 3.4f, S * 3.4f, 0.42f * lamp);
        for (int i = 0; i < 4; i++)
        {
            float f = static_cast<float>(i);
            float x = l.W * (0.12f + 0.26f * f) + sinf(s->t * (0.045f + 0.01f * f) + f * 1.9f) * l.W * 0.07f + mx * (0.6f + 0.2f * f);
            float y = l.horizon + S * (0.15f + 0.42f * f * (i & 1 ? 1.f : 0.35f));
            s->mist.Draw(h, x, y, l.W * 0.20f, S * 0.85f, 0.42f + 0.10f * sinf(s->t * 0.12f + f));
        }
    }

    // ────────────────────────── Eklenti geri çağrıları ──────────────────────────

    void* PlgCreate(const AetherHostApi*) { return new (std::nothrow) EscherScene(); }

    void PlgDestroy(void* p)
    {
        EscherScene* s = static_cast<EscherScene*>(p);
        if (!s) return;
        StopJob(s); // iş parçacığı bitmeden DLL bellekten atılmamalı
        ReleaseDevice(s);
        SafeRelease(s->bird);
        delete s;
    }

    void PlgOnEnter(void* p, const AetherHostApi* h)
    {
        EscherScene* s = static_cast<EscherScene*>(p);
        s->cfg = ReadSettings(h);
        s->active = true;
        if (!s->simInit) InitSim(s);
        ApplyCounts(s);
        EnsureDevice(s, h);
    }

    void PlgOnExit(void* p)
    {
        EscherScene* s = static_cast<EscherScene*>(p);
        StopJob(s);
        ReleaseDevice(s);
        s->active = false;
        s->sync = false;
    }

    void PlgOnResize(void* p, const AetherHostApi* h) { EnsureDevice(static_cast<EscherScene*>(p), h); }

    void PlgOnDeviceLost(void* p) { ReleaseDevice(static_cast<EscherScene*>(p)); }

    void PlgOnThemeChanged(void*, const AetherHostApi*) {}

    void PlgOnConfigReload(void* p, const AetherHostApi* h)
    {
        EscherScene* s = static_cast<EscherScene*>(p);
        const Settings prev = s->cfg;
        s->cfg = ReadSettings(h);
        if (s->cfg.walkers != prev.walkers) ApplyCounts(s);
        if (!s->active || s->cfg.SameImage(prev)) return;
        s->glow.Release();
        s->mist.Release();
        if (h->rt) StartArt(s, h);
    }

    void PlgWarmUp(void* p, const AetherHostApi* h, double)
    {
        EscherScene* s = static_cast<EscherScene*>(p);
        s->sync = true;
        if (s->job && s->job->thread) StopJob(s);
        if (!s->job && h->rt) StartArt(s, h);
        s->birdT = 7.5f;
        for (int i = 0; i < 120; i++) Step(s, 1.f / 30.f, 0.f, 0.f, 0.f);
    }

    void PlgUpdate(void* p, const AetherHostApi* h, const AetherFrameState* fs)
    {
        EscherScene* s = static_cast<EscherScene*>(p);
        float tx = 0.f, ty = 0.f;
        if (fs->mAct > 0.f && h->W > 0.f && h->H > 0.f)
        {
            tx = Clampf(fs->mx / h->W * 2.f - 1.f, -1.f, 1.f) * fs->mAct * s->cfg.parallax;
            ty = Clampf(fs->my / h->H * 2.f - 1.f, -1.f, 1.f) * fs->mAct * s->cfg.parallax;
        }
        Step(s, fs->dt, static_cast<float>(fs->bass), tx, ty);
    }

    void PlgDraw(void* p, const AetherHostApi* h, const AetherFrameState*) { DrawScene(static_cast<EscherScene*>(p), h); }

    const AetherSceneDesc kDesc = {
        AETHER_PLUGIN_API_VERSION, sizeof(AetherSceneDesc), L"escher_citadel", L"İmkânsız Mimari", AETHER_SCENE_NONE,
        PlgCreate, PlgDestroy, PlgOnEnter, PlgOnExit, PlgOnResize, PlgOnDeviceLost, PlgOnThemeChanged, PlgOnConfigReload,
        PlgUpdate, PlgDraw, PlgWarmUp
    };
}

AETHER_PLUGIN_EXPORT const AetherSceneDesc* AetherGetScene(uint32_t hostApiVersion)
{
    return hostApiVersion == AETHER_PLUGIN_API_VERSION ? &kDesc : nullptr;
}
