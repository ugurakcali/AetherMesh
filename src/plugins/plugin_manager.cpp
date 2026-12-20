#include "plugins/plugin_manager.h"
#include "audio/audio.h"
#include "core/diag.h"

#include <algorithm>
#include <cstdio>

namespace
{
    void HostLog(const wchar_t* msg)
    {
        if (msg) Diag::Log(L"[eklenti] %ls", msg);
    }

    double HostNow()
    {
        return Diag::Now();
    }

    int HostGetSkipMask()
    {
        return Diag::g_skip;
    }

    float HostGetFloat(void* ctx, const char* key, float def)
    {
        return ctx ? static_cast<const IniConfig*>(ctx)->GetFloat(key, def) : def;
    }

    int HostGetInt(void* ctx, const char* key, int def)
    {
        return ctx ? static_cast<const IniConfig*>(ctx)->GetInt(key, def) : def;
    }

    uint32_t HostGetHex(void* ctx, const char* key, uint32_t def)
    {
        return ctx ? static_cast<const IniConfig*>(ctx)->GetHex(key, def) : def;
    }

    int HostGetBool(void* ctx, const char* key, int def)
    {
        return ctx ? static_cast<const IniConfig*>(ctx)->GetBool(key, def) : def;
    }

    AetherFrameState ToCFrame(const FrameState& fs)
    {
        AetherFrameState out = {};
        out.t = fs.t;
        out.dt = fs.dt;
        out.mx = fs.mx;
        out.my = fs.my;
        out.mAct = fs.mAct;
        out.mouseMoved = fs.mouseMoved ? 1 : 0;
        out.bass = fs.bass;
        out.musicVis = fs.musicVis;
        out.bands = fs.bands;
        out.bandCount = Audio::Bands;
        return out;
    }

    std::wstring StemOf(const std::wstring& path)
    {
        size_t slash = path.find_last_of(L"\\/");
        std::wstring file = (slash == std::wstring::npos) ? path : path.substr(slash + 1);
        size_t dot = file.find_last_of(L'.');
        return (dot == std::wstring::npos) ? file : file.substr(0, dot);
    }

    std::wstring ReplaceExt(const std::wstring& path, const wchar_t* newExt)
    {
        size_t dot = path.find_last_of(L'.');
        if (dot == std::wstring::npos) return path + newExt;
        return path.substr(0, dot) + newExt;
    }

    unsigned g_shadowSeq = 0;
}

PluginScene::PluginScene(const std::wstring& dllPath, const std::wstring& shadowDir)
    : dllPath_(dllPath), shadowDir_(shadowDir), iniPath_(ReplaceExt(dllPath, L".ini"))
{
    cfg_.SetPath(iniPath_);
}

PluginScene::~PluginScene()
{
    Unload();
}

AetherHostApi PluginScene::BuildHost(RenderContext& rc)
{
    AetherHostApi h = {};
    h.apiVersion = AETHER_PLUGIN_API_VERSION;
    h.structSize = sizeof(AetherHostApi);
    h.factory = rc.factory;
    h.dw = rc.dw;
    h.roundCap = rc.roundCap;
    h.rt = rc.rt;
    h.dc1 = rc.dc1;
    h.solid = rc.solid;
    h.bg = rc.bg;
    h.aur1 = rc.aur1;
    h.aur2 = rc.aur2;
    h.glow1 = rc.glow1;
    h.glow2 = rc.glow2;
    h.vign = rc.vign;
    h.W = rc.W;
    h.H = rc.H;
    h.scale = rc.scale;
    h.renderK = rc.renderK;
    h.theme = {
        { rc.th.top.r, rc.th.top.g, rc.th.top.b },
        { rc.th.bottom.r, rc.th.bottom.g, rc.th.bottom.b },
        { rc.th.a1.r, rc.th.a1.g, rc.th.a1.b },
        { rc.th.a2.r, rc.th.a2.g, rc.th.a2.b },
    };
    h.configCtx = &cfg_;
    h.Log = HostLog;
    h.Now = HostNow;
    h.GetSkipMask = HostGetSkipMask;
    h.GetFloat = HostGetFloat;
    h.GetInt = HostGetInt;
    h.GetHex = HostGetHex;
    h.GetBool = HostGetBool;
    return h;
}

bool PluginScene::QueryDllTime(FILETIME& out) const
{
    WIN32_FILE_ATTRIBUTE_DATA fad = {};
    if (!GetFileAttributesExW(dllPath_.c_str(), GetFileExInfoStandard, &fad))
        return false;
    out = fad.ftLastWriteTime;
    return true;
}

