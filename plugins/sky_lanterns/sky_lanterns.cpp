// AetherMesh Scene Plugin: sky_lanterns ("Dilek Fenerleri")
// Build:
//   g++ -O2 -std=c++17 -fno-exceptions -fno-rtti -shared -static \
//       plugins/sky_lanterns/sky_lanterns.cpp -o plugins/sky_lanterns/sky_lanterns.dll \
//       -ld2d1 -ldwrite -lole32 -luser32

#include "sdk/aether_plugin_helpers.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>

using namespace AetherSdk;

namespace {

using AetherHost = AetherHostApi;

static inline float LerpF(float a, float b, float f) { return a + (b - a) * f; }
static inline D2D1_COLOR_F CF4(float r, float g, float b, float a) { return D2D1::ColorF(r, g, b, a); }
static inline D2D1_COLOR_F HexC(uint32_t v, float a) { return CF(Hex(v), a); }
static inline D2D1_GRADIENT_STOP GS4(float p, D2D1_COLOR_F c) { return { p, c }; }

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

constexpr int kMaxLanterns = 48;
constexpr int kMaxEmbers = 32;
constexpr int kMaxMists = 5;

// Deterministik, sıfır tahsisli hafif PRNG (xorshift32)
struct FastRng {
    uint32_t state = 0x51A7E29Du;

    void Seed(uint32_t s) { state = s ? s : 0x51A7E29Du; }

    uint32_t NextU32() {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }

    float Next01() {
        return static_cast<float>(NextU32() & 0x00FFFFFFu) * (1.0f / 16777216.0f);
    }

    float Range(float lo, float hi) {
        return lo + (hi - lo) * Next01();
    }
};

struct Settings {
    int      lanternCount    = 28;
    int      emberCount      = 20;
    float    speed           = 1.0f;
    float    glowIntensity   = 1.0f;
    float    windStrength    = 0.35f;
    float    mouseForce      = 1.0f;
    float    bassReact       = 1.0f;
    bool     showMoon        = true;
    bool     showReflections = true;
    uint32_t skyTopHex       = 0x060914u;
    uint32_t skyHorizonHex   = 0x1D2D4Eu;
    uint32_t lanternHex      = 0xFF9E3Du;
    uint32_t flameHex        = 0xFFF2C6u;
};

struct Lantern {
    float x = 0.0f;          // Normalize [0..1] yatay konum
    float y = 0.0f;          // Normalize [0..1] dikey konum (0 üst, waterRatio su hattı)
    float vx = 0.0f;         // Fare/rüzgâr geçici yatay hızı (normalize/sn)
    float vy = 0.0f;         // Temel yükseliş hızı (normalize/sn)
    float depth = 0.5f;      // 0.0 = uzak, 1.0 = yakın (çizim sırası için katmanlı)
    float sizeScale = 1.0f;  // Göreceli boyut çarpanı
    float phase = 0.0f;      // Salınım fazı
    float flickerFreq = 2.0f;// Alev titreşim frekansı
    float swayAmp = 0.01f;   // Yatay salınım genliği
    float tilt = 0.0f;       // Anlık eğim açısı (derece)
    float warmShift = 0.0f;  // Fenerler arası ince ton farkı [-1..1]
};

struct Ember {
    float x = 0.0f;
    float y = 0.0f;
    float vy = 0.0f;
    float phase = 0.0f;
    float size = 1.0f;
    float alpha = 0.5f;
};

struct MistPuff {
    float x = 0.0f;
    float yOff = 0.0f;
    float rxRatio = 0.25f;
    float ryRatio = 0.035f;
    float speed = 0.004f;
    float alpha = 0.055f;
};

struct SkyLanternsScene {
    Settings cfg;

    // Cihaz bağımlı kaynaklar (OnDeviceLost / OnExit / OnResize'da eksiksiz serbest bırakılır)
    BakedLayer bgBaked;
    GlowSprite haloWarm;
    GlowSprite coreFlame;
    GlowSprite mistGlow;
    ID2D1SolidColorBrush* lanternBrush = nullptr;
    ID2D1SolidColorBrush* rimBrush     = nullptr;

    // Tekrarlanan birim ölçekli geometriler (1 kez oluşturulur, SetTransform ile çizilir)
    ID2D1PathGeometry* lanternBodyGeo = nullptr;
    ID2D1PathGeometry* lanternRimGeo  = nullptr;

    // Sabit yığın dizileri (her kare 0 heap tahsisi)
    Lantern  lanterns[kMaxLanterns];
    Ember    embers[kMaxEmbers];
    MistPuff mists[kMaxMists];

    int   activeLanterns = 28;
    int   activeEmbers   = 20;
    float waterRatio     = 0.76f; // Alt %24 durgun su aynası

