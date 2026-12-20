#pragma once

#include "audio/audio.h"
#include "plugins/plugin_manager.h"
#include "render/hud.h"
#include "render/renderer.h"
#include "scenes/scene_base.h"

#include <memory>
#include <string>
#include <vector>

class SceneEngine
{
public:
    RenderContext rc;
    bool lively = true; // fare/müzik etkinse 60 fps, değilse 30 fps yeterli
    double modeStart = -100.0;
    double perfDraw = 0.0;
    double perfEnd = 0.0;

    bool Init(const wchar_t* appDir);
    void Shutdown();

    void SetHwnd(HWND hwnd) { rc.hwnd = hwnd; }
    void SetOrigin(int ox, int oy) { rc.originX = ox; rc.originY = oy; }
    void Resize(int w, int h, float s);
    void ReleaseDevice();

    int SceneCount() const { return static_cast<int>(scenes_.size()); }
    int ActiveIndex() const { return mode_; }
    const wchar_t* ActiveId() const;
    const wchar_t* ActiveName() const;
    const wchar_t* SceneIdAt(int i) const;
    const wchar_t* SceneNameAt(int i) const;
    std::wstring SceneIniPathAt(int i) const;
    const wchar_t* const* SceneNames() const { return sceneNames_.data(); }
    const wchar_t* ScenesDir() const { return plugins_.ScenesDir().c_str(); }

    int FindById(const wchar_t* id) const;
    bool SyncPlugins();
    void ReloadSceneConfig(int idx);

    void SetMode(int m, bool instant = false);
    bool Frame(double t, double dt);

    void SnapshotPng(const wchar_t* path, double t);
    void SnapshotSceneTo(int idx, const wchar_t* path, int w, int h);
    void SnapshotAll(const wchar_t* dir);
    void WarmUpActive(double t);

private:
    IScene* ActiveScene();
    void RebuildSceneNames();

    Hud hud_;
    PluginManager plugins_;
    std::vector<std::unique_ptr<IScene>> scenes_;
    std::vector<const wchar_t*> sceneNames_;

    int mode_ = 0;
    double fadeStart_ = -100.0;
    double themeStamp_ = -100.0;

    float bandsRaw_[Audio::Bands] = {};
    float bands_[Audio::Bands] = {};
    double musicVis_ = 0.0;
    double bass_ = 0.0;

    double lastMouseMove_ = -100.0;
    float prevMx_ = NAN, prevMy_ = NAN;
    float mx_ = 0.f, my_ = 0.f, mAct_ = 0.f;
};
