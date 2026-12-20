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
#include <d2d1_2.h>
#include <dwrite.h>
#include <cstdint>

// AetherMesh Plugin SDK — sürüm kontrollü kararlı C-ABI.
// Yeni ana program özellikleri yapının sonuna eklenir; eski eklentiler yeniden derlenmeden çalışmaya devam eder.
constexpr uint32_t AETHER_PLUGIN_API_VERSION = 1;

enum AetherSceneFlags : uint32_t
{
    AETHER_SCENE_NONE = 0,
    AETHER_SCENE_USES_THEME_BG = 1u << 0, // AetherMesh'in saat-bazlı arka planını ve vinyetini kullanır
};

struct AetherColor3
{
    float r, g, b;
};

struct AetherTheme
{
    AetherColor3 top, bottom, a1, a2;
};

struct AetherFrameState
{
    double t;
    float dt;
    float mx;
    float my;
    float mAct;
    int mouseMoved;
    double bass;
    double musicVis;
    const float* bands;
    int bandCount;
};

struct AetherHostApi
{
    uint32_t apiVersion;
    uint32_t structSize;

    // Cihazdan bağımsız COM arayüzleri
    ID2D1Factory* factory;
    IDWriteFactory* dw;
    ID2D1StrokeStyle* roundCap;

    // Cihaza bağlı (her karede / OnResize / OnThemeChanged sırasında güncel)
    ID2D1RenderTarget* rt;
    ID2D1DeviceContext1* dc1;
    ID2D1SolidColorBrush* solid;

    // Ortak tema fırçaları
    ID2D1LinearGradientBrush* bg;
    ID2D1RadialGradientBrush* aur1;
    ID2D1RadialGradientBrush* aur2;
    ID2D1RadialGradientBrush* glow1;
    ID2D1RadialGradientBrush* glow2;
    ID2D1RadialGradientBrush* vign;

    // Çizim alanı ölçüleri ve geçerli tema
    float W, H;
    float scale;
    float renderK;
    AetherTheme theme;

    // Eklentiye özel ayar bağlamı (host tarafından sağlanır)
    void* configCtx;

    // Host yardımcı işlevleri
    void (*Log)(const wchar_t* msg);
    double (*Now)();
    int (*GetSkipMask)();

    // Canlı ayar okuyucular (scenes/<id>.ini dosyasından)
    float (*GetFloat)(void* configCtx, const char* key, float def);
    int (*GetInt)(void* configCtx, const char* key, int def);
    uint32_t (*GetHex)(void* configCtx, const char* key, uint32_t def);
    int (*GetBool)(void* configCtx, const char* key, int def);
};

struct AetherSceneDesc
{
    uint32_t apiVersion;
    uint32_t structSize;
    const wchar_t* id;   // kararlı kimlik (ör. L"black_hole") — ayar dosyası ve kayıt defteri için
    const wchar_t* name; // menüde görünen ad (ör. L"Kara Delik")
    uint32_t flags;      // AetherSceneFlags bit maskesi

    void* (*Create)(const AetherHostApi* host);
    void (*Destroy)(void* inst);

    void (*OnEnter)(void* inst, const AetherHostApi* host);
    void (*OnExit)(void* inst);
    void (*OnResize)(void* inst, const AetherHostApi* host);
    void (*OnDeviceLost)(void* inst);
    void (*OnThemeChanged)(void* inst, const AetherHostApi* host);
    void (*OnConfigReload)(void* inst, const AetherHostApi* host);

    void (*Update)(void* inst, const AetherHostApi* host, const AetherFrameState* fs);
    void (*Draw)(void* inst, const AetherHostApi* host, const AetherFrameState* fs);
    void (*WarmUp)(void* inst, const AetherHostApi* host, double t);
};

using PFN_AetherGetScene = const AetherSceneDesc* (*)(uint32_t hostApiVersion);

#define AETHER_PLUGIN_EXPORT extern "C" __declspec(dllexport)
