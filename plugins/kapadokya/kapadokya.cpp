// AetherMesh Sahne Eklentisi: Kapadokya Şafağı (id: kapadokya)
// Derleme:
//   g++ -std=c++17 -O2 -fno-exceptions -fno-rtti -shared -static \
//       plugins/kapadokya/kapadokya.cpp -o plugins/kapadokya/kapadokya.dll \
//       -ld2d1 -ldwrite -lole32 -luser32

#include "sdk/aether_plugin_helpers.h"

#include <cmath>
#include <cstdint>
#include <new>

using namespace AetherSdk;

namespace {

using AetherHost = AetherHostApi;

static inline D2D1_COLOR_F CF4(float r, float g, float b, float a) { return D2D1::ColorF(r, g, b, a); }
static inline D2D1_COLOR_F HexC(uint32_t v) { return CF(Hex(v), 1.0f); }
static inline D2D1_GRADIENT_STOP GS4(float p, D2D1_COLOR_F c) { return { p, c }; }

static constexpr float kPi    = 3.14159265358979323846f;
static constexpr float kTwoPi = 6.28318530717958647692f;

static constexpr int MAX_BALLOONS     = 28;
static constexpr int MAX_DUST         = 48;
static constexpr int MAX_BIRDS        = 10;
static constexpr int MAX_MISTS        = 4;
static constexpr int MAX_CAVE_WINDOWS = 9;

// ---------------------------------------------------------------------------
// Yardımcı matematik ve deterministik PRNG (istisna / RTTI / heap yok)
// ---------------------------------------------------------------------------
static inline float LerpF(float a, float b, float t) {
    return a + (b - a) * t;
}

static inline D2D1_COLOR_F LerpCol(const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float t) {
    t = Clampf(t, 0.0f, 1.0f);
    return CF4(
        LerpF(a.r, b.r, t),
        LerpF(a.g, b.g, t),
        LerpF(a.b, b.b, t),
        LerpF(a.a, b.a, t)
    );
}

static inline float Smoothstep(float e0, float e1, float x) {
    float t = Clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

struct FastRng {
    uint32_t state = 0x51A7C0DEu;
    explicit FastRng(uint32_t seed = 0x51A7C0DEu) : state(seed ? seed : 0x51A7C0DEu) {}
    uint32_t NextU32() {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }
    float Next01() {
        return static_cast<float>(NextU32() & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
    }
    float Range(float lo, float hi) {
        return lo + (hi - lo) * Next01();
    }
};

// ---------------------------------------------------------------------------
// Sahne Ayarları & Dinamik Varlıklar (sabit boyutlu diziler, sıfır heap)
// ---------------------------------------------------------------------------
struct Settings {
    float    speed            = 1.0f;
    int      balloonCount     = 16;
    int      dustCount        = 24;
    int      birdCount        = 4;
    uint32_t skyTop           = 0x0D1324u;
    uint32_t skyMid           = 0x39314Au;
    uint32_t skyHorizon       = 0xE6A16Cu;
    uint32_t valleyTint       = 0x5C3B3Eu;
    float    mistOpacity      = 0.32f;
    float    parallaxStrength = 1.0f;
    float    mouseThermal     = 1.0f;
    float    bassReactivity   = 1.0f;
    bool     showStars        = true;
    bool     showCaveLights   = true;
};

struct Balloon {
    int   layer;        // 0 = uzak, 1 = orta, 2 = yakın (ön plan peri bacalarının önünde)
    float x, y;         // Normalize ekran koordinatı (0..1)
    float baseY;        // Seyir irtifası (0..1)
    float scale;        // min(W, H) oranına göre ölçek
    float driftVx;      // Yatay süzülme hızı (normalize/sn)
    float bobAmp;       // Dikey salınım genliği
    float bobFreq;      // Dikey salınım frekansı
    float phase;        // Faz ofseti
    float swayAmp;      // Hafif eğim açısı (derece)
    float thermalLift;  // Fare / bass kaynaklı geçici yükselme ofseti
    float burner;       // Brülör alev parlaklığı (0..1)
    float burnerTimer;  // Bir sonraki doğal alevlenmeye kalan süre
    float burnerDur;    // Aktif alev süresi
    int   paletteIdx;   // Balon renk paleti indeksi
    float bassAffinity; // Bass tepkisine katılım ağırlığı
};

struct DustMote {
    float x, y;         // Normalize (0..1)
    float vx, vy;
    float size;         // minDim oranı
    float phase;
    float alpha;
};

struct Bird {
    float x, y;         // Normalize (0..1)
    float vx;
    float size;         // minDim oranı
    float flapPhase;
    float flapSpeed;
    float glideOffset;
};

struct MistPuff {
    float x, y;         // Normalize (0..1)
    float vx;
    float rx, ry;       // Genişlik / yükseklik oranı
    float alpha;
};

struct CaveWindow {
    float nx, ny;       // Ön plan kaya üzerindeki normalize konum
    float nw, nh;       // Boyut (minDim oranı)
    float phase;        // Hafif titreşim fazı
};

struct KapadokyaScene {
    Settings cfg;

    // Fırınlanmış katman ve parıltı sprite'ları
    BakedLayer bgBaked;
    GlowSprite burnerGlow;
    GlowSprite burnerCore;
    GlowSprite mistGlow;
    GlowSprite moteGlow;
    GlowSprite sunPulseGlow;

    // Cihaz bağımlı fırça ve ön-oluşturulmuş birim/silüet geometrileri
    ID2D1SolidColorBrush* solidBrush      = nullptr;
    ID2D1PathGeometry*    balloonBodyGeo  = nullptr;
    ID2D1PathGeometry*    balloonStripeGeo = nullptr;
    ID2D1PathGeometry*    balloonBasketGeo = nullptr;
    ID2D1PathGeometry*    birdGeo         = nullptr;
    ID2D1PathGeometry*    fgRidgeGeo      = nullptr;
    ID2D1PathGeometry*    fgCapsGeo       = nullptr;

    // Sabit boyutlu varlık havuzları
    Balloon    balloons[MAX_BALLOONS]        = {};
    DustMote   dust[MAX_DUST]                = {};
    Bird       birds[MAX_BIRDS]              = {};
    MistPuff   mists[MAX_MISTS]              = {};
    CaveWindow windows[MAX_CAVE_WINDOWS]     = {};

    int   activeBalloons = 16;
    int   activeDust     = 24;
    int   activeBirds    = 4;
    int   activeWindows  = 0;

    // Durum & yumuşatılmış girdiler
    float elapsed     = 0.0f;
    float smoothMx    = 0.5f;
    float smoothMy    = 0.5f;
    float smoothBass  = 0.0f;
    float bassPeak    = 0.0f;
    float lastW       = 0.0f;
    float lastH       = 0.0f;

    bool  simReady    = false;
    bool  bgDirty     = true;
    bool  spritesDirty = true;
    bool  geoDirty    = true;
};

// Curated Kapadokya balon renk paleti (gövde + şerit)
struct BalloonColors {
    uint32_t body;
    uint32_t stripe;
};

static constexpr BalloonColors kBalloonPalette[] = {
    { 0xC4563F, 0xF0C987 }, // Terrakota & Altın
    { 0x2F6670, 0xE6B97A }, // Derin Turkuaz & Kum
    { 0xD4933E, 0x6E2E2B }, // Safran & Bordo
    { 0x9C4959, 0xF2D5B3 }, // Gül Kurusu & Krem
    { 0x3D4C70, 0xE3A45B }, // Gece Çiviti & Kehribar
    { 0xB86245, 0x354B5E }, // Kızıl Vadi & Arduvaz
    { 0x567360, 0xEED4A6 }, // Adaçayı & Fildişi
    { 0x8F3C3C, 0xE59A54 }, // Bakır Kızılı & Kayısı
};
static constexpr int kBalloonPaletteCount =
    static_cast<int>(sizeof(kBalloonPalette) / sizeof(kBalloonPalette[0]));

// ---------------------------------------------------------------------------
// Kaynak temizleme (OnDeviceLost, OnExit, OnResize, Destroy)
// ---------------------------------------------------------------------------
static void ReleaseDeviceResources(KapadokyaScene* s) {
    if (!s) return;
    s->bgBaked.Release();
    s->burnerGlow.Release();
    s->burnerCore.Release();
    s->mistGlow.Release();
    s->moteGlow.Release();
    s->sunPulseGlow.Release();

    SafeRelease(s->solidBrush);
    SafeRelease(s->balloonBodyGeo);
    SafeRelease(s->balloonStripeGeo);
    SafeRelease(s->balloonBasketGeo);
    SafeRelease(s->birdGeo);
    SafeRelease(s->fgRidgeGeo);
    SafeRelease(s->fgCapsGeo);

    s->bgDirty      = true;
    s->spritesDirty = true;
    s->geoDirty     = true;
}

// ---------------------------------------------------------------------------
// Ayarları .ini dosyasından okuma
// ---------------------------------------------------------------------------
static void ReadSettings(KapadokyaScene* s, const AetherHost* h, bool isReload) {
    if (!s || !h) return;

    Settings prev = s->cfg;
    Settings n;
    n.speed            = Clampf(h->GetFloat(h->configCtx, "speed", 1.0f), 0.1f, 3.0f);
    n.balloonCount     = static_cast<int>(Clampf(static_cast<float>(h->GetInt(h->configCtx, "balloon_count", 16)), 4.0f, static_cast<float>(MAX_BALLOONS)));
    n.dustCount        = static_cast<int>(Clampf(static_cast<float>(h->GetInt(h->configCtx, "dust_count", 24)), 0.0f, static_cast<float>(MAX_DUST)));
    n.birdCount        = static_cast<int>(Clampf(static_cast<float>(h->GetInt(h->configCtx, "bird_count", 4)), 0.0f, static_cast<float>(MAX_BIRDS)));
    n.skyTop           = h->GetHex(h->configCtx, "sky_top", 0x0D1324u);
    n.skyMid           = h->GetHex(h->configCtx, "sky_mid", 0x39314Au);
    n.skyHorizon       = h->GetHex(h->configCtx, "sky_horizon", 0xE6A16Cu);
    n.valleyTint       = h->GetHex(h->configCtx, "valley_tint", 0x5C3B3Eu);
    n.mistOpacity      = Clampf(h->GetFloat(h->configCtx, "mist_opacity", 0.32f), 0.0f, 0.85f);
    n.parallaxStrength = Clampf(h->GetFloat(h->configCtx, "parallax_strength", 1.0f), 0.0f, 2.0f);
    n.mouseThermal     = Clampf(h->GetFloat(h->configCtx, "mouse_thermal", 1.0f), 0.0f, 2.0f);
    n.bassReactivity   = Clampf(h->GetFloat(h->configCtx, "bass_reactivity", 1.0f), 0.0f, 2.0f);
    n.showStars        = h->GetBool(h->configCtx, "show_stars", true);
    n.showCaveLights   = h->GetBool(h->configCtx, "show_cave_lights", true);

    s->cfg = n;

    if (isReload) {
        if (prev.skyTop != n.skyTop ||
            prev.skyMid != n.skyMid ||
            prev.skyHorizon != n.skyHorizon ||
            prev.valleyTint != n.valleyTint ||
            prev.showStars != n.showStars ||
            fabsf(prev.mistOpacity - n.mistOpacity) > 0.005f) {
            s->bgDirty = true;
        }
        if (prev.skyHorizon != n.skyHorizon ||
            fabsf(prev.mistOpacity - n.mistOpacity) > 0.005f) {
            s->spritesDirty = true;
        }
    }
}

// ---------------------------------------------------------------------------
// Çözünürlüğe göre aktif parçacık/balon limitleri
// ---------------------------------------------------------------------------
static void ApplyResolutionCounts(KapadokyaScene* s, float W, float H) {
    float areaScale = Clampf((W * H) / (1920.0f * 1080.0f), 0.55f, 1.25f);
    s->activeBalloons = static_cast<int>(Clampf(
        static_cast<float>(s->cfg.balloonCount) * LerpF(0.75f, 1.0f, Clampf(areaScale, 0.0f, 1.0f)),
        4.0f, static_cast<float>(MAX_BALLOONS)));
    s->activeDust = static_cast<int>(Clampf(
        static_cast<float>(s->cfg.dustCount) * areaScale,
        0.0f, static_cast<float>(MAX_DUST)));
    s->activeBirds = static_cast<int>(Clampf(
        static_cast<float>(s->cfg.birdCount),
        0.0f, static_cast<float>(MAX_BIRDS)));
}

// ---------------------------------------------------------------------------
// Birim ölçekte tekrar kullanılabilir geometriler (1 kez oluşturulur)
// ---------------------------------------------------------------------------
static bool BuildUnitGeometries(KapadokyaScene* s, ID2D1Factory* fac) {
    if (!fac) return false;

    // 1. Sıcak hava balonu gövdesi (birim yükseklik, merkez ~0,0)
    SafeRelease(s->balloonBodyGeo);
    if (SUCCEEDED(fac->CreatePathGeometry(&s->balloonBodyGeo)) && s->balloonBodyGeo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(s->balloonBodyGeo->Open(&sink)) && sink) {
            sink->BeginFigure(D2D1::Point2F(0.0f, -0.58f), D2D1_FIGURE_BEGIN_FILLED);
            // Sağ kubbe -> karın -> boğaz
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(0.34f, -0.58f),
                D2D1::Point2F(0.49f, -0.34f),
                D2D1::Point2F(0.44f, -0.06f)));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(0.39f,  0.16f),
                D2D1::Point2F(0.20f,  0.30f),
                D2D1::Point2F(0.125f, 0.43f)));
            // Boğaz alt kenarı
            sink->AddLine(D2D1::Point2F(-0.125f, 0.43f));
            // Sol boğaz -> karın -> tepe
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(-0.20f,  0.30f),
                D2D1::Point2F(-0.39f,  0.16f),
                D2D1::Point2F(-0.44f, -0.06f)));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(-0.49f, -0.34f),
                D2D1::Point2F(-0.34f, -0.58f),
                D2D1::Point2F(0.0f,   -0.58f)));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            SafeRelease(sink);
        }
    }

    // 2. Balon ekvatoral dekoratif şerit bandı (tek FillGeometry ile desen)
    SafeRelease(s->balloonStripeGeo);
    if (SUCCEEDED(fac->CreatePathGeometry(&s->balloonStripeGeo)) && s->balloonStripeGeo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(s->balloonStripeGeo->Open(&sink)) && sink) {
            sink->BeginFigure(D2D1::Point2F(-0.435f, -0.24f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(-0.16f, -0.17f),
                D2D1::Point2F( 0.16f, -0.17f),
                D2D1::Point2F( 0.435f, -0.24f)));
            sink->AddLine(D2D1::Point2F(0.425f, -0.04f));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F( 0.15f,  0.03f),
                D2D1::Point2F(-0.15f,  0.03f),
                D2D1::Point2F(-0.425f, -0.04f)));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            SafeRelease(sink);
        }
    }

    // 3. Sepet + iki ince askı halatı (tek birleşik dolgu yolu)
    SafeRelease(s->balloonBasketGeo);
    if (SUCCEEDED(fac->CreatePathGeometry(&s->balloonBasketGeo)) && s->balloonBasketGeo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(s->balloonBasketGeo->Open(&sink)) && sink) {
            // Hasır sepet
            sink->BeginFigure(D2D1::Point2F(-0.085f, 0.53f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F( 0.085f, 0.53f));
            sink->AddLine(D2D1::Point2F( 0.070f, 0.67f));
            sink->AddLine(D2D1::Point2F(-0.070f, 0.67f));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);

            // Sol askı ipi
            sink->BeginFigure(D2D1::Point2F(-0.095f, 0.43f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(-0.075f, 0.43f));
            sink->AddLine(D2D1::Point2F(-0.058f, 0.53f));
            sink->AddLine(D2D1::Point2F(-0.075f, 0.53f));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);

            // Sağ askı ipi
            sink->BeginFigure(D2D1::Point2F(0.075f, 0.43f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(0.095f, 0.43f));
            sink->AddLine(D2D1::Point2F(0.075f, 0.53f));
            sink->AddLine(D2D1::Point2F(0.058f, 0.53f));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);

            sink->Close();
            SafeRelease(sink);
        }
    }

    // 4. Uzak kuş silüeti (birim kanat yayı)
    SafeRelease(s->birdGeo);
    if (SUCCEEDED(fac->CreatePathGeometry(&s->birdGeo)) && s->birdGeo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(s->birdGeo->Open(&sink)) && sink) {
            sink->BeginFigure(D2D1::Point2F(-1.0f, 0.12f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
                D2D1::Point2F(-0.46f, -0.45f), D2D1::Point2F(0.0f, 0.02f)));
            sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
                D2D1::Point2F( 0.46f, -0.45f), D2D1::Point2F(1.0f, 0.12f)));
            sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
                D2D1::Point2F( 0.42f, -0.18f), D2D1::Point2F(0.0f, 0.24f)));
            sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
                D2D1::Point2F(-0.42f, -0.18f), D2D1::Point2F(-1.0f, 0.12f)));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            SafeRelease(sink);
        }
    }

    return true;
}