    // Durum & yumuşatılmış tepki değerleri
    FastRng rng;
    float   simTime        = 0.0f;
    float   bassSmooth     = 0.0f;
    float   prevMouseX     = -1.0f;
    float   prevMouseY     = -1.0f;
    float   mouseVx        = 0.0f;
    float   mouseVy        = 0.0f;
    float   mouseGlowAlpha = 0.0f;
    float   cachedW        = 0.0f;
    float   cachedH        = 0.0f;
    bool    simInitialized = false;
};

// -----------------------------------------------------------------------------
// Yardımcı Matematik ve Geometri Fonksiyonları
// -----------------------------------------------------------------------------

static float SmoothStep(float e0, float e1, float x) {
    float t = Clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Sağ üst HUD güvenli bölgesi (~280x220 px) için yumuşak parlaklık maskesi
static float ComputeHudFade(float px, float py, float W, float H) {
    float hudW = fmaxf(300.0f, W * 0.17f);
    float hudH = fmaxf(230.0f, H * 0.22f);
    float feather = fminf(W, H) * 0.08f;

    float inX = SmoothStep(W - hudW - feather, W - hudW + feather * 0.35f, px);
    float inY = 1.0f - SmoothStep(hudH - feather * 0.35f, hudH + feather, py);
    float mask = inX * inY;
    return LerpF(1.0f, 0.22f, mask);
}

// D2D1 LinearGradientBrush yardımcısı (yalnızca tek seferlik Bake içinde kullanılır)
static ID2D1LinearGradientBrush* CreateLinearBrush(
    ID2D1RenderTarget* rt,
    float x0, float y0, float x1, float y1,
    const D2D1_GRADIENT_STOP* stops, uint32_t stopCount)
{
    if (!rt || !stops || stopCount < 2) return nullptr;

    ID2D1GradientStopCollection* col = nullptr;
    HRESULT hr = rt->CreateGradientStopCollection(stops, stopCount, &col);
    if (FAILED(hr) || !col) return nullptr;

    ID2D1LinearGradientBrush* brush = nullptr;
    D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES props =
        D2D1::LinearGradientBrushProperties(D2D1::Point2F(x0, y0), D2D1::Point2F(x1, y1));
    hr = rt->CreateLinearGradientBrush(props, col, &brush);
    SafeRelease(col);
    return SUCCEEDED(hr) ? brush : nullptr;
}

// D2D1 RadialGradientBrush yardımcısı (yalnızca tek seferlik Bake içinde statik ay halesi için)
static ID2D1RadialGradientBrush* CreateRadialBrushOnce(
    ID2D1RenderTarget* rt,
    float cx, float cy, float rx, float ry,
    const D2D1_GRADIENT_STOP* stops, uint32_t stopCount)
{
    if (!rt || !stops || stopCount < 2) return nullptr;

    ID2D1GradientStopCollection* col = nullptr;
    HRESULT hr = rt->CreateGradientStopCollection(stops, stopCount, &col);
    if (FAILED(hr) || !col) return nullptr;

    ID2D1RadialGradientBrush* brush = nullptr;
    D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES props =
        D2D1::RadialGradientBrushProperties(D2D1::Point2F(cx, cy), D2D1::Point2F(0.0f, 0.0f), rx, ry);
    hr = rt->CreateRadialGradientBrush(props, col, &brush);
    SafeRelease(col);
    return SUCCEEDED(hr) ? brush : nullptr;
}

// Birim ölçekli (-1..1) kâğıt dilek feneri gövde ve alt çerçeve geometrisi
static void EnsureUnitGeometries(SkyLanternsScene* s, const AetherHost* h) {
    if (!s || !h || !h->rt) return;
    if (s->lanternBodyGeo && s->lanternRimGeo) return;

    // ID2D1Resource::GetFactory refcount artırmaz; Release edilmemelidir.
    ID2D1Factory* factory = nullptr;
    h->rt->GetFactory(&factory);
    if (!factory) return;

    if (!s->lanternBodyGeo) {
        ID2D1PathGeometry* body = nullptr;
        if (SUCCEEDED(factory->CreatePathGeometry(&body)) && body) {
            ID2D1GeometrySink* sink = nullptr;
            if (SUCCEEDED(body->Open(&sink)) && sink) {
                // Zarif, hafif bombeli klasik kâğıt fener silüeti (y: -1 üst, +1 alt)
                sink->BeginFigure(D2D1::Point2F(-0.62f, -0.92f), D2D1_FIGURE_BEGIN_FILLED);
                // Üst kubbe kavis
                sink->AddBezier(D2D1::BezierSegment(
                    D2D1::Point2F(-0.28f, -1.06f),
                    D2D1::Point2F( 0.28f, -1.06f),
                    D2D1::Point2F( 0.62f, -0.92f)));
                // Sağ yan kavis (yukarıda geniş, altta hafif daralan)
                sink->AddBezier(D2D1::BezierSegment(
                    D2D1::Point2F( 0.96f, -0.42f),
                    D2D1::Point2F( 0.84f,  0.42f),
                    D2D1::Point2F( 0.50f,  0.96f)));
                // Alt açıklık kavis
                sink->AddBezier(D2D1::BezierSegment(
                    D2D1::Point2F( 0.20f,  1.05f),
                    D2D1::Point2F(-0.20f,  1.05f),
                    D2D1::Point2F(-0.50f,  0.96f)));
                // Sol yan kavis
                sink->AddBezier(D2D1::BezierSegment(
                    D2D1::Point2F(-0.84f,  0.42f),
                    D2D1::Point2F(-0.96f, -0.42f),
                    D2D1::Point2F(-0.62f, -0.92f)));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                if (SUCCEEDED(sink->Close())) {
                    s->lanternBodyGeo = body;
                } else {
                    SafeRelease(body);
                }
                SafeRelease(sink);
            } else {
                SafeRelease(body);
            }
        }
    }

    if (!s->lanternRimGeo) {
        ID2D1PathGeometry* rim = nullptr;
        if (SUCCEEDED(factory->CreatePathGeometry(&rim)) && rim) {
            ID2D1GeometrySink* sink = nullptr;
            if (SUCCEEDED(rim->Open(&sink)) && sink) {
                sink->BeginFigure(D2D1::Point2F(-0.52f, 0.90f), D2D1_FIGURE_BEGIN_FILLED);
                sink->AddBezier(D2D1::BezierSegment(
                    D2D1::Point2F(-0.20f, 0.98f),
                    D2D1::Point2F( 0.20f, 0.98f),
                    D2D1::Point2F( 0.52f, 0.90f)));
                sink->AddLine(D2D1::Point2F( 0.48f, 1.03f));
                sink->AddBezier(D2D1::BezierSegment(
                    D2D1::Point2F( 0.18f, 1.11f),
                    D2D1::Point2F(-0.18f, 1.11f),
                    D2D1::Point2F(-0.48f, 1.03f)));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                if (SUCCEEDED(sink->Close())) {
                    s->lanternRimGeo = rim;
                } else {
                    SafeRelease(rim);
                }
                SafeRelease(sink);
            } else {
                SafeRelease(rim);
            }
        }
    }
}

static void ReleaseDeviceResources(SkyLanternsScene* s) {
    if (!s) return;
    s->bgBaked.Release();
    s->haloWarm.Release();
    s->coreFlame.Release();
    s->mistGlow.Release();
    SafeRelease(s->lanternBrush);
    SafeRelease(s->rimBrush);
}

static void ReleaseAllResources(SkyLanternsScene* s) {
    if (!s) return;
    ReleaseDeviceResources(s);
    SafeRelease(s->lanternBodyGeo);
    SafeRelease(s->lanternRimGeo);
}

// -----------------------------------------------------------------------------
// Fırınlama: Arka Plan (BakedLayer) & Parıltı Sprite'ları (GlowSprite)
// -----------------------------------------------------------------------------

static void DrawMountainRidge(
    ID2D1RenderTarget* rt,
    ID2D1Factory* factory,
    float W, float baseY, float ampY,
    float seedPhase, float freq1, float freq2,
    D2D1_COLOR_F color, bool flippedReflection)
{
    if (!rt || !factory) return;

    ID2D1PathGeometry* path = nullptr;
    if (FAILED(factory->CreatePathGeometry(&path)) || !path) return;

    ID2D1GeometrySink* sink = nullptr;
    if (SUCCEEDED(path->Open(&sink)) && sink) {
        constexpr int kSteps = 44;
        float dir = flippedReflection ? 1.0f : -1.0f;

        auto ridgeY = [&](float u) -> float {
            float n = 0.55f * sinf(u * freq1 * kTwoPi + seedPhase)
                    + 0.30f * sinf(u * freq2 * kTwoPi + seedPhase * 1.73f)
                    + 0.15f * cosf(u * (freq1 + freq2) * 1.4f * kTwoPi + seedPhase * 0.5f);
            float hNorm = Clampf(0.42f + 0.42f * n, 0.04f, 1.0f);
            // Sağ kenara doğru hafifçe alçalarak kompozisyonu dengeler
            hNorm *= LerpF(1.08f, 0.72f, u);
            return baseY + dir * (hNorm * ampY);
        };

        sink->BeginFigure(D2D1::Point2F(0.0f, baseY), D2D1_FIGURE_BEGIN_FILLED);
        for (int i = 0; i <= kSteps; ++i) {
            float u = static_cast<float>(i) / static_cast<float>(kSteps);
            sink->AddLine(D2D1::Point2F(u * W, ridgeY(u)));
        }
        sink->AddLine(D2D1::Point2F(W, baseY));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);

        if (SUCCEEDED(sink->Close())) {
            ID2D1SolidColorBrush* br = nullptr;
            if (SUCCEEDED(rt->CreateSolidColorBrush(color, &br)) && br) {
                rt->FillGeometry(path, br);
                SafeRelease(br);
            }
        }
        SafeRelease(sink);
    }
    SafeRelease(path);
}

static void BakeBackground(SkyLanternsScene* s, const AetherHost* h) {
    if (!s || !h || h->W <= 0.0f || h->H <= 0.0f) return;

    const float W = h->W;
    const float H = h->H;
    const float minDim = fminf(W, H);
    const float waterY = H * s->waterRatio;

    const D2D1_COLOR_F skyTop     = HexC(s->cfg.skyTopHex, 1.0f);
    const D2D1_COLOR_F skyHorizon = HexC(s->cfg.skyHorizonHex, 1.0f);
    const D2D1_COLOR_F skyMid     = CF4(
        LerpF(skyTop.r, skyHorizon.r, 0.42f),
        LerpF(skyTop.g, skyHorizon.g, 0.44f),
        LerpF(skyTop.b, skyHorizon.b, 0.48f), 1.0f);
    const D2D1_COLOR_F warmRim    = CF4(
        Clampf(skyHorizon.r + 0.06f, 0.0f, 1.0f),
        Clampf(skyHorizon.g + 0.03f, 0.0f, 1.0f),
        Clampf(skyHorizon.b + 0.02f, 0.0f, 1.0f), 1.0f);

    s->bgBaked.Bake(h, [&](const AetherHostApi* sh) {
        ID2D1RenderTarget* rt = sh ? sh->rt : nullptr;
        if (!rt) return;

        ID2D1Factory* factory = nullptr;
        rt->GetFactory(&factory);

        // 1. Gökyüzü dikey gradyanı
        {
            D2D1_GRADIENT_STOP stops[4] = {
                GS4(0.00f, skyTop),
                GS4(0.48f, skyMid),
                GS4(0.86f, skyHorizon),
                GS4(1.00f, warmRim)
            };
            ID2D1LinearGradientBrush* skyBr = CreateLinearBrush(rt, 0.0f, 0.0f, 0.0f, waterY, stops, 4);
            if (skyBr) {
                rt->FillRectangle(D2D1::RectF(0.0f, 0.0f, W, waterY + 1.0f), skyBr);
                SafeRelease(skyBr);
            }
        }

        // 2. Statik yıldız alanı (durağan, sağ üst HUD bölgesinde hafifçe bastırılmış)
        {
            FastRng starRng;
            starRng.Seed(0xA7E319C5u);
            ID2D1SolidColorBrush* starBr = nullptr;
            if (SUCCEEDED(rt->CreateSolidColorBrush(CF4(0.90f, 0.94f, 1.0f, 1.0f), &starBr)) && starBr) {
                const int starCount = static_cast<int>(Clampf((W * H) / 22000.0f, 55.0f, 120.0f));
                for (int i = 0; i < starCount; ++i) {
                    float sx = starRng.Range(0.01f, 0.99f) * W;
                    float sy = powf(starRng.Next01(), 1.35f) * (waterY * 0.88f);
                    float r  = starRng.Range(0.55f, 1.45f) * (minDim / 1080.0f);
                    float horizonFade = 1.0f - SmoothStep(waterY * 0.50f, waterY * 0.88f, sy);
                    float hudFade = ComputeHudFade(sx, sy, W, H);
                    float a = starRng.Range(0.18f, 0.72f) * horizonFade * LerpF(0.45f, 1.0f, hudFade);
                    if (a < 0.05f) continue;

                    float tint = starRng.Next01();
                    starBr->SetColor(CF4(
                        LerpF(0.82f, 1.00f, tint),
                        LerpF(0.88f, 0.96f, tint),
                        LerpF(1.00f, 0.88f, tint), a));
                    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), r, r), starBr);
                }
                SafeRelease(starBr);
            }
        }

