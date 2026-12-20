#pragma once

#include "plugins/ini_config.h"
#include "scenes/scene_base.h"
#include "sdk/aether_plugin.h"

#include <memory>
#include <string>
#include <vector>

class PluginScene final : public IScene
{
public:
    PluginScene(const std::wstring& dllPath, const std::wstring& shadowDir);
    ~PluginScene() override;

    bool Load(RenderContext& rc);
    bool HotReloadIfChanged(RenderContext& rc, bool isActive);
    bool ReloadConfigIfChanged(RenderContext& rc);
    void Unload();

    const std::wstring& DllPath() const { return dllPath_; }
    const std::wstring& IniPath() const { return iniPath_; }
    bool IsLoaded() const { return module_ != nullptr && desc_ != nullptr && inst_ != nullptr; }

    const wchar_t* Id() const override { return id_.c_str(); }
    const wchar_t* Name() const override { return name_.c_str(); }
    bool UsesThemeBackground() const override;
    bool IsPlugin() const override { return true; }

    void OnEnter(RenderContext& rc) override;
    void OnExit() override;
    void OnResize(RenderContext& rc) override;
    void OnDeviceLost() override;
    void OnThemeChanged(RenderContext& rc) override;

    void Update(RenderContext& rc, const FrameState& fs) override;
    void Draw(RenderContext& rc, const FrameState& fs) override;
    void WarmUp(RenderContext& rc, double t) override;

private:
    AetherHostApi BuildHost(RenderContext& rc);
    bool QueryDllTime(FILETIME& out) const;

    std::wstring dllPath_;
    std::wstring shadowDir_;
    std::wstring shadowPath_;
    std::wstring iniPath_;
    std::wstring id_;
    std::wstring name_;

    FILETIME dllMtime_ = {};
    HMODULE module_ = nullptr;
    const AetherSceneDesc* desc_ = nullptr;
    void* inst_ = nullptr;
    IniConfig cfg_;
};

class PluginManager
{
public:
    void Init(const wchar_t* appDir);
    void CleanupShadowDir() const;

    const std::wstring& ScenesDir() const { return scenesDir_; }

    // scenes\*.dll klasörünü tarar: yeni eklenti yükler, değişen DLL veya INI'yi canlı yeniler,
    // silinen eklentiyi güvenle kaldırır. Liste değiştiyse true döner.
    bool Sync(RenderContext& rc, std::vector<std::unique_ptr<IScene>>& scenes,
              int& activeIdx, int builtinCount);

    static bool ForceReloadScene(RenderContext& rc, IScene* scene);

private:
    std::wstring scenesDir_;
    std::wstring shadowDir_;
};