bool PluginScene::Load(RenderContext& rc)
{
    Unload();

    FILETIME ft = {};
    if (!QueryDllTime(ft)) return false;

    // Gölge kopya: orijinal DLL hiç kilitlenmez, böylece çalışırken üzerine derlenip canlı yenilenebilir
    CreateDirectoryW(shadowDir_.c_str(), nullptr);
    wchar_t shadowName[MAX_PATH];
    swprintf(shadowName, MAX_PATH, L"%ls%ls_%lu_%u.dll",
             shadowDir_.c_str(), StemOf(dllPath_).c_str(), GetCurrentProcessId(), ++g_shadowSeq);

    if (!CopyFileW(dllPath_.c_str(), shadowName, FALSE))
    {
        Diag::Log(L"eklenti kopyalanamadı: %ls (err=%lu)", dllPath_.c_str(), GetLastError());
        return false;
    }

    HMODULE mod = LoadLibraryW(shadowName);
    if (!mod)
    {
        Diag::Log(L"eklenti yüklenemedi: %ls (err=%lu)", dllPath_.c_str(), GetLastError());
        DeleteFileW(shadowName);
        return false;
    }

    auto getScene = reinterpret_cast<PFN_AetherGetScene>(GetProcAddress(mod, "AetherGetScene"));
    if (!getScene)
    {
        Diag::Log(L"eklentide AetherGetScene yok: %ls", dllPath_.c_str());
        FreeLibrary(mod);
        DeleteFileW(shadowName);
        return false;
    }

    const AetherSceneDesc* desc = getScene(AETHER_PLUGIN_API_VERSION);
    if (!desc || desc->apiVersion != AETHER_PLUGIN_API_VERSION || !desc->id || !desc->name ||
        !desc->Create || !desc->Destroy || !desc->Draw)
    {
        Diag::Log(L"eklenti API sürümü uyumsuz veya eksik: %ls", dllPath_.c_str());
        FreeLibrary(mod);
        DeleteFileW(shadowName);
        return false;
    }

    cfg_.Load();
    AetherHostApi host = BuildHost(rc);
    void* inst = desc->Create(&host);
    if (!inst)
    {
        Diag::Log(L"eklenti örneği oluşturulamadı: %ls", dllPath_.c_str());
        FreeLibrary(mod);
        DeleteFileW(shadowName);
        return false;
    }

    module_ = mod;
    desc_ = desc;
    inst_ = inst;
    shadowPath_ = shadowName;
    dllMtime_ = ft;
    id_ = desc->id;
    name_ = desc->name;

    Diag::Log(L"eklenti yüklendi: %ls (%ls)", name_.c_str(), id_.c_str());
    return true;
}

void PluginScene::Unload()
{
    if (desc_ && inst_)
    {
        if (desc_->OnExit) desc_->OnExit(inst_);
        if (desc_->Destroy) desc_->Destroy(inst_);
    }
    inst_ = nullptr;
    desc_ = nullptr;
    if (module_)
    {
        FreeLibrary(module_);
        module_ = nullptr;
    }
    if (!shadowPath_.empty())
    {
        DeleteFileW(shadowPath_.c_str());
        shadowPath_.clear();
    }
}

bool PluginScene::HotReloadIfChanged(RenderContext& rc, bool isActive)
{
    FILETIME ft = {};
    if (!QueryDllTime(ft)) return false;
    if (ft.dwLowDateTime == dllMtime_.dwLowDateTime && ft.dwHighDateTime == dllMtime_.dwHighDateTime)
        return false;

    Diag::Log(L"eklenti değişti, canlı yenileniyor: %ls", dllPath_.c_str());
    if (!Load(rc)) return false;

    if (isActive)
    {
        OnEnter(rc);
        if (rc.rt) OnThemeChanged(rc);
    }
    return true;
}

bool PluginScene::ReloadConfigIfChanged(RenderContext& rc)
{
    if (!IsLoaded()) return false;
    if (!cfg_.ReloadIfChanged()) return false;

    Diag::Log(L"ayar dosyası canlı yenilendi: %ls", iniPath_.c_str());
    if (desc_->OnConfigReload)
    {
        AetherHostApi host = BuildHost(rc);
        desc_->OnConfigReload(inst_, &host);
    }
    return true;
}

bool PluginScene::UsesThemeBackground() const
{
    return desc_ && ((desc_->flags & AETHER_SCENE_USES_THEME_BG) != 0);
}

void PluginScene::OnEnter(RenderContext& rc)
{
    if (!IsLoaded()) return;
    cfg_.ReloadIfChanged();
    if (desc_->OnEnter)
    {
        AetherHostApi host = BuildHost(rc);
        desc_->OnEnter(inst_, &host);
    }
}

void PluginScene::OnExit()
{
    if (IsLoaded() && desc_->OnExit) desc_->OnExit(inst_);
}