// ---------------------------------------------------------------------------
// Peri bacası gövde + bazalt şapka sink yardımcısı
// ---------------------------------------------------------------------------
static void AppendChimneyBody(ID2D1GeometrySink* sink, float cx, float baseY,
                              float w, float h, float lean) {
    float halfB = w * 0.52f;
    float halfN = w * 0.19f;
    float topX  = cx + lean * h;
    float topY  = baseY - h;

    sink->BeginFigure(D2D1::Point2F(cx - halfB, baseY), D2D1_FIGURE_BEGIN_FILLED);
    // Sol konik tüf yamaç (hafif rüzgar aşınması kıvrımı)
    sink->AddBezier(D2D1::BezierSegment(
        D2D1::Point2F(cx - halfB * 0.78f, baseY - h * 0.36f),
        D2D1::Point2F(topX - halfN * 1.45f, baseY - h * 0.72f),
        D2D1::Point2F(topX - halfN, topY)));
    // Boyun üstü
    sink->AddLine(D2D1::Point2F(topX + halfN, topY));
    // Sağ konik tüf yamaç
    sink->AddBezier(D2D1::BezierSegment(
        D2D1::Point2F(topX + halfN * 1.48f, baseY - h * 0.70f),
        D2D1::Point2F(cx + halfB * 0.80f, baseY - h * 0.34f),
        D2D1::Point2F(cx + halfB, baseY)));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
}

