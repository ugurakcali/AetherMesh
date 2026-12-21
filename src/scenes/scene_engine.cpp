#include "scenes/scene_engine.h"
#include "core/diag.h"

#include <cstdio>
#include <cwchar>

bool SceneEngine::Init(const wchar_t* appDir)
{
    if (!rc.Init()) return false;
    if (!hud_.Init(rc.dw)) return false;

    // Saf eklenti motoru: tüm sahneler scenes\*.dll kasetlerinden yüklenir.
    scenes_.clear();
    plugins_.Init(appDir);
    plugins_.Sync(rc, scenes_, mode_, 0);
    RebuildSceneNames();
    return true;
}

void SceneEngine::Shutdown()
{
    if (IScene* cur = ActiveScene()) cur->OnExit();
    scenes_.clear();
    sceneNames_.clear();
    plugins_.CleanupShadowDir();
    hud_.Shutdown();
    rc.Shutdown();
}

void SceneEngine::RebuildSceneNames()
{
    sceneNames_.clear();
    sceneNames_.reserve(scenes_.size());
    for (const auto& s : scenes_) sceneNames_.push_back(s->Name());
}

IScene* SceneEngine::ActiveScene()
{
    if (mode_ < 0 || mode_ >= static_cast<int>(scenes_.size())) return nullptr;
    return scenes_[static_cast<size_t>(mode_)].get();
}

const wchar_t* SceneEngine::ActiveId() const
{
    if (mode_ < 0 || mode_ >= static_cast<int>(scenes_.size())) return L"";
    return scenes_[static_cast<size_t>(mode_)]->Id();
}

const wchar_t* SceneEngine::ActiveName() const
{
    if (mode_ < 0 || mode_ >= static_cast<int>(scenes_.size())) return L"";
    return scenes_[static_cast<size_t>(mode_)]->Name();
}

const wchar_t* SceneEngine::SceneIdAt(int i) const
{
    if (i < 0 || i >= static_cast<int>(scenes_.size())) return L"";
    return scenes_[static_cast<size_t>(i)]->Id();
}

const wchar_t* SceneEngine::SceneNameAt(int i) const
{
    if (i < 0 || i >= static_cast<int>(scenes_.size())) return L"";
    return scenes_[static_cast<size_t>(i)]->Name();
}

std::wstring SceneEngine::SceneIniPathAt(int i) const
{
    if (i < 0 || i >= static_cast<int>(scenes_.size())) return L"";
    IScene* sc = scenes_[static_cast<size_t>(i)].get();
    if (!sc->IsPlugin()) return L"";
    return static_cast<const PluginScene*>(sc)->IniPath();
}

int SceneEngine::FindById(const wchar_t* id) const
{
    if (!id || !id[0]) return -1;
    for (size_t i = 0; i < scenes_.size(); i++)
    {
        if (_wcsicmp(scenes_[i]->Id(), id) == 0)
            return static_cast<int>(i);
    }
    return -1;
}

bool SceneEngine::SyncPlugins()
{
    bool changed = plugins_.Sync(rc, scenes_, mode_, 0);
    if (changed) RebuildSceneNames();
    return changed;
}

void SceneEngine::ReloadSceneConfig(int idx)
{
    if (idx < 0 || idx >= static_cast<int>(scenes_.size())) return;
    PluginManager::ForceReloadScene(rc, scenes_[static_cast<size_t>(idx)].get());
}

void SceneEngine::Resize(int w, int h, float s)
{
    rc.Resize(w, h, s);
    hud_.InvalidateLayout();
    themeStamp_ = -100.0;
}

void SceneEngine::ReleaseDevice()
{
    if (IScene* cur = ActiveScene()) cur->OnDeviceLost();
    hud_.InvalidateLayout();
    rc.ReleaseDevice();
    themeStamp_ = -100.0;
}

