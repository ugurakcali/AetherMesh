#pragma once

#include "core/common.h"
#include <shellapi.h>

namespace Tray
{
    constexpr UINT WM_TRAY = WM_APP + 1;

    enum MenuCommand
    {
        ID_PAUSE = 100,
        ID_STARTUP,
        ID_EXIT,
        ID_CYCLE,
        ID_OPEN_SCENES,
        ID_RELOAD_SCENES,
        ID_OPEN_GUI,
        ID_SCENE0 = 200
    };

    HICON LoadAppIcon(HINSTANCE inst, int size);

    class TrayIcon
    {
    public:
        void Add(HWND msgWnd);
        void Remove();
        void ShowMenu(HWND msgWnd, const wchar_t* const* sceneNames, int sceneCount,
                      int activeScene, bool cycleEnabled, bool manualPause) const;

    private:
        NOTIFYICONDATAW nid_ = {};
    };
}