static void AppendBasaltCap(ID2D1GeometrySink* sink, float cx, float baseY,
                            float w, float h, float lean, float capScale, float tilt) {
    float topX = cx + lean * h;
    float topY = baseY - h;
    float capW = w * 0.34f * capScale;
    float capH = w * 0.25f * capScale;

    sink->BeginFigure(D2D1::Point2F(topX - capW, topY + capH * 0.18f + tilt), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddBezier(D2D1::BezierSegment(
        D2D1::Point2F(topX - capW * 0.85f, topY - capH * 0.95f + tilt),
        D2D1::Point2F(topX + capW * 0.85f, topY - capH * 1.05f - tilt),
        D2D1::Point2F(topX + capW * 1.04f, topY + capH * 0.12f - tilt)));
    sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
        D2D1::Point2F(topX, topY + capH * 0.42f),
        D2D1::Point2F(topX - capW, topY + capH * 0.18f + tilt)));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
}

// ---------------------------------------------------------------------------
// Ön plan paralaks peri bacaları silüeti (ekran boyutu değişince 1 kez kurulur)
// ---------------------------------------------------------------------------
static void BuildForegroundGeometry(KapadokyaScene* s, ID2D1Factory* fac, float W, float H) {
    SafeRelease(s->fgRidgeGeo);
    SafeRelease(s->fgCapsGeo);
    if (!fac || W <= 1.0f || H <= 1.0f) return;

    float marginX = W * 0.04f;
    float marginY = H * 0.05f;
    float minD    = fminf(W, H);

    // Ön plan sırt + sol "Üç Güzeller" grubu + sağ kaya çıkıntısı peri bacaları
    struct FgChimney {
        float nx, baseNy, wFrac, hFrac, lean, capScale, tilt;
    };
    const FgChimney chimneys[] = {
        // Sol ön plan "Üç Güzeller" kümesi
        { 0.055f, 0.92f, 0.088f, 0.265f,  0.03f, 1.18f,  2.0f },
        { 0.125f, 0.91f, 0.072f, 0.215f, -0.02f, 1.12f, -1.5f },
        { 0.182f, 0.93f, 0.058f, 0.165f,  0.04f, 1.05f,  1.2f },
        // Sol-orta küçük sivri tüf sütunu
        { 0.245f, 0.95f, 0.042f, 0.105f, -0.02f, 0.90f,  0.0f },
        // Sağ ön plan kaya oyma yamaç & ikiz peri bacası
        { 0.815f, 0.94f, 0.064f, 0.175f, -0.03f, 1.10f, -1.5f },
        { 0.885f, 0.91f, 0.086f, 0.245f,  0.02f, 1.22f,  1.8f },
        { 0.955f, 0.90f, 0.095f, 0.285f, -0.02f, 1.14f, -2.0f },
    };

    if (SUCCEEDED(fac->CreatePathGeometry(&s->fgRidgeGeo)) && s->fgRidgeGeo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(s->fgRidgeGeo->Open(&sink)) && sink) {
            sink->SetFillMode(D2D1_FILL_MODE_WINDING); // Kaya sırtı ve peri bacası çakışmalarında delik oluşmasını önle
            // Taban kayalık sırtı (paralaks sırasında kenar boşluğu olmaması için taşmalı)
            sink->BeginFigure(D2D1::Point2F(-marginX, H + marginY), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(-marginX, H * 0.83f));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(W * 0.10f, H * 0.82f),
                D2D1::Point2F(W * 0.22f, H * 0.88f),
                D2D1::Point2F(W * 0.34f, H * 0.935f)));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(W * 0.48f, H * 0.968f),
                D2D1::Point2F(W * 0.62f, H * 0.955f),
                D2D1::Point2F(W * 0.74f, H * 0.915f)));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(W * 0.84f, H * 0.880f),
                D2D1::Point2F(W * 0.92f, H * 0.835f),
                D2D1::Point2F(W + marginX, H * 0.815f)));
            sink->AddLine(D2D1::Point2F(W + marginX, H + marginY));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);

            for (const auto& c : chimneys) {
                AppendChimneyBody(sink, W * c.nx, H * c.baseNy,
                                  minD * c.wFrac, H * c.hFrac, c.lean);
            }
            sink->Close();
            SafeRelease(sink);
        }
    }

    if (SUCCEEDED(fac->CreatePathGeometry(&s->fgCapsGeo)) && s->fgCapsGeo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(s->fgCapsGeo->Open(&sink)) && sink) {
            for (const auto& c : chimneys) {
                AppendBasaltCap(sink, W * c.nx, H * c.baseNy,
                                minD * c.wFrac, H * c.hFrac, c.lean,
                                c.capScale, c.tilt * (minD / 1080.0f));
            }
            sink->Close();
            SafeRelease(sink);
        }
    }

    // Ön plan kaya oyma evlerinin sıcak küçük pencere konumları
    const float winCoords[][2] = {
        { 0.042f, 0.890f }, { 0.068f, 0.915f }, { 0.118f, 0.895f },
        { 0.168f, 0.935f }, { 0.822f, 0.928f }, { 0.876f, 0.892f },
        { 0.902f, 0.922f }, { 0.946f, 0.878f }, { 0.962f, 0.918f },
    };
    s->activeWindows = MAX_CAVE_WINDOWS;
    for (int i = 0; i < MAX_CAVE_WINDOWS; ++i) {
        s->windows[i].nx    = winCoords[i][0];
        s->windows[i].ny    = winCoords[i][1];
        s->windows[i].nw    = (i % 3 == 0) ? 0.0046f : 0.0036f;
        s->windows[i].nh    = (i % 2 == 0) ? 0.0072f : 0.0058f;
        s->windows[i].phase = static_cast<float>(i) * 1.37f;
    }
}