        // 3. Sol üstte sakin dolunay ve halesi (yalnızca tek sefer fırınlanır)
        const float moonX = W * 0.21f;
        const float moonY = H * 0.22f;
        const float moonR = minDim * 0.036f;
        if (s->cfg.showMoon) {
            D2D1_GRADIENT_STOP haloStops[4] = {
                GS4(0.00f, CF4(0.95f, 0.96f, 1.00f, 0.26f)),
                GS4(0.30f, CF4(0.75f, 0.84f, 0.98f, 0.12f)),
                GS4(0.65f, CF4(0.55f, 0.68f, 0.90f, 0.04f)),
                GS4(1.00f, CF4(0.40f, 0.55f, 0.80f, 0.00f))
            };
            ID2D1RadialGradientBrush* mHalo = CreateRadialBrushOnce(
                rt, moonX, moonY, moonR * 5.8f, moonR * 5.8f, haloStops, 4);
            if (mHalo) {
                rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(moonX, moonY), moonR * 5.8f, moonR * 5.8f), mHalo);
                SafeRelease(mHalo);
            }

            D2D1_GRADIENT_STOP discStops[3] = {
                GS4(0.00f, CF4(1.00f, 0.99f, 0.95f, 0.95f)),
                GS4(0.78f, CF4(0.92f, 0.94f, 0.98f, 0.90f)),
                GS4(1.00f, CF4(0.80f, 0.86f, 0.96f, 0.00f))
            };
            ID2D1RadialGradientBrush* mDisc = CreateRadialBrushOnce(
                rt, moonX, moonY, moonR * 1.12f, moonR * 1.12f, discStops, 3);
            if (mDisc) {
                rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(moonX, moonY), moonR * 1.12f, moonR * 1.12f), mDisc);
                SafeRelease(mDisc);
            }
        }

        // 4. 3 katmanlı uzak dağ silüetleri
        if (factory) {
            D2D1_COLOR_F ridgeFar  = CF4(skyHorizon.r * 0.72f, skyHorizon.g * 0.74f, skyHorizon.b * 0.82f, 0.92f);
            D2D1_COLOR_F ridgeMid  = CF4(skyTop.r * 0.5f + skyHorizon.r * 0.42f,
                                        skyTop.g * 0.5f + skyHorizon.g * 0.44f,
                                        skyTop.b * 0.5f + skyHorizon.b * 0.50f, 0.96f);
            D2D1_COLOR_F ridgeNear = CF4(skyTop.r * 0.85f, skyTop.g * 0.90f, skyTop.b * 1.05f, 1.00f);

            DrawMountainRidge(rt, factory, W, waterY + 1.0f, H * 0.165f, 0.8f, 1.15f, 2.75f, ridgeFar,  false);
            DrawMountainRidge(rt, factory, W, waterY + 1.0f, H * 0.115f, 2.4f, 1.65f, 3.40f, ridgeMid,  false);
            DrawMountainRidge(rt, factory, W, waterY + 1.0f, H * 0.068f, 4.1f, 2.10f, 4.80f, ridgeNear, false);
        }

        // 5. Durgun su aynası (alt %24)
        {
            D2D1_COLOR_F waterTop = CF4(skyHorizon.r * 0.62f, skyHorizon.g * 0.64f, skyHorizon.b * 0.72f, 1.0f);
            D2D1_COLOR_F waterMid = CF4(skyTop.r * 0.95f, skyTop.g * 1.05f, skyTop.b * 1.25f, 1.0f);
            D2D1_COLOR_F waterBot = CF4(skyTop.r * 0.55f, skyTop.g * 0.60f, skyTop.b * 0.72f, 1.0f);

            D2D1_GRADIENT_STOP wStops[3] = {
                GS4(0.00f, waterTop),
                GS4(0.45f, waterMid),
                GS4(1.00f, waterBot)
            };
            ID2D1LinearGradientBrush* waterBr = CreateLinearBrush(rt, 0.0f, waterY, 0.0f, H, wStops, 3);
            if (waterBr) {
                rt->FillRectangle(D2D1::RectF(0.0f, waterY, W, H), waterBr);
                SafeRelease(waterBr);
            }
        }

        // 6. Suyun üzerindeki sabit dağ ve ay yansıması
        if (factory) {
            D2D1_COLOR_F reflDark = CF4(skyTop.r * 0.60f, skyTop.g * 0.68f, skyTop.b * 0.85f, 0.50f);
            DrawMountainRidge(rt, factory, W, waterY, H * 0.085f, 2.4f, 1.65f, 3.40f, reflDark, true);
            DrawMountainRidge(rt, factory, W, waterY, H * 0.052f, 4.1f, 2.10f, 4.80f, reflDark, true);
        }

        if (s->cfg.showMoon && s->cfg.showReflections) {
            float reflY = waterY + (H - waterY) * 0.42f;
            D2D1_GRADIENT_STOP mrStops[3] = {
                GS4(0.00f, CF4(0.85f, 0.90f, 1.00f, 0.14f)),
                GS4(0.55f, CF4(0.70f, 0.80f, 0.95f, 0.05f)),
                GS4(1.00f, CF4(0.55f, 0.65f, 0.85f, 0.00f))
            };
            ID2D1RadialGradientBrush* mRefl = CreateRadialBrushOnce(
                rt, moonX, reflY, moonR * 1.9f, (H - waterY) * 0.46f, mrStops, 3);
            if (mRefl) {
                rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(moonX, reflY), moonR * 1.9f, (H - waterY) * 0.46f), mRefl);
                SafeRelease(mRefl);
            }
        }

        // Ufuk çizgisi ince su parıltısı
        {
            ID2D1SolidColorBrush* lineBr = nullptr;
            if (SUCCEEDED(rt->CreateSolidColorBrush(CF4(0.68f, 0.76f, 0.90f, 0.14f), &lineBr)) && lineBr) {
                rt->DrawLine(D2D1::Point2F(0.0f, waterY), D2D1::Point2F(W, waterY), lineBr, 1.0f);
                SafeRelease(lineBr);
            }
        }

        // 7. Yumuşak kenar vinyeti + sağ üst HUD okunabilirlik karartması (tek sefer fırınlanır)
        {
            D2D1_GRADIENT_STOP vigStops[3] = {
                GS4(0.00f, CF4(0.0f, 0.0f, 0.0f, 0.00f)),
                GS4(0.68f, CF4(0.0f, 0.0f, 0.0f, 0.08f)),
                GS4(1.00f, CF4(0.01f, 0.015f, 0.03f, 0.44f))
            };
            ID2D1RadialGradientBrush* vig = CreateRadialBrushOnce(
                rt, W * 0.5f, H * 0.48f, W * 0.68f, H * 0.70f, vigStops, 3);
            if (vig) {
                rt->FillRectangle(D2D1::RectF(0.0f, 0.0f, W, H), vig);
                SafeRelease(vig);
            }
        }
    });
}

