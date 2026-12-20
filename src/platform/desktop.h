#pragma once

#include "core/common.h"

namespace Platform
{
    struct DesktopLayout
    {
        bool newLayout = false; // Windows 11 24H2+: Progman -> [SHELLDLL_DefView, WorkerW]
        HWND progman = nullptr;
        HWND defView = nullptr;
        HWND worker = nullptr;
    };

    struct CoverResult
    {
        bool maximized = false;
        bool fullscreen = false;
        wchar_t who[128] = {};
        DWORD pid = 0;
        HMONITOR primary = nullptr;
        RECT mon = {};
    };

    void InitWin32Apis();
    UINT GetWindowDpi(HWND hwnd);
    void ClassOf(HWND h, wchar_t* buf, int n);

    DesktopLayout FindDesktopLayer();
    void RefreshWallpaper();
    void TaskbarApply(bool clear);
    void CheckCover(CoverResult& c);
    void TrimMemory();
}