// ---------------------------------------------------------------------------
// Tek seferlik fırınlanmış arka plan (gökyüzü, yıldızlar, Erciyes,
// Kızılçukur kanyonları, orta plan peri bacaları, vadi sisi, vinyet)
// ---------------------------------------------------------------------------
static void BakeBackground(KapadokyaScene* s, const AetherHost* h) {
    if (!s || !h || h->W <= 1.0f || h->H <= 1.0f) return;

    const float W    = h->W;
    const float H    = h->H;
    const float minD = fminf(W, H);

    const D2D1_COLOR_F colTop     = HexC(s->cfg.skyTop);
    const D2D1_COLOR_F colMid     = HexC(s->cfg.skyMid);
    const D2D1_COLOR_F colHorizon = HexC(s->cfg.skyHorizon);
    const D2D1_COLOR_F colValley  = HexC(s->cfg.valleyTint);
    const D2D1_COLOR_F colRose    = LerpCol(colMid, colHorizon, 0.48f);

    s->bgBaked.Bake(h, [&](const AetherHostApi* sh) {
        ID2D1RenderTarget* rt = sh ? sh->rt : nullptr;
        if (!rt) return;

        // GetFactory referans sayacını artırmaz — serbest bırakılmamalı!
        ID2D1Factory* fac = nullptr;
        rt->GetFactory(&fac);

        ID2D1SolidColorBrush* br = nullptr;
        if (FAILED(rt->CreateSolidColorBrush(CF4(1, 1, 1, 1), &br)) || !br) return;

        // 1. Dikey şafak gökyüzü gradyanı (sağ üst HUD bölgesi sakin koyu kalır)
        {
            D2D1_GRADIENT_STOP stops[5] = {
                GS4(0.00f, colTop),
                GS4(0.30f, LerpCol(colTop, colMid, 0.72f)),
                GS4(0.54f, colRose),
                GS4(0.74f, colHorizon),
                GS4(1.00f, LerpCol(colHorizon, colValley, 0.55f)),
            };
            ID2D1GradientStopCollection* sc = nullptr;
            ID2D1LinearGradientBrush* lg = nullptr;
            if (SUCCEEDED(rt->CreateGradientStopCollection(stops, 5, &sc)) && sc) {
                if (SUCCEEDED(rt->CreateLinearGradientBrush(
                        D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(0, H)),
                        sc, &lg)) && lg) {
                    rt->FillRectangle(D2D1::RectF(0, 0, W, H), lg);
                    SafeRelease(lg);
                }
                SafeRelease(sc);
            }
        }

        // 2. Şafak parıltısı (sol-orta ufukta: x = 0.34*W, sağ üst HUD'dan uzak)
        {
            const float sunX = W * 0.34f;
            const float sunY = H * 0.67f;
            D2D1_GRADIENT_STOP stops[3] = {
                GS4(0.00f, LerpCol(colHorizon, CF4(1.0f, 0.94f, 0.80f, 1.0f), 0.62f)),
                GS4(0.45f, CF4(colHorizon.r, colHorizon.g, colHorizon.b, 0.28f)),
                GS4(1.00f, CF4(colHorizon.r, colHorizon.g, colHorizon.b, 0.0f)),
            };
            stops[0].color.a = 0.56f;
            ID2D1GradientStopCollection* sc = nullptr;
            ID2D1RadialGradientBrush* rg = nullptr;
            if (SUCCEEDED(rt->CreateGradientStopCollection(stops, 3, &sc)) && sc) {
                if (SUCCEEDED(rt->CreateRadialGradientBrush(
                        D2D1::RadialGradientBrushProperties(
                            D2D1::Point2F(sunX, sunY), D2D1::Point2F(0, 0),
                            W * 0.46f, H * 0.34f),
                        sc, &rg)) && rg) {
                    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sunX, sunY), W * 0.46f, H * 0.34f), rg);
                    SafeRelease(rg);
                }
                SafeRelease(sc);
            }
        }

        // 3. Şafak öncesi dingin yıldızlar (durağan, tek seferlik fırınlanır)
        if (s->cfg.showStars) {
            FastRng rng(0xC49AD0C1u);
            const int starCount = 52;
            for (int i = 0; i < starCount; ++i) {
                float sx = rng.Range(0.02f, 0.98f) * W;
                float sy = rng.Range(0.02f, 0.42f) * H;
                float altFade = 1.0f - Smoothstep(0.08f * H, 0.42f * H, sy);
                // Sağ üst HUD güvenli alanında yıldızları ekstra yumuşat
                float hudDamp = (sx > W - 300.0f && sy < 230.0f) ? 0.35f : 1.0f;
                float alpha = rng.Range(0.18f, 0.58f) * altFade * hudDamp;
                float r = rng.Range(0.65f, 1.45f) * (minD / 1080.0f);
                br->SetColor(CF4(0.96f, 0.94f, 0.90f, alpha));
                rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), r, r), br);
            }
        }

        // 4. Uzak ufuk: Erciyes Dağı silüeti ve Anadolu platosu
        if (fac) {
            ID2D1PathGeometry* farGeo = nullptr;
            if (SUCCEEDED(fac->CreatePathGeometry(&farGeo)) && farGeo) {
                ID2D1GeometrySink* sink = nullptr;
                if (SUCCEEDED(farGeo->Open(&sink)) && sink) {
                    sink->BeginFigure(D2D1::Point2F(0.0f, H), D2D1_FIGURE_BEGIN_FILLED);
                    sink->AddLine(D2D1::Point2F(0.0f, H * 0.675f));
                    sink->AddLine(D2D1::Point2F(W * 0.16f, H * 0.660f));
                    sink->AddLine(D2D1::Point2F(W * 0.31f, H * 0.678f));
                    sink->AddLine(D2D1::Point2F(W * 0.47f, H * 0.665f));
                    // Erciyes volkanik konisi
                    sink->AddLine(D2D1::Point2F(W * 0.58f, H * 0.642f));
                    sink->AddLine(D2D1::Point2F(W * 0.655f, H * 0.582f));
                    sink->AddLine(D2D1::Point2F(W * 0.682f, H * 0.594f));
                    sink->AddLine(D2D1::Point2F(W * 0.708f, H * 0.588f));
                    sink->AddLine(D2D1::Point2F(W * 0.80f, H * 0.648f));
                    sink->AddLine(D2D1::Point2F(W, H * 0.662f));
                    sink->AddLine(D2D1::Point2F(W, H));
                    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                    sink->Close();
                    SafeRelease(sink);
                }
                br->SetColor(LerpCol(colValley, colHorizon, 0.56f));
                rt->FillGeometry(farGeo, br);
                SafeRelease(farGeo);
            }
        }

        // 5. Kızılçukur / Güllüdere katmanlı kanyon masaları (düz tepeli tüf platolar)
        if (fac) {
            ID2D1PathGeometry* mesaGeo = nullptr;
            if (SUCCEEDED(fac->CreatePathGeometry(&mesaGeo)) && mesaGeo) {
                ID2D1GeometrySink* sink = nullptr;
                if (SUCCEEDED(mesaGeo->Open(&sink)) && sink) {
                    sink->BeginFigure(D2D1::Point2F(0.0f, H), D2D1_FIGURE_BEGIN_FILLED);
                    sink->AddLine(D2D1::Point2F(0.0f, H * 0.705f));
                    sink->AddLine(D2D1::Point2F(W * 0.11f, H * 0.692f));
                    sink->AddLine(D2D1::Point2F(W * 0.21f, H * 0.696f));
                    sink->AddLine(D2D1::Point2F(W * 0.27f, H * 0.728f));
                    sink->AddLine(D2D1::Point2F(W * 0.40f, H * 0.735f));
                    sink->AddLine(D2D1::Point2F(W * 0.49f, H * 0.705f));
                    sink->AddLine(D2D1::Point2F(W * 0.61f, H * 0.702f));
                    sink->AddLine(D2D1::Point2F(W * 0.67f, H * 0.732f));
                    sink->AddLine(D2D1::Point2F(W * 0.79f, H * 0.714f));
                    sink->AddLine(D2D1::Point2F(W * 0.90f, H * 0.694f));
                    sink->AddLine(D2D1::Point2F(W, H * 0.704f));
                    sink->AddLine(D2D1::Point2F(W, H));
                    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                    sink->Close();
                    SafeRelease(sink);
                }
                br->SetColor(LerpCol(colValley, colHorizon, 0.34f));
                rt->FillGeometry(mesaGeo, br);
                SafeRelease(mesaGeo);
            }
        }

        // 6. Orta plan vadi tepeleri ve peri bacası tarlası (Göreme / Paşabağ)
        if (fac) {
            const D2D1_COLOR_F midBodyCol = LerpCol(colValley, HexC(0x281B26u), 0.35f);
            const D2D1_COLOR_F midCapCol  = LerpCol(midBodyCol, HexC(0x160E18u), 0.42f);
            const D2D1_COLOR_F midRimCol  = LerpCol(midBodyCol, colHorizon, 0.42f);

            // Orta vadi kıvrımlı zemini
            ID2D1PathGeometry* hillGeo = nullptr;
            if (SUCCEEDED(fac->CreatePathGeometry(&hillGeo)) && hillGeo) {
                ID2D1GeometrySink* sink = nullptr;
                if (SUCCEEDED(hillGeo->Open(&sink)) && sink) {
                    sink->BeginFigure(D2D1::Point2F(0.0f, H), D2D1_FIGURE_BEGIN_FILLED);
                    sink->AddLine(D2D1::Point2F(0.0f, H * 0.775f));
                    sink->AddBezier(D2D1::BezierSegment(
                        D2D1::Point2F(W * 0.14f, H * 0.748f),
                        D2D1::Point2F(W * 0.28f, H * 0.790f),
                        D2D1::Point2F(W * 0.43f, H * 0.782f)));
                    sink->AddBezier(D2D1::BezierSegment(
                        D2D1::Point2F(W * 0.58f, H * 0.774f),
                        D2D1::Point2F(W * 0.72f, H * 0.745f),
                        D2D1::Point2F(W * 0.86f, H * 0.768f)));
                    sink->AddLine(D2D1::Point2F(W, H * 0.758f));
                    sink->AddLine(D2D1::Point2F(W, H));
                    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                    sink->Close();
                    SafeRelease(sink);
                }
                br->SetColor(midBodyCol);
                rt->FillGeometry(hillGeo, br);
                SafeRelease(hillGeo);
            }

            // Orta plan peri bacaları dizisi (11 adet heykelsi baca)
            struct MidChimney {
                float nx, baseNy, wFrac, hFrac, lean, capScale;
            };
            const MidChimney midList[] = {
                { 0.095f, 0.785f, 0.036f, 0.095f,  0.02f, 1.12f },
                { 0.148f, 0.790f, 0.044f, 0.118f, -0.02f, 1.16f },
                { 0.215f, 0.805f, 0.032f, 0.082f,  0.03f, 1.04f },
                { 0.295f, 0.818f, 0.048f, 0.125f, -0.02f, 1.18f },
                { 0.342f, 0.822f, 0.034f, 0.092f,  0.02f, 1.08f },
                { 0.465f, 0.816f, 0.042f, 0.112f, -0.03f, 1.15f },
                { 0.520f, 0.810f, 0.052f, 0.138f,  0.02f, 1.20f },
                { 0.578f, 0.805f, 0.035f, 0.095f, -0.01f, 1.06f },
                { 0.685f, 0.788f, 0.046f, 0.122f,  0.03f, 1.14f },
                { 0.742f, 0.784f, 0.036f, 0.096f, -0.02f, 1.08f },
                { 0.835f, 0.792f, 0.042f, 0.108f,  0.02f, 1.12f },
            };

            ID2D1PathGeometry* midBodies = nullptr;
            ID2D1PathGeometry* midCaps   = nullptr;
            if (SUCCEEDED(fac->CreatePathGeometry(&midBodies)) && midBodies) {
                ID2D1GeometrySink* sink = nullptr;
                if (SUCCEEDED(midBodies->Open(&sink)) && sink) {
                    sink->SetFillMode(D2D1_FILL_MODE_WINDING);
                    for (const auto& m : midList) {
                        AppendChimneyBody(sink, W * m.nx, H * m.baseNy,
                                          minD * m.wFrac, H * m.hFrac, m.lean);
                    }
                    sink->Close();
                    SafeRelease(sink);
                }
                // Hafif şafak kenar parıltısı (1.5 px sola kaydırılmış sıcak alt katman)
                rt->SetTransform(D2D1::Matrix3x2F::Translation(-minD * 0.0018f, 0.0f));
                br->SetColor(midRimCol);
                rt->FillGeometry(midBodies, br);

                rt->SetTransform(D2D1::Matrix3x2F::Identity());
                br->SetColor(midBodyCol);
                rt->FillGeometry(midBodies, br);
                SafeRelease(midBodies);
            }

            if (SUCCEEDED(fac->CreatePathGeometry(&midCaps)) && midCaps) {
                ID2D1GeometrySink* sink = nullptr;
                if (SUCCEEDED(midCaps->Open(&sink)) && sink) {
                    for (const auto& m : midList) {
                        AppendBasaltCap(sink, W * m.nx, H * m.baseNy,
                                        minD * m.wFrac, H * m.hFrac, m.lean,
                                        m.capScale, 0.8f * (minD / 1080.0f));
                    }
                    sink->Close();
                    SafeRelease(sink);
                }
                br->SetColor(midCapCol);
                rt->FillGeometry(midCaps, br);
                SafeRelease(midCaps);
            }
        }

        // 7. Vadi tabanı sabit şafak sisi (orta planla ön planı derinlikçe ayırır)
        if (s->cfg.mistOpacity > 0.01f) {
            D2D1_COLOR_F mistCol = LerpCol(colHorizon, CF4(0.95f, 0.78f, 0.68f, 1.0f), 0.35f);
            float ma = s->cfg.mistOpacity * 0.68f;
            D2D1_GRADIENT_STOP stops[4] = {
                GS4(0.00f, CF4(mistCol.r, mistCol.g, mistCol.b, 0.0f)),
                GS4(0.42f, CF4(mistCol.r, mistCol.g, mistCol.b, ma)),
                GS4(0.75f, CF4(mistCol.r, mistCol.g, mistCol.b, ma * 0.65f)),
                GS4(1.00f, CF4(mistCol.r, mistCol.g, mistCol.b, 0.0f)),
            };
            ID2D1GradientStopCollection* sc = nullptr;
            ID2D1LinearGradientBrush* lg = nullptr;
            if (SUCCEEDED(rt->CreateGradientStopCollection(stops, 4, &sc)) && sc) {
                if (SUCCEEDED(rt->CreateLinearGradientBrush(
                        D2D1::LinearGradientBrushProperties(
                            D2D1::Point2F(0, H * 0.72f), D2D1::Point2F(0, H * 0.96f)),
                        sc, &lg)) && lg) {
                    rt->FillRectangle(D2D1::RectF(0, H * 0.72f, W, H * 0.96f), lg);
                    SafeRelease(lg);
                }
                SafeRelease(sc);
            }
        }

        // 8. Yumuşak kenar vinyeti (gözü yormayan çerçeve ve okunaklı sağ üst HUD)
        {
            D2D1_GRADIENT_STOP stops[3] = {
                GS4(0.00f, CF4(0.03f, 0.04f, 0.09f, 0.00f)),
                GS4(0.68f, CF4(0.03f, 0.04f, 0.09f, 0.06f)),
                GS4(1.00f, CF4(0.03f, 0.04f, 0.09f, 0.36f)),
            };
            ID2D1GradientStopCollection* sc = nullptr;
            ID2D1RadialGradientBrush* rg = nullptr;
            if (SUCCEEDED(rt->CreateGradientStopCollection(stops, 3, &sc)) && sc) {
                if (SUCCEEDED(rt->CreateRadialGradientBrush(
                        D2D1::RadialGradientBrushProperties(
                            D2D1::Point2F(W * 0.44f, H * 0.56f), D2D1::Point2F(0, 0),
                            W * 0.72f, H * 0.72f),
                        sc, &rg)) && rg) {
                    rt->FillRectangle(D2D1::RectF(0, 0, W, H), rg);
                    SafeRelease(rg);
                }
                SafeRelease(sc);
            }
        }

        SafeRelease(br);
    });

    s->bgDirty = false;
}