static void BakeGlowSprites(SkyLanternsScene* s, const AetherHost* h) {
    if (!s || !h) return;

    AetherColor3 warmCol  = Hex(s->cfg.lanternHex);
    AetherColor3 flameCol = Hex(s->cfg.flameHex);
    AetherColor3 skyHor   = Hex(s->cfg.skyHorizonHex);
    AetherColor3 mistCol  = Lighten(skyHor, 0.25f);

    s->haloWarm.BakeRadial(h, warmCol, 0.85f, 128);
    s->coreFlame.BakeRadial(h, flameCol, 0.98f, 64);
    s->mistGlow.BakeRadial(h, mistCol, 0.60f, 128);
}

static void EnsureDeviceResources(SkyLanternsScene* s, const AetherHost* h) {
    if (!s || !h || !h->rt) return;

    EnsureUnitGeometries(s, h);

    if (!s->lanternBrush) {
        h->rt->CreateSolidColorBrush(HexC(s->cfg.lanternHex, 1.0f), &s->lanternBrush);
    }
    if (!s->rimBrush) {
        h->rt->CreateSolidColorBrush(CF4(0.18f, 0.08f, 0.04f, 0.85f), &s->rimBrush);
    }

    if (s->cachedW != h->W || s->cachedH != h->H || !s->bgBaked.baked) {
        s->cachedW = h->W;
        s->cachedH = h->H;
        BakeBackground(s, h);
    }

    if (!s->haloWarm.bmp || !s->coreFlame.bmp || !s->mistGlow.bmp) {
        BakeGlowSprites(s, h);
    }
}