void SceneEngine::SetMode(int m, bool instant)
{
    if (scenes_.empty()) return;
    if (m < 0 || m >= static_cast<int>(scenes_.size())) m = 0;

    if (IScene* prev = ActiveScene()) prev->OnExit();
    mode_ = m;
    double now = Diag::Now();
    modeStart = now;                     // 30 dk sahne değiştirme sayacı her zaman şimdiden başlar
    fadeStart_ = instant ? -100.0 : now; // açılışta geçiş efektini atla
    if (IScene* next = ActiveScene()) next->OnEnter(rc);
}

bool SceneEngine::Frame(double t, double dt)
{
    if (!rc.EnsureTarget()) return false;
    double t0 = Diag::Now();

    IScene* scene = ActiveScene();
    if (!scene) return false;

    float w = rc.pxW / rc.scale;
    float h = rc.pxH / rc.scale;
    if (w != rc.W || h != rc.H)
    {
        rc.W = w;
        rc.H = h;
        scene->OnResize(rc);
        themeStamp_ = -100.0;
    }

    if (t - themeStamp_ > 2.0)
    {
        themeStamp_ = t;
        rc.UpdateTheme();
        scene->OnThemeChanged(rc);
    }

    bool active = Audio::Read(bandsRaw_);
    musicVis_ += ((active ? 1.0 : 0.0) - musicVis_) * (1.0 - exp(-dt * 3.0));
    double up = 1.0 - exp(-dt * 25.0);
    double down = 1.0 - exp(-dt * 6.0);
    for (int i = 0; i < Audio::Bands; i++)
    {
        float v = active ? bandsRaw_[i] : 0.f;
        bands_[i] += static_cast<float>((v - bands_[i]) * (v > bands_[i] ? up : down));
    }
    bass_ = (bands_[0] + bands_[1] + bands_[2] + bands_[3]) / 4.0 * musicVis_;

    POINT cp;
    GetCursorPos(&cp);
    mx_ = (cp.x - rc.originX) / rc.scale;
    my_ = (cp.y - rc.originY) / rc.scale;
    bool mouseMoved = false;
    bool overDesktop = false;
    if (HWND under = WindowFromPoint(cp))
    {
        wchar_t cls[64] = {};
        GetClassNameW(under, cls, 64);
        overDesktop = (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") ||
                       !wcscmp(cls, L"SHELLDLL_DefView") || !wcscmp(cls, L"SysListView32") ||
                       !wcscmp(cls, L"AetherMeshWall"));
    }
    if (std::isnan(prevMx_) || fabsf(mx_ - prevMx_) + fabsf(my_ - prevMy_) > 0.5f)
    {
        // Başka bir pencerede çalışırken masaüstü duvar kağıdını 60-74 FPS'e fırlatma
        if (!std::isnan(prevMx_) && overDesktop) lastMouseMove_ = t;
        mouseMoved = overDesktop;
    }
    prevMx_ = mx_;
    prevMy_ = my_;
    mAct_ = Clampf(static_cast<float>(1.0 - (t - lastMouseMove_ - 2.0) / 1.2), 0.f, 1.f);
    lively = Diag::g_forceLively || mAct_ > 0.f || musicVis_ > 0.02;

    FrameState fs;
    fs.t = t;
    fs.dt = static_cast<float>(dt);
    fs.mx = mx_;
    fs.my = my_;
    fs.mAct = mAct_;
    fs.mouseMoved = mouseMoved;
    fs.bass = bass_;
    fs.musicVis = musicVis_;
    fs.bands = bands_;

    scene->Update(rc, fs);

    rc.rt->BeginDraw();
    rc.rt->SetTransform(D2D1::Matrix3x2F::Identity());
    D2D1_RECT_F full = D2D1::RectF(0, 0, rc.W, rc.H);

    if (scene->UsesThemeBackground())
    {
        if (rc.bg) rc.rt->FillRectangle(full, rc.bg);
        else rc.rt->Clear(D2D1::ColorF(0, 0, 0));

        float a1x = static_cast<float>(rc.W * (0.28 + 0.12 * sin(t * 0.05)));
        float a1y = static_cast<float>(rc.H * (0.32 + 0.10 * cos(t * 0.037)));
        float a1rx = rc.W * 0.48f, a1ry = rc.H * 0.55f;
        if (rc.aur1Bmp)
            rc.rt->DrawBitmap(rc.aur1Bmp, D2D1::RectF(a1x - a1rx, a1y - a1ry, a1x + a1rx, a1y + a1ry), 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        else
            rc.FillGlow(rc.aur1, a1x, a1y, a1rx, a1ry);

        float a2x = static_cast<float>(rc.W * (0.74 + 0.10 * cos(t * 0.043)));
        float a2y = static_cast<float>(rc.H * (0.70 + 0.09 * sin(t * 0.051)));
        float a2rx = rc.W * 0.42f, a2ry = rc.H * 0.50f;
        if (rc.aur2Bmp)
            rc.rt->DrawBitmap(rc.aur2Bmp, D2D1::RectF(a2x - a2rx, a2y - a2ry, a2x + a2rx, a2y + a2ry), 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        else
            rc.FillGlow(rc.aur2, a2x, a2y, a2rx, a2ry);
    }

    scene->Draw(rc, fs);

    float fade = Clampf(static_cast<float>((t - fadeStart_) / 1.2), 0.f, 1.f);
    if (fade < 1.f && rc.bg)
    {
        rc.bg->SetOpacity(1.f - fade);
        rc.rt->FillRectangle(full, rc.bg);
        rc.bg->SetOpacity(1.f);
    }

    if (scene->UsesThemeBackground())
    {
        if (rc.vignBmp)
            rc.rt->DrawBitmap(rc.vignBmp, full, 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        else if (rc.vign)
            rc.rt->FillRectangle(full, rc.vign);
    }

    hud_.Draw(rc, musicVis_, bands_);

    double tE = Diag::Now();
    HRESULT hr = rc.rt->EndDraw();
    if (SUCCEEDED(hr)) hr = rc.PresentFrame();
    perfDraw += tE - t0;
    perfEnd += Diag::Now() - tE;

    if (hr == static_cast<HRESULT>(D2DERR_RECREATE_TARGET))
    {
        Diag::Log(L"cihaz kayboldu, yeniden oluşturuluyor");
        ReleaseDevice();
        return false;
    }
    return true;
}

void SceneEngine::SnapshotPng(const wchar_t* path, double t)
{
    auto onLost = [this] {
        if (IScene* cur = ActiveScene()) cur->OnDeviceLost();
        hud_.InvalidateLayout();
        themeStamp_ = -100.0;
    };
    auto render = [this, t] {
        Frame(t, 0.016);
    };
    rc.SnapshotPng(path, onLost, render);
}

void SceneEngine::SnapshotSceneTo(int idx, const wchar_t* path, int w, int h)
{
    if (idx < 0 || idx >= SceneCount()) return;
    SetOrigin(0, 0);
    Resize(w, h, 1.f);
    rc.W = static_cast<float>(w);
    rc.H = static_cast<float>(h);
    SetMode(idx, true);
    double t = Diag::Now();
    WarmUpActive(t);
    SnapshotPng(path, t);
}

void SceneEngine::WarmUpActive(double t)
{
    if (IScene* cur = ActiveScene()) cur->WarmUp(rc, t);
}

void SceneEngine::SnapshotAll(const wchar_t* dir)
{
    int keep = mode_;
    for (int s = 0; s < SceneCount(); s++)
    {
        SetMode(s, true);
        double t = Diag::Now();
        if (IScene* cur = ActiveScene()) cur->WarmUp(rc, t);
        wchar_t path[MAX_PATH];
        swprintf(path, MAX_PATH, L"%lsAetherMesh_sahne%d.png", dir, s);
        SnapshotPng(path, t);
    }
    SetMode(keep);
}