// ---------------------------------------------------------------------------
// Kompakt GlowSprite fırınlama (canlı RadialGradientBrush yerine)
// ---------------------------------------------------------------------------
static void BakeGlowSprites(KapadokyaScene* s, const AetherHost* h) {
    if (!s || !h) return;
    AetherColor3 horCol = Hex(s->cfg.skyHorizon);

    s->burnerGlow.BakeRadial(h, Hex(0xFF9436u), 0.90f, 64);
    s->burnerCore.BakeRadial(h, Hex(0xFFF3CCu), 0.95f, 64);
    s->mistGlow.BakeRadial(h, Lerp(horCol, Hex(0xE8B49Au), 0.35f), 0.32f, 128);
    s->moteGlow.BakeRadial(h, Hex(0xFFE0A3u), 0.85f, 64);
    s->sunPulseGlow.BakeRadial(h, Lerp(horCol, Hex(0xFFD89Eu), 0.40f), 0.45f, 128);

    s->spritesDirty = false;
}

// ---------------------------------------------------------------------------
// Simülasyon başlangıç dağılımı (dengeli kompozisyon + HUD güvenli alanı)
// ---------------------------------------------------------------------------
static void InitSimulation(KapadokyaScene* s) {
    FastRng rng(0xA37E5109u);

    // Balonları aktif sayıya göre 3 derinlik katmanına dağıt (0: uzak -> 1: orta -> 2: yakın)
    // böylece varsayılan 16 balonda bile tüm derinlik katmanları ve ön plan kahraman balonlar görünür.
    const int nBase     = static_cast<int>(Clampf(static_cast<float>(s->cfg.balloonCount), 4.0f, static_cast<float>(MAX_BALLOONS)));
    const int farCount  = nBase * 38 / 100;
    const int midCount  = nBase * 38 / 100;
    const int nearCount = nBase - farCount - midCount;

    for (int i = 0; i < MAX_BALLOONS; ++i) {
        Balloon& b = s->balloons[i];
        int layer = (i < farCount) ? 0 : ((i < farCount + midCount) ? 1 : 2);
        b.layer = layer;

        // Yatayda dengeli dağılım (ilk karede boşluk/yığılma olmasın)
        int layerIdx   = (layer == 0) ? i : ((layer == 1) ? (i - farCount) : (i - farCount - midCount));
        int layerTotal = (layer == 0) ? farCount : ((layer == 1) ? midCount : (nearCount > 0 ? nearCount : 1));
        if (layer == 2 && i >= nBase) { layerIdx = i - nBase; layerTotal = (MAX_BALLOONS - nBase > 0 ? MAX_BALLOONS - nBase : 1); }
        float slotX    = (static_cast<float>(layerIdx) + rng.Range(0.18f, 0.82f)) / static_cast<float>(layerTotal);
        b.x = Clampf(slotX, 0.04f, 0.96f);

        // Sağ üst HUD bölgesini (x > 0.74, y < 0.26) sakin tutacak irtifa bandı
        float minY = (b.x > 0.72f) ? 0.28f : 0.14f;
        if (layer == 0) {
            b.baseY   = rng.Range(fmaxf(minY, 0.32f), 0.62f);
            b.scale   = rng.Range(0.017f, 0.028f);
            b.driftVx = rng.Range(0.0028f, 0.0052f);
            b.bobAmp  = rng.Range(0.004f, 0.008f);
            b.swayAmp = rng.Range(1.0f, 2.2f);
        } else if (layer == 1) {
            b.baseY   = rng.Range(fmaxf(minY, 0.22f), 0.58f);
            b.scale   = rng.Range(0.034f, 0.052f);
            b.driftVx = rng.Range(0.0055f, 0.0095f);
            b.bobAmp  = rng.Range(0.007f, 0.014f);
            b.swayAmp = rng.Range(1.6f, 3.2f);
        } else {
            b.baseY   = rng.Range(fmaxf(minY, 0.18f), 0.56f);
            b.scale   = rng.Range(0.062f, 0.090f);
            b.driftVx = rng.Range(0.0095f, 0.0150f);
            b.bobAmp  = rng.Range(0.010f, 0.019f);
            b.swayAmp = rng.Range(2.0f, 3.8f);
        }

        b.y            = b.baseY;
        b.bobFreq      = rng.Range(0.32f, 0.62f);
        b.phase        = rng.Range(0.0f, kTwoPi);
        b.thermalLift  = 0.0f;
        b.burner       = (i % 5 == 0) ? rng.Range(0.45f, 0.85f) : 0.0f; // İlk karede sıcak alev parıltısı
        b.burnerTimer  = rng.Range(1.2f, 8.5f);
        b.burnerDur    = 0.0f;
        b.paletteIdx   = i % kBalloonPaletteCount;
        b.bassAffinity = rng.Range(0.45f, 1.0f);
    }

    // Altın sabah toz parçacıkları
    for (int i = 0; i < MAX_DUST; ++i) {
        DustMote& d = s->dust[i];
        d.x     = rng.Range(0.02f, 0.98f);
        d.y     = rng.Range(0.28f, 0.88f);
        d.vx    = rng.Range(0.004f, 0.013f);
        d.vy    = rng.Range(-0.0045f, -0.0012f);
        d.size  = rng.Range(0.0022f, 0.0052f);
        d.phase = rng.Range(0.0f, kTwoPi);
        d.alpha = rng.Range(0.22f, 0.58f);
    }

    // Uzak vadide süzülen kuşlar
    for (int i = 0; i < MAX_BIRDS; ++i) {
        Bird& bd = s->birds[i];
        bd.x           = rng.Range(0.10f, 0.88f);
        bd.y           = rng.Range(0.36f, 0.58f);
        bd.vx          = rng.Range(0.014f, 0.024f);
        bd.size        = rng.Range(0.0045f, 0.0075f);
        bd.flapPhase   = rng.Range(0.0f, kTwoPi);
        bd.flapSpeed   = rng.Range(4.2f, 6.4f);
        bd.glideOffset = rng.Range(0.0f, kTwoPi);
    }

    // Vadi tabanı yavaş hareket eden 4 sis bulutu
    for (int i = 0; i < MAX_MISTS; ++i) {
        MistPuff& m = s->mists[i];
        m.x     = (static_cast<float>(i) + 0.35f) / static_cast<float>(MAX_MISTS);
        m.y     = rng.Range(0.75f, 0.84f);
        m.vx    = rng.Range(0.004f, 0.008f);
        m.rx    = rng.Range(0.22f, 0.34f);
        m.ry    = rng.Range(0.045f, 0.075f);
        m.alpha = rng.Range(0.45f, 0.80f);
    }

    s->simReady = true;
}

