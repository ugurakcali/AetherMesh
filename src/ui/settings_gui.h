#pragma once

#include "core/common.h"
#include "plugins/ini_config.h"

#include <d2d1.h>
#include <dwrite.h>
#include <functional>
#include <string>
#include <vector>

struct GuiCallbacks
{
    std::function<int()> getSceneCount;
    std::function<int()> getActiveIndex;
    std::function<const wchar_t*(int)> getSceneId;
    std::function<const wchar_t*(int)> getSceneName;
    std::function<std::wstring(int)> getSceneIniPath;
    std::function<const wchar_t*()> getScenesDir;

    std::function<bool()> getPaused;
    std::function<bool()> getCycle;
    std::function<bool()> getStartup;

    std::function<void(int)> selectScene;
    std::function<void()> togglePause;
    std::function<void()> toggleCycle;
    std::function<void()> toggleStartup;
    std::function<void()> openScenesDir;
    std::function<void()> reloadScenes;
    std::function<void(int)> reloadSceneConfig;
    std::function<void(bool forceAll)> ensureThumbnails;
};

namespace SettingsGui
{
    std::wstring ThumbDir();
    std::wstring ThumbPathFor(const wchar_t* sceneId);

    void Init(HINSTANCE inst, const GuiCallbacks& cbs);
    void Open();
    void Close();
    bool IsOpen();
    void NotifyChanged();
    void ReloadThumbnails();

    // Tanı: pencereyi açmadan WIC PNG olarak çizer
    bool SnapshotPng(const wchar_t* path, int width, int height);
}