// -----------------------------------------------------------------------------
// Ayarlar ve Simülasyon Başlatma
// -----------------------------------------------------------------------------

static void ComputeResolutionCounts(SkyLanternsScene* s, const AetherHost* h) {
    float areaScale = 1.0f;
    if (h && h->W > 0.0f && h->H > 0.0f) {
        areaScale = Clampf((h->W * h->H) / (1920.0f * 1080.0f), 0.55f, 1.35f);
    }
    int maxAllowedLanterns = static_cast<int>(Clampf(static_cast<float>(s->cfg.lanternCount) * areaScale, 8.0f, static_cast<float>(kMaxLanterns)));
    int maxAllowedEmbers   = static_cast<int>(Clampf(static_cast<float>(s->cfg.emberCount)   * areaScale, 0.0f, static_cast<float>(kMaxEmbers)));
    s->activeLanterns = maxAllowedLanterns;
    s->activeEmbers   = maxAllowedEmbers;
}

static void ReadSettings(SkyLanternsScene* s, const AetherHost* h) {
    if (!s || !h || !h->configCtx) return;

    s->cfg.lanternCount    = static_cast<int>(Clampf(static_cast<float>(h->GetInt(h->configCtx, "lantern_count", 28)), 8.0f, static_cast<float>(kMaxLanterns)));
    s->cfg.emberCount      = static_cast<int>(Clampf(static_cast<float>(h->GetInt(h->configCtx, "ember_count", 20)), 0.0f, static_cast<float>(kMaxEmbers)));
    s->cfg.speed           = Clampf(h->GetFloat(h->configCtx, "speed", 1.0f), 0.1f, 3.0f);
    s->cfg.glowIntensity   = Clampf(h->GetFloat(h->configCtx, "glow_intensity", 1.0f), 0.2f, 2.0f);
    s->cfg.windStrength    = Clampf(h->GetFloat(h->configCtx, "wind_strength", 0.35f), -1.5f, 1.5f);
    s->cfg.mouseForce      = Clampf(h->GetFloat(h->configCtx, "mouse_force", 1.0f), 0.0f, 2.5f);
    s->cfg.bassReact       = Clampf(h->GetFloat(h->configCtx, "bass_react", 1.0f), 0.0f, 2.5f);
    s->cfg.showMoon        = h->GetBool(h->configCtx, "show_moon", true);
    s->cfg.showReflections = h->GetBool(h->configCtx, "show_reflections", true);
    s->cfg.skyTopHex       = h->GetHex(h->configCtx, "sky_top", 0x060914u);
    s->cfg.skyHorizonHex   = h->GetHex(h->configCtx, "sky_horizon", 0x1D2D4Eu);
    s->cfg.lanternHex      = h->GetHex(h->configCtx, "lantern_color", 0xFF9E3Du);
    s->cfg.flameHex        = h->GetHex(h->configCtx, "flame_color", 0xFFF2C6u);

    ComputeResolutionCounts(s, h);
}

static void RespawnLantern(SkyLanternsScene* s, Lantern& l, float depth, bool scatterVertical) {
    l.depth = Clampf(depth, 0.0f, 1.0f);
    // Sağ üst HUD bölgesini boğmamak için X dağılımı hafifçe sol/orta eksene dengelenir
    float u = s->rng.Next01();
    if (u > 0.78f && s->rng.Next01() < 0.45f) {
        u = s->rng.Range(0.08f, 0.72f);
    }
    l.x = LerpF(0.05f, 0.94f, u);
    l.y = scatterVertical
        ? s->rng.Range(0.06f, s->waterRatio - 0.02f)
        : (s->waterRatio + s->rng.Range(0.02f, 0.14f));
    l.vx = 0.0f;
    l.vy = LerpF(0.010f, 0.026f, l.depth) * s->rng.Range(0.85f, 1.20f);
    l.sizeScale = s->rng.Range(0.86f, 1.18f);
    l.phase = s->rng.Range(0.0f, kTwoPi);
    l.flickerFreq = s->rng.Range(1.8f, 3.6f);
    l.swayAmp = LerpF(0.004f, 0.011f, l.depth);
    l.tilt = 0.0f;
    l.warmShift = s->rng.Range(-1.0f, 1.0f);
}

static void RespawnEmber(SkyLanternsScene* s, Ember& e, bool scatterVertical) {
    e.x = s->rng.Range(0.04f, 0.92f);
    e.y = scatterVertical ? s->rng.Range(0.08f, s->waterRatio) : (s->waterRatio + s->rng.Range(0.0f, 0.06f));
    e.vy = s->rng.Range(0.022f, 0.052f);
    e.phase = s->rng.Range(0.0f, kTwoPi);
    e.size = s->rng.Range(0.65f, 1.45f);
    e.alpha = s->rng.Range(0.25f, 0.65f);
}

static void InitSimulation(SkyLanternsScene* s) {
    if (!s) return;
    s->rng.Seed(0x2026F00Du);
    s->simTime = 0.0f;
    s->bassSmooth = 0.0f;
    s->mouseGlowAlpha = 0.0f;
    s->prevMouseX = -1.0f;
    s->prevMouseY = -1.0f;

    // Fenerleri uzak -> yakın sırada başlat (her kare sıralama gerektirmez, doğal painter's order)
    for (int i = 0; i < kMaxLanterns; ++i) {
        float depth = static_cast<float>(i) / static_cast<float>(kMaxLanterns - 1);
        // Uzak fenerler biraz daha yoğun, ön planda seçkin kahraman fenerler
        depth = powf(depth, 1.25f);
        RespawnLantern(s, s->lanterns[i], depth, true);
    }

    for (int i = 0; i < kMaxEmbers; ++i) {
        RespawnEmber(s, s->embers[i], true);
    }

    for (int i = 0; i < kMaxMists; ++i) {
        MistPuff& m = s->mists[i];
        m.x = static_cast<float>(i) / static_cast<float>(kMaxMists);
        m.yOff = s->rng.Range(-0.025f, 0.015f);
        m.rxRatio = s->rng.Range(0.22f, 0.34f);
        m.ryRatio = s->rng.Range(0.026f, 0.048f);
        m.speed = s->rng.Range(0.0025f, 0.0065f) * ((i & 1) ? 1.0f : -0.7f);
        m.alpha = s->rng.Range(0.045f, 0.085f);
    }

    s->simInitialized = true;
}