// ---------------------------------------------------------------------------
// Tek simülasyon adımı (Update ve WarmUp tarafından paylaşılır)
// ---------------------------------------------------------------------------
static void StepSimulation(KapadokyaScene* s, float dt, float W, float H,
                           float rawMouseX, float rawMouseY, float rawBass) {
    if (dt <= 0.0f) return;
    dt = Clampf(dt, 0.0f, 0.1f);

    const float sp  = s->cfg.speed;
    const float sdt = dt * sp;
    s->elapsed += sdt;

    // Yumuşak fare ve bass takibi
    float targetMx = (W > 1.0f) ? Clampf(rawMouseX / W, 0.0f, 1.0f) : 0.5f;
    float targetMy = (H > 1.0f) ? Clampf(rawMouseY / H, 0.0f, 1.0f) : 0.5f;
    float mLerp    = 1.0f - expf(-dt * 4.5f);
    s->smoothMx   += (targetMx - s->smoothMx) * mLerp;
    s->smoothMy   += (targetMy - s->smoothMy) * mLerp;

    float bClamped = Clampf(rawBass, 0.0f, 1.5f);
    float bRate    = (bClamped > s->smoothBass) ? 14.0f : 4.2f;
    s->smoothBass += (bClamped - s->smoothBass) * (1.0f - expf(-dt * bRate));

    float bassImpulse = fmaxf(0.0f, bClamped - s->bassPeak);
    s->bassPeak = fmaxf(bClamped, s->bassPeak * expf(-dt * 2.8f));

    // Balon güncellemesi
    const float thermalStr = s->cfg.mouseThermal;
    const float bassStr    = s->cfg.bassReactivity;

    for (int i = 0; i < s->activeBalloons; ++i) {
        Balloon& b = s->balloons[i];

        b.x += b.driftVx * sdt;
        if (b.x > 1.12f) {
            b.x = -0.12f;
        }

        // Sağ üst HUD bölgesine yaklaşan balonlar hafifçe aşağıda seyreder
        float hudPush = Smoothstep(0.68f, 0.82f, b.x) * (1.0f - Smoothstep(0.14f, 0.30f, b.baseY));
        float targetY = b.baseY + hudPush * 0.12f
                      + sinf(s->elapsed * b.bobFreq + b.phase) * b.bobAmp;

        // Fare sıcak hava akımı (yaklaşınca yumuşak yükselme ve brülör parıltısı)
        float dx = b.x - s->smoothMx;
        float dy = (b.y - s->smoothMy) * (H / fmaxf(W, 1.0f));
        float distSq = dx * dx + dy * dy;
        float prox = 0.0f;
        if (thermalStr > 0.01f && distSq < 0.048f) {
            prox = 1.0f - sqrtf(distSq) / 0.219f;
            prox = prox * prox * thermalStr;
            b.thermalLift += (-0.032f * prox - b.thermalLift) * (1.0f - expf(-dt * 2.8f));
        } else {
            b.thermalLift *= expf(-dt * 1.4f);
        }

        // Doğal brülör ateşleme döngüsü
        if (b.burnerDur > 0.0f) {
            b.burnerDur -= dt;
            b.burner = fminf(1.0f, b.burner + dt * 3.8f);
        } else {
            b.burner *= expf(-dt * 2.6f);
            b.burnerTimer -= sdt;
            if (b.burnerTimer <= 0.0f) {
                // Deterministik yeni bekleme süresi
                float hval = fmodf(fabsf(sinf(b.phase * 17.3f + s->elapsed * 1.7f) * 43758.5f), 1.0f);
                b.burnerDur   = 0.55f + hval * 0.85f;
                b.burnerTimer = 4.5f + hval * 9.0f;
            }
        }

        // Fare yakınlığı veya müzik bass vuruşu brülörü canlandırır
        if (prox > 0.05f) {
            b.burner = fmaxf(b.burner, Clampf(prox * 0.72f, 0.0f, 0.90f));
        }
        if (bassStr > 0.01f && s->smoothBass > 0.05f) {
            float bGlow = (s->smoothBass * 0.68f + bassImpulse * 0.85f) * bassStr * b.bassAffinity;
            b.burner = fmaxf(b.burner, Clampf(bGlow, 0.0f, 1.0f));
            b.thermalLift -= s->smoothBass * 0.0045f * bassStr * b.bassAffinity * dt;
            b.thermalLift = Clampf(b.thermalLift, -0.055f, 0.02f);
        }

        b.y = targetY + b.thermalLift;
    }

    // Altın sabah toz parçacıkları
    for (int i = 0; i < s->activeDust; ++i) {
        DustMote& d = s->dust[i];
        d.x += (d.vx + sinf(s->elapsed * 0.6f + d.phase) * 0.002f) * sdt;
        d.y += d.vy * sdt;
        if (d.x > 1.04f) d.x = -0.04f;
        if (d.y < 0.22f) {
            d.y = 0.88f;
            d.x = fmodf(d.x + 0.37f, 1.0f);
        }
    }

    // Uzak kuşlar
    for (int i = 0; i < s->activeBirds; ++i) {
        Bird& bd = s->birds[i];
        bd.x += bd.vx * sdt;
        bd.flapPhase += bd.flapSpeed * sdt;
        if (bd.x > 1.08f) {
            bd.x = -0.08f;
            bd.y = 0.36f + fmodf(bd.glideOffset * 0.083f + s->elapsed * 0.01f, 0.22f);
        }
    }

    // Vadi sisi bulutları
    for (int i = 0; i < MAX_MISTS; ++i) {
        MistPuff& m = s->mists[i];
        m.x += m.vx * sdt;
        if (m.x > 1.32f) m.x = -0.32f;
    }
}