void PluginScene::OnResize(RenderContext& rc)
{
    if (IsLoaded() && desc_->OnResize)
    {
        AetherHostApi host = BuildHost(rc);
        desc_->OnResize(inst_, &host);
    }
}

void PluginScene::OnDeviceLost()
{
    if (IsLoaded() && desc_->OnDeviceLost) desc_->OnDeviceLost(inst_);
}

void PluginScene::OnThemeChanged(RenderContext& rc)
{
    if (IsLoaded() && desc_->OnThemeChanged)
    {
        AetherHostApi host = BuildHost(rc);
        desc_->OnThemeChanged(inst_, &host);
    }
}

void PluginScene::Update(RenderContext& rc, const FrameState& fs)
{
    if (IsLoaded() && desc_->Update)
    {
        AetherHostApi host = BuildHost(rc);
        AetherFrameState cfs = ToCFrame(fs);
        desc_->Update(inst_, &host, &cfs);
    }
}

void PluginScene::Draw(RenderContext& rc, const FrameState& fs)
{
    if (IsLoaded() && desc_->Draw)
    {
        AetherHostApi host = BuildHost(rc);
        AetherFrameState cfs = ToCFrame(fs);
        desc_->Draw(inst_, &host, &cfs);
    }
}

void PluginScene::WarmUp(RenderContext& rc, double t)
{
    if (IsLoaded() && desc_->WarmUp)
    {
        AetherHostApi host = BuildHost(rc);
        desc_->WarmUp(inst_, &host, t);
    }
}

// ────────────────────────── PluginManager ──────────────────────────

void PluginManager::Init(const wchar_t* appDir)
{
    scenesDir_ = std::wstring(appDir) + L"scenes\\";
    CreateDirectoryW(scenesDir_.c_str(), nullptr);

    wchar_t tmp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tmp);
    shadowDir_ = std::wstring(tmp) + L"AetherMesh_plugins\\";
    CreateDirectoryW(shadowDir_.c_str(), nullptr);
    CleanupShadowDir();
}

void PluginManager::CleanupShadowDir() const
{
    if (shadowDir_.empty()) return;
    WIN32_FIND_DATAW fd = {};
    HANDLE h = FindFirstFileW((shadowDir_ + L"*.dll").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do
    {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            DeleteFileW((shadowDir_ + fd.cFileName).c_str()); // başka süreçte kilitliyse sessizce geçer
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

bool PluginManager::Sync(RenderContext& rc, std::vector<std::unique_ptr<IScene>>& scenes,
                         int& activeIdx, int builtinCount)
{
    if (scenesDir_.empty()) return false;

    // 1. scenes\*.dll dosyalarını tara
    std::vector<std::wstring> found;
    WIN32_FIND_DATAW fd = {};
    HANDLE h = FindFirstFileW((scenesDir_ + L"*.dll").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE)
    {
        do
        {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                found.push_back(scenesDir_ + fd.cFileName);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(found.begin(), found.end());

    bool listChanged = false;

    // 2. Silinen eklentileri kaldır, kalanların DLL/INI değişikliklerini canlı yenile
    for (int i = builtinCount; i < static_cast<int>(scenes.size());)
    {
        auto* ps = static_cast<PluginScene*>(scenes[static_cast<size_t>(i)].get());
        auto it = std::find(found.begin(), found.end(), ps->DllPath());
        if (it == found.end())
        {
            Diag::Log(L"eklenti kaldırıldı: %ls", ps->Name());
            bool wasActive = (i == activeIdx);
            if (wasActive) ps->OnExit();
            scenes.erase(scenes.begin() + i);
            if (wasActive)
            {
                activeIdx = 0;
                if (!scenes.empty()) scenes[0]->OnEnter(rc);
            }
            else if (i < activeIdx)
            {
                activeIdx--;
            }
            listChanged = true;
            continue;
        }

        bool isActive = (i == activeIdx);
        if (ps->HotReloadIfChanged(rc, isActive)) listChanged = true;
        ps->ReloadConfigIfChanged(rc);
        found.erase(it);
        i++;
    }

    // 3. Yeni eklenen DLL'leri yükle
    for (const auto& dllPath : found)
    {
        auto ps = std::make_unique<PluginScene>(dllPath, shadowDir_);
        if (ps->Load(rc))
        {
            scenes.push_back(std::move(ps));
            listChanged = true;
        }
    }

    return listChanged;
}

bool PluginManager::ForceReloadScene(RenderContext& rc, IScene* scene)
{
    if (!scene || !scene->IsPlugin()) return false;
    return static_cast<PluginScene*>(scene)->ReloadConfigIfChanged(rc);
}