// -----------------------------------------------------------------------------
// Temiz Simülasyon Adımı (PlgUpdate ve WarmUp tarafından paylaşılır)
// -----------------------------------------------------------------------------

static void StepSimulation(
    SkyLanternsScene* s,
    float W, float H,
    float dtRaw,
    float bassInput,
    float mouseX, float mouseY, bool mouseActive)
{
    if (!s || W <= 0.0f || H <= 0.0f) return;

    const float dt = Clampf(dtRaw, 0.0f, 0.05f);
    const float sdt = dt * s->cfg.speed;
    s->simTime += sdt;

    // Organik bass zarfı (hızlı yükseliş, yumuşak sönüm)
    float clampedBass = Clampf(bassInput, 0.0f, 1.0f) * s->cfg.bassReact;
    float attack = 1.0f - expf(-dt * 14.0f);
    float decay  = 1.0f - expf(-dt * 4.5f);
    s->bassSmooth += (clampedBass - s->bassSmooth) * (clampedBass > s->bassSmooth ? attack : decay);

    // Fare hızı ve halesi yumuşatma
    float mxNorm = mouseX / W;
    float myNorm = mouseY / H;
    if (mouseActive && mouseX >= 0.0f && mouseY >= 0.0f) {
        if (s->prevMouseX >= 0.0f && dt > 0.0001f) {
            float rawVx = (mxNorm - s->prevMouseX) / dt;
            float rawVy = (myNorm - s->prevMouseY) / dt;
            float blend = 1.0f - expf(-dt * 10.0f);
            s->mouseVx = LerpF(s->mouseVx, Clampf(rawVx, -1.5f, 1.5f), blend);
            s->mouseVy = LerpF(s->mouseVy, Clampf(rawVy, -1.5f, 1.5f), blend);
        }
        s->prevMouseX = mxNorm;
        s->prevMouseY = myNorm;
        s->mouseGlowAlpha = LerpF(s->mouseGlowAlpha, 1.0f, 1.0f - expf(-dt * 6.0f));
    } else {
        s->mouseVx *= expf(-dt * 6.0f);
        s->mouseVy *= expf(-dt * 6.0f);
        s->mouseGlowAlpha = LerpF(s->mouseGlowAlpha, 0.0f, 1.0f - expf(-dt * 3.5f));
    }

    const float aspect = W / H;
    const float mouseRadius = 0.20f; // Ekran yüksekliği oranında etki yarıçapı
    const float windBase = s->cfg.windStrength * 0.014f;
    const float bassLift = 1.0f + s->bassSmooth * 0.35f;

    // 1. Fenerleri güncelle
    for (int i = 0; i < s->activeLanterns; ++i) {
        Lantern& l = s->lanterns[i];
        float depthFactor = LerpF(0.45f, 1.15f, l.depth);

        // Doğal yükseliş + sinüzoidal esinti
        float sway = sinf(s->simTime * (0.65f + l.depth * 0.35f) + l.phase) * l.swayAmp;
        float driftX = (windBase * depthFactor + sway) * sdt;

        // Fare rüzgâr itkisi
        if (mouseActive && s->cfg.mouseForce > 0.01f && myNorm < s->waterRatio + 0.06f) {
            float dx = (l.x - mxNorm) * aspect;
            float dy = (l.y - myNorm);
            float distSq = dx * dx + dy * dy;
            float rSq = mouseRadius * mouseRadius;
            if (distSq < rSq && distSq > 1e-6f) {
                float dist = sqrtf(distSq);
                float falloff = 1.0f - (dist / mouseRadius);
                falloff *= falloff;
                float strength = falloff * s->cfg.mouseForce * depthFactor;
                // Yana doğru nazik açılma + fare hareketinin sürükleme etkisi
                l.vx += ((dx / dist) * 0.095f + s->mouseVx * 0.14f) * strength * dt;
            }
        }

        // Hava direnci ile sönümleme
        l.vx *= expf(-dt * 2.4f);

        l.x += driftX + l.vx * dt;
        l.y -= l.vy * bassLift * sdt;

        // Yatay hıza göre yumuşak eğim (derece)
        float targetTilt = Clampf((l.vx * 110.0f) + (windBase * 180.0f) + sinf(s->simTime * 0.9f + l.phase) * 2.8f, -14.0f, 14.0f);
        l.tilt = LerpF(l.tilt, targetTilt, 1.0f - expf(-dt * 5.0f));

        // Kenar sarma / yeniden doğuş
        if (l.x < -0.08f) l.x += 1.16f;
        if (l.x >  1.08f) l.x -= 1.16f;
        if (l.y < -0.10f) {
            RespawnLantern(s, l, l.depth, false);
        }
    }

    // 2. Altın kıvılcımları güncelle
    for (int i = 0; i < s->activeEmbers; ++i) {
        Ember& e = s->embers[i];
        e.y -= e.vy * (1.0f + s->bassSmooth * 0.65f) * sdt;
        e.x += (windBase * 1.4f + sinf(s->simTime * 1.6f + e.phase) * 0.012f) * sdt;
        if (e.x < -0.03f) e.x += 1.06f;
        if (e.x >  1.03f) e.x -= 1.06f;
        if (e.y < 0.02f) {
            RespawnEmber(s, e, false);
        }
    }

    // 3. Ufuk sisini yavaşça kaydır
    for (int i = 0; i < kMaxMists; ++i) {
        MistPuff& m = s->mists[i];
        m.x += (m.speed + windBase * 0.25f) * sdt;
        if (m.x < -0.35f) m.x += 1.70f;
        if (m.x >  1.35f) m.x -= 1.70f;
    }
}

// -----------------------------------------------------------------------------
// AetherSceneDesc Yaşam Döngüsü Geri Çağrıları
// -----------------------------------------------------------------------------

static void* PlgCreate(const AetherHost* h) {
    SkyLanternsScene* s = new (std::nothrow) SkyLanternsScene();
    if (s && h) ReadSettings(s, h); return s;
}