// ---------------------------------------------------------------------------
// Tek balon çizimi (birim geometri + SetTransform + GlowSprite)
// ---------------------------------------------------------------------------
static void DrawBalloon(KapadokyaScene* s, const AetherHost* h, const Balloon& b,
                        float parallaxX, float parallaxY,
                        const D2D1_COLOR_F& hazeCol) {
    if (!h || !h->rt || !s->solidBrush || !s->balloonBodyGeo) return;

    const float W    = h->W;
    const float H    = h->H;
    const float minD = fminf(W, H);

    const float cx = b.x * W + parallaxX;
    const float cy = b.y * H + parallaxY;
    const float sc = b.scale * minD;

    // Ekran dışı hızlı eleme
    if (cx < -sc * 1.4f || cx > W + sc * 1.4f || cy < -sc * 1.4f || cy > H + sc * 1.4f) {
        return;
    }

    const BalloonColors& pal = kBalloonPalette[b.paletteIdx];
    const float hazeBlend = (b.layer == 0) ? 0.56f : ((b.layer == 1) ? 0.24f : 0.06f);
    D2D1_COLOR_F bodyCol   = LerpCol(HexC(pal.body), hazeCol, hazeBlend);
    D2D1_COLOR_F stripeCol = LerpCol(HexC(pal.stripe), hazeCol, hazeBlend * 0.85f);

    // Brülör alevi yandığında gövdenin içten sıcak aydınlanması
    if (b.burner > 0.03f) {
        const D2D1_COLOR_F warmTint = HexC(0xFFAF52u);
        bodyCol   = LerpCol(bodyCol, warmTint, b.burner * (b.layer == 2 ? 0.30f : 0.22f));
        stripeCol = LerpCol(stripeCol, HexC(0xFFE4A8u), b.burner * 0.25f);
    }

    // 1. Yumuşak brülör halosu (balon boğazında — önceden fırınlanmış GlowSprite)
    if (b.burner > 0.03f) {
        float haloR = sc * (0.48f + 0.24f * b.burner);
        float haloA = b.burner * ((b.layer == 0) ? 0.34f : ((b.layer == 1) ? 0.52f : 0.68f));
        s->burnerGlow.Draw(h, cx, cy + sc * 0.32f, haloR, haloR * 0.92f, haloA);
    }

    // 2. Birim balon geometrisini ölçekle, hafifçe eğ ve konumlandır
    const float swayDeg = sinf(s->elapsed * 0.85f + b.phase) * b.swayAmp;
    D2D1::Matrix3x2F xf = D2D1::Matrix3x2F::Scale(sc, sc)
                        * D2D1::Matrix3x2F::Rotation(swayDeg)
                        * D2D1::Matrix3x2F::Translation(cx, cy);
    h->rt->SetTransform(xf);

    // Gövde
    s->solidBrush->SetColor(bodyCol);
    h->rt->FillGeometry(s->balloonBodyGeo, s->solidBrush);

    // Dekoratif şerit
    if (s->balloonStripeGeo) {
        s->solidBrush->SetColor(stripeCol);
        h->rt->FillGeometry(s->balloonStripeGeo, s->solidBrush);
    }

    // Sepet (orta ve yakın katmanlar)
    if (b.layer >= 1 && s->balloonBasketGeo) {
        D2D1_COLOR_F basketCol = LerpCol(HexC(0x22171Eu), hazeCol, hazeBlend * 0.65f);
        s->solidBrush->SetColor(basketCol);
        h->rt->FillGeometry(s->balloonBasketGeo, s->solidBrush);
    }

    // 3. Parlak brülör çekirdek kıvılcımı
    if (b.burner > 0.08f && b.layer >= 1) {
        h->rt->SetTransform(D2D1::Matrix3x2F::Identity());
        float coreR = sc * (0.14f + 0.08f * b.burner);
        s->burnerCore.Draw(h, cx, cy + sc * 0.44f, coreR, coreR * 1.15f, b.burner * 0.85f);
    }
}

// ---------------------------------------------------------------------------
// Cihaz kaynaklarının hazır olduğundan emin ol (tembel / güvenli kurulum)
// ---------------------------------------------------------------------------
static bool EnsureResources(KapadokyaScene* s, const AetherHost* h) {
    if (!s || !h || !h->rt || h->W <= 1.0f || h->H <= 1.0f) return false;

    if (fabsf(s->lastW - h->W) > 0.5f || fabsf(s->lastH - h->H) > 0.5f) {
        s->lastW    = h->W;
        s->lastH    = h->H;
        s->bgDirty  = true;
        s->geoDirty = true;
        ApplyResolutionCounts(s, h->W, h->H);
    }

    if (!s->solidBrush) {
        if (FAILED(h->rt->CreateSolidColorBrush(CF4(1, 1, 1, 1), &s->solidBrush))) {
            return false;
        }
    }

    if (s->geoDirty || !s->balloonBodyGeo || !s->fgRidgeGeo) {
        ID2D1Factory* fac = nullptr;
        h->rt->GetFactory(&fac); // Borçlu işaretçi, Release edilmez
        if (fac) {
            if (!s->balloonBodyGeo) {
                BuildUnitGeometries(s, fac);
            }
            BuildForegroundGeometry(s, fac, h->W, h->H);
            s->geoDirty = false;
        }
    }

    if (s->spritesDirty) {
        BakeGlowSprites(s, h);
    }

    if (s->bgDirty) {
        BakeBackground(s, h);
    }

    return true;
}

// ---------------------------------------------------------------------------
// Eklenti Yaşam Döngüsü Geri Çağırımları
// ---------------------------------------------------------------------------
static void* PlgCreate(const AetherHost* h) {
    auto* s = new (std::nothrow) KapadokyaScene();
    if (!s) return nullptr;
    ReadSettings(s, h, false);
    InitSimulation(s);
    if (h && h->W > 1.0f && h->H > 1.0f) {
        ApplyResolutionCounts(s, h->W, h->H);
    }
    return s;
}

static void PlgDestroy(void* inst) {
    auto* s = static_cast<KapadokyaScene*>(inst);
    if (!s) return;
    ReleaseDeviceResources(s);
    delete s;
}

static void PlgOnEnter(void* inst, const AetherHost* h) {
    auto* s = static_cast<KapadokyaScene*>(inst);
    if (!s) return;
    ReadSettings(s, h, false);
    if (!s->simReady) InitSimulation(s);
    if (h && h->W > 1.0f && h->H > 1.0f) {
        ApplyResolutionCounts(s, h->W, h->H);
        EnsureResources(s, h);
    }
}

static void PlgOnExit(void* inst) {
    auto* s = static_cast<KapadokyaScene*>(inst);
    ReleaseDeviceResources(s);
}

static void PlgOnResize(void* inst, const AetherHost* h) {
    auto* s = static_cast<KapadokyaScene*>(inst);
    if (!s) return;
    ReleaseDeviceResources(s);
    if (h && h->W > 1.0f && h->H > 1.0f) {
        s->lastW = h->W;
        s->lastH = h->H;
        ApplyResolutionCounts(s, h->W, h->H);
    }
}

static void PlgOnDeviceLost(void* inst) {
    auto* s = static_cast<KapadokyaScene*>(inst);
    ReleaseDeviceResources(s);
}

static void PlgOnThemeChanged(void* inst, const AetherHost* /*h*/) {
    // Sahne kendi şafak arka planını çizer (AETHER_SCENE_NONE)
    (void)inst;
}

static void PlgOnConfigReload(void* inst, const AetherHost* h) {
    auto* s = static_cast<KapadokyaScene*>(inst);
    if (!s || !h) return;
    ReadSettings(s, h, true);
    if (h->W > 1.0f && h->H > 1.0f) {
        ApplyResolutionCounts(s, h->W, h->H);
    }
}

static void PlgWarmUp(void* inst, const AetherHost* h, double /*t*/) {
    auto* s = static_cast<KapadokyaScene*>(inst);
    if (!s || !h) return;
    ReadSettings(s, h, false);
    if (!s->simReady) InitSimulation(s);
    if (h->W > 1.0f && h->H > 1.0f) {
        ApplyResolutionCounts(s, h->W, h->H);
    }

    const float stepDt = 1.0f / 30.0f;
    const int steps = 90;
    const float cx = (h->W > 1.0f) ? h->W * 0.42f : 800.0f;
    const float cy = (h->H > 1.0f) ? h->H * 0.45f : 480.0f;
    for (int i = 0; i < steps; ++i) {
        StepSimulation(s, stepDt, h->W, h->H, cx, cy, 0.12f);
    }
}

static void PlgUpdate(void* inst, const AetherHost* h, const AetherFrameState* fs) {
    auto* s = static_cast<KapadokyaScene*>(inst);
    if (!s || !h || !fs) return;
    if (!s->simReady) InitSimulation(s);
    StepSimulation(s, fs->dt, h->W, h->H, fs->mx, fs->my, static_cast<float>(fs->bass));
}

static void PlgDraw(void* inst, const AetherHost* h, const AetherFrameState* /*fs*/) {
    auto* s = static_cast<KapadokyaScene*>(inst);
    if (!s || !h || !h->rt) return;
    if (!EnsureResources(s, h)) return;

    const float W    = h->W;
    const float H    = h->H;
    const float minD = fminf(W, H);

    // 1. Fırınlanmış gökyüzü, yıldızlar, Erciyes, kanyonlar ve orta plan peri bacaları (1 draw-call)
    h->rt->SetTransform(D2D1::Matrix3x2F::Identity());
    s->bgBaked.Draw(h);

    // 2. Bass ile hafifçe nefes alan şafak ufuk parıltısı (1 GlowSprite)
    if (s->cfg.bassReactivity > 0.01f && s->smoothBass > 0.015f) {
        float pulseAlpha = Clampf(s->smoothBass * 0.24f * s->cfg.bassReactivity, 0.0f, 0.30f);
        s->sunPulseGlow.Draw(h, W * 0.34f, H * 0.67f, W * 0.42f, H * 0.28f, pulseAlpha);
    }

    // 3. Vadi tabanında yavaşça kayan sabah sisi (4 GlowSprite)
    if (s->cfg.mistOpacity > 0.01f) {
        for (int i = 0; i < MAX_MISTS; ++i) {
            const MistPuff& m = s->mists[i];
            float alpha = m.alpha * s->cfg.mistOpacity;
            s->mistGlow.Draw(h, m.x * W, m.y * H, m.rx * W, m.ry * H, alpha);
        }
    }

    // Fare paralaks vektörü
    const float pStr = s->cfg.parallaxStrength;
    const float mxOfs = (s->smoothMx - 0.5f) * pStr;
    const float myOfs = (s->smoothMy - 0.5f) * pStr;
    const D2D1_COLOR_F hazeCol = LerpCol(HexC(s->cfg.skyHorizon), HexC(s->cfg.skyMid), 0.30f);

    // 4. Uzak ve orta katman balonları (ön plan peri bacalarının arkasında)
    for (int i = 0; i < s->activeBalloons; ++i) {
        const Balloon& b = s->balloons[i];
        if (b.layer >= 2) break; // Dizi derinlik sırasına göre dizili
        float depthFactor = (b.layer == 0) ? 0.006f : 0.014f;
        DrawBalloon(s, h, b, -mxOfs * W * depthFactor, -myOfs * H * depthFactor * 0.5f, hazeCol);
    }

    // 5. Uzak vadide süzülen kuşlar
    if (s->activeBirds > 0 && s->birdGeo && s->solidBrush) {
        s->solidBrush->SetColor(LerpCol(HexC(0x281B26u), hazeCol, 0.35f));
        for (int i = 0; i < s->activeBirds; ++i) {
            const Bird& bd = s->birds[i];
            float bx = bd.x * W - mxOfs * W * 0.010f;
            float by = (bd.y + sinf(s->elapsed * 0.7f + bd.glideOffset) * 0.010f) * H;
            float sc = bd.size * minD;
            float wingY = sc * (0.45f + 0.65f * sinf(bd.flapPhase));
            h->rt->SetTransform(
                D2D1::Matrix3x2F::Scale(sc, wingY) *
                D2D1::Matrix3x2F::Translation(bx, by));
            h->rt->FillGeometry(s->birdGeo, s->solidBrush);
        }
    }

    // 6. Ön plan peri bacaları silüeti ve kaya oyma ev ışıkları (paralaks katmanı)
    const float fgPx = -mxOfs * W * 0.018f;
    const float fgPy = -myOfs * H * 0.008f;
    h->rt->SetTransform(D2D1::Matrix3x2F::Translation(fgPx, fgPy));

    if (s->fgRidgeGeo && s->solidBrush) {
        s->solidBrush->SetColor(HexC(0x1D1420u));
        h->rt->FillGeometry(s->fgRidgeGeo, s->solidBrush);
    }
    if (s->fgCapsGeo && s->solidBrush) {
        s->solidBrush->SetColor(HexC(0x130D17u));
        h->rt->FillGeometry(s->fgCapsGeo, s->solidBrush);
    }

    if (s->cfg.showCaveLights && s->solidBrush) {
        for (int i = 0; i < s->activeWindows; ++i) {
            const CaveWindow& cw = s->windows[i];
            float flicker = 0.78f + 0.22f * sinf(s->elapsed * 1.4f + cw.phase);
            float wx = cw.nx * W;
            float wy = cw.ny * H;
            float ww = cw.nw * minD;
            float wh = cw.nh * minD;
            s->solidBrush->SetColor(CF4(0.98f, 0.76f, 0.42f, 0.72f * flicker));
            h->rt->FillRectangle(D2D1::RectF(wx - ww * 0.5f, wy - wh * 0.5f,
                                             wx + ww * 0.5f, wy + wh * 0.5f),
                                 s->solidBrush);
        }
    }

    // 7. Yakın kahraman balonlar (ön plan peri bacalarının önünde — derinlik katmanı)
    for (int i = 0; i < s->activeBalloons; ++i) {
        const Balloon& b = s->balloons[i];
        if (b.layer < 2) continue;
        DrawBalloon(s, h, b, -mxOfs * W * 0.026f, -myOfs * H * 0.012f, hazeCol);
    }

    // 8. Şafak ışığında süzülen altın toz parçacıkları
    h->rt->SetTransform(D2D1::Matrix3x2F::Identity());
    for (int i = 0; i < s->activeDust; ++i) {
        const DustMote& d = s->dust[i];
        float pulse = 0.55f + 0.45f * sinf(s->elapsed * 1.3f + d.phase);
        float r = d.size * minD;
        s->moteGlow.Draw(h,
                         d.x * W - mxOfs * W * 0.012f,
                         d.y * H - myOfs * H * 0.006f,
                         r, r, d.alpha * pulse);
    }
}

static const AetherSceneDesc g_sceneDesc = {
    AETHER_PLUGIN_API_VERSION,
    sizeof(AetherSceneDesc),
    L"kapadokya",
    L"Kapadokya Şafağı",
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
    if (hostApiVersion != AETHER_PLUGIN_API_VERSION) return nullptr;
    return &g_sceneDesc;
}