static void PlgDestroy(void* inst) {
    SkyLanternsScene* s = static_cast<SkyLanternsScene*>(inst);
    if (!s) return;
    ReleaseAllResources(s);
    delete s;
}

static void PlgOnEnter(void* inst, const AetherHost* h) {
    SkyLanternsScene* s = static_cast<SkyLanternsScene*>(inst);
    if (!s || !h) return;

    ReadSettings(s, h);
    if (!s->simInitialized) {
        InitSimulation(s);
    }
    EnsureDeviceResources(s, h);
}

static void PlgOnExit(void* inst) {
    SkyLanternsScene* s = static_cast<SkyLanternsScene*>(inst);
    if (!s) return;
    ReleaseAllResources(s);
}

static void PlgOnResize(void* inst, const AetherHost* h) {
    SkyLanternsScene* s = static_cast<SkyLanternsScene*>(inst);
    if (!s || !h) return;

    ReleaseDeviceResources(s);
    ComputeResolutionCounts(s, h);
    EnsureDeviceResources(s, h);
}

static void PlgOnDeviceLost(void* inst) {
    SkyLanternsScene* s = static_cast<SkyLanternsScene*>(inst);
    if (!s) return;
    ReleaseDeviceResources(s);
}

static void PlgOnThemeChanged(void* /*inst*/, const AetherHost* /*h*/) {
    // Sahne kendi gece atmosferini çizdiği için (AETHER_SCENE_NONE) tema değişimi yoksayılır.
}

static void PlgOnConfigReload(void* inst, const AetherHost* h) {
    SkyLanternsScene* s = static_cast<SkyLanternsScene*>(inst);
    if (!s || !h) return;

    const Settings prev = s->cfg;
    ReadSettings(s, h);

    // Yalnızca ilgili fırınlanmış kaynakları seçici olarak yenile
    const bool bgChanged = (prev.skyTopHex != s->cfg.skyTopHex) ||
                           (prev.skyHorizonHex != s->cfg.skyHorizonHex) ||
                           (prev.showMoon != s->cfg.showMoon) ||
                           (prev.showReflections != s->cfg.showReflections);

    const bool glowChanged = (prev.lanternHex != s->cfg.lanternHex) ||
                             (prev.flameHex != s->cfg.flameHex) ||
                             (prev.skyHorizonHex != s->cfg.skyHorizonHex);

    if (bgChanged && h->rt) {
        s->bgBaked.Release();
        BakeBackground(s, h);
    }
    if (glowChanged && h->rt) {
        s->haloWarm.Release();
        s->coreFlame.Release();
        s->mistGlow.Release();
        BakeGlowSprites(s, h);
    }
}

static void PlgWarmUp(void* inst, const AetherHost* h, double /*t*/) {
    SkyLanternsScene* s = static_cast<SkyLanternsScene*>(inst);
    if (!s || !h) return;

    if (!s->simInitialized) {
        ReadSettings(s, h);
        InitSimulation(s);
    }
    EnsureDeviceResources(s, h);

    float total = 8.0f;
    constexpr float kStep = 1.0f / 30.0f;
    while (total > 0.0001f) {
        float dt = fminf(total, kStep);
        StepSimulation(s, h->W, h->H, dt, 0.18f, -1.0f, -1.0f, false);
        total -= dt;
    }
}

static void PlgUpdate(void* inst, const AetherHost* h, const AetherFrameState* fs) {
    SkyLanternsScene* s = static_cast<SkyLanternsScene*>(inst);
    if (!s || !h || !fs) return;

    if (!s->simInitialized) {
        InitSimulation(s);
    }

    StepSimulation(
        s, h->W, h->H,
        fs->dt,
        static_cast<float>(fs->bass),
        fs->mx, fs->my, fs->mAct > 0.01f);
}

static void PlgDraw(void* inst, const AetherHost* h, const AetherFrameState* fs) {
    SkyLanternsScene* s = static_cast<SkyLanternsScene*>(inst);
    if (!s || !h || !h->rt || !fs) return;

    EnsureDeviceResources(s, h);

    ID2D1RenderTarget* rt = h->rt;
    const float W = h->W;
    const float H = h->H;
    const float minDim = fminf(W, H);
    const float waterY = H * s->waterRatio;
    const float glowMul = s->cfg.glowIntensity;
    const float bassPulse = s->bassSmooth;

    // 1. Durağan tüm arka plan tek draw call ile basılır
    s->bgBaked.Draw(h);

    // 2. Ufuk boyunca yavaş süzülen gece sisi (5 adet hafif DrawBitmap)
    for (int i = 0; i < kMaxMists; ++i) {
        const MistPuff& m = s->mists[i];
        float mx = m.x * W;
        float my = waterY + m.yOff * H;
        s->mistGlow.Draw(h, mx, my, m.rxRatio * W, m.ryRatio * H, m.alpha);
    }

    // 3. Fenerlerin su yüzeyindeki dikey ışık yansımaları (PushLayer yok, tek esnetilmiş GlowSprite)
    if (s->cfg.showReflections) {
        for (int i = 0; i < s->activeLanterns; ++i) {
            const Lantern& l = s->lanterns[i];
            if (l.depth < 0.28f) continue; // Çok uzak fenerlerin yansımasını atla (overdraw tasarrufu)

            float px = l.x * W;
            float py = l.y * H;
            float heightAboveWater = waterY - py;
            if (heightAboveWater <= 0.0f || heightAboveWater > H * 0.62f) continue;

            float prox = 1.0f - (heightAboveWater / (H * 0.62f));
            float reflDist = heightAboveWater * 0.36f;
            float ry = waterY + reflDist;
            if (ry >= H + 20.0f) continue;

            float shimmerX = sinf(s->simTime * 2.4f + l.phase) * (minDim * 0.0045f) * (1.0f + bassPulse * 1.1f);
            float baseSize = LerpF(minDim * 0.007f, minDim * 0.022f, l.depth) * l.sizeScale;
            float rx = baseSize * (1.6f + prox * 0.8f);
            float rHeight = baseSize * (3.6f + (1.0f - prox) * 2.6f);
            float maxHalfH = fmaxf(4.0f, ry - waterY); // Su hattının üstüne taşmaması için
            rHeight = fminf(rHeight, maxHalfH);

            float reflAlpha = Clampf(prox * LerpF(0.10f, 0.24f, l.depth) * glowMul * (1.0f + bassPulse * 0.35f), 0.0f, 0.34f);
            s->haloWarm.Draw(h, px + shimmerX, ry, rx, rHeight, reflAlpha);
        }
    }

    // 4. Fare yakınında çok yumuşak, gözü yormayan sıcak ışık halesi
    if (s->mouseGlowAlpha > 0.01f && s->cfg.mouseForce > 0.01f) {
        float mr = minDim * 0.13f;
        s->haloWarm.Draw(h, fs->mx, fs->my, mr, mr, 0.065f * s->mouseGlowAlpha * glowMul);
    }

    // 5. Kâğıt dilek fenerleri (uzak -> yakın katman sırasıyla)
    D2D1_MATRIX_3X2_F savedTransform;
    rt->GetTransform(&savedTransform);

    const D2D1_COLOR_F baseBody = HexC(s->cfg.lanternHex, 1.0f);
    const D2D1_COLOR_F hotCore  = HexC(s->cfg.flameHex, 1.0f);

    for (int i = 0; i < s->activeLanterns; ++i) {
        const Lantern& l = s->lanterns[i];
        float px = l.x * W;
        float py = l.y * H;

        // Su hattının altında doğarken yumuşak beliriş, üst kenarda yumuşak sönüm
        float bottomFade = SmoothStep(waterY + H * 0.04f, waterY - H * 0.05f, py);
        float topFade    = SmoothStep(-H * 0.06f, H * 0.07f, py);
        float hudFade    = ComputeHudFade(px, py, W, H);
        float vis        = bottomFade * topFade * hudFade;
        if (vis < 0.02f) continue;

        float flicker = 0.92f + 0.08f * sinf(s->simTime * l.flickerFreq + l.phase)
                              + 0.04f * cosf(s->simTime * (l.flickerFreq * 1.9f) + l.phase * 2.1f);
        float flameBoost = flicker * (1.0f + bassPulse * 0.32f);

        float halfH = LerpF(minDim * 0.0068f, minDim * 0.0245f, l.depth) * l.sizeScale;
        float halfW = halfH * 0.78f;

        // 5a. Dış sıcak parıltı halesi (GlowSprite - 1 DrawBitmap)
        float haloR = halfH * LerpF(3.2f, 4.4f, l.depth) * (1.0f + bassPulse * 0.14f);
        float haloA = Clampf(LerpF(0.22f, 0.42f, l.depth) * vis * glowMul * flameBoost, 0.0f, 0.65f);
        s->haloWarm.Draw(h, px, py + halfH * 0.08f, haloR, haloR * 1.05f, haloA);

        // 5b. Fener kâğıt gövdesi + alt çerçeve (önceden oluşturulmuş birim geometri + SetTransform)
        if (s->lanternBodyGeo && s->lanternBrush) {
            D2D1_MATRIX_3X2_F xf =
                D2D1::Matrix3x2F::Scale(halfW, halfH) *
                D2D1::Matrix3x2F::Rotation(l.tilt) *
                D2D1::Matrix3x2F::Translation(px, py);
            rt->SetTransform(xf * savedTransform);

            // Uzak fenerler hafifçe daha soğuk/soluk, yakın fenerler doygun ve sıcak
            float depthWarm = Clampf(0.55f + 0.45f * l.depth + l.warmShift * 0.08f, 0.35f, 1.0f);
            float bodyAlpha = Clampf(LerpF(0.42f, 0.90f, l.depth) * vis, 0.0f, 0.95f);
            s->lanternBrush->SetColor(CF4(
                Clampf(LerpF(baseBody.r * 0.85f, hotCore.r, 0.18f * depthWarm), 0.0f, 1.0f),
                Clampf(LerpF(baseBody.g * 0.72f, hotCore.g, 0.22f * depthWarm), 0.0f, 1.0f),
                Clampf(LerpF(baseBody.b * 0.60f, hotCore.b, 0.14f * depthWarm), 0.0f, 1.0f),
                bodyAlpha));
            rt->FillGeometry(s->lanternBodyGeo, s->lanternBrush);

            if (l.depth > 0.42f && s->lanternRimGeo && s->rimBrush) {
                s->rimBrush->SetOpacity(vis * LerpF(0.25f, 0.78f, l.depth));
                rt->FillGeometry(s->lanternRimGeo, s->rimBrush);
            }

            rt->SetTransform(savedTransform);
        }

        // 5c. İç alev çekirdeği (GlowSprite - alt-orta odak)
        float coreR = halfH * LerpF(1.05f, 1.38f, l.depth) * (1.0f + bassPulse * 0.18f);
        float coreA = Clampf(LerpF(0.45f, 0.88f, l.depth) * vis * glowMul * flameBoost, 0.0f, 0.98f);
        s->coreFlame.Draw(h, px, py + halfH * 0.26f, coreR * 0.85f, coreR, coreA);
    }

    // 6. Yükselen altın kıvılcımlar (sadece 1'er küçük DrawBitmap)
    for (int i = 0; i < s->activeEmbers; ++i) {
        const Ember& e = s->embers[i];
        float ex = e.x * W;
        float ey = e.y * H;
        float hudFade = ComputeHudFade(ex, ey, W, H);
        float pulse = 0.55f + 0.45f * sinf(s->simTime * 3.8f + e.phase);
        float er = minDim * 0.0038f * e.size * (1.0f + bassPulse * 0.35f);
        float ea = Clampf(e.alpha * pulse * hudFade * glowMul * (1.0f + bassPulse * 0.45f), 0.0f, 0.85f);
        if (ea > 0.03f) {
            s->coreFlame.Draw(h, ex, ey, er, er, ea);
        }
    }
}

// -----------------------------------------------------------------------------
// Eklenti Tanımlayıcı ve Dışa Aktarım
// -----------------------------------------------------------------------------

static const AetherSceneDesc g_sceneDesc = {
    AETHER_PLUGIN_API_VERSION,
    sizeof(AetherSceneDesc),
    L"sky_lanterns",
    L"Dilek Fenerleri",
    AETHER_SCENE_NONE,
    PlgCreate,
    PlgDestroy,
    PlgOnEnter,
    PlgOnExit,
    PlgOnResize,
    PlgOnDeviceLost,
    PlgOnThemeChanged,
    PlgOnConfigReload,
    PlgUpdate,
    PlgDraw,
    PlgWarmUp
};

} // namespace

AETHER_PLUGIN_EXPORT const AetherSceneDesc* AetherGetScene(uint32_t hostApiVersion) {
    if (hostApiVersion != AETHER_PLUGIN_API_VERSION) {
        return nullptr;
    }
    return &g_sceneDesc;
}