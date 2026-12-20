#include "platform/desktop.h"
#include "core/diag.h"

#include <dwmapi.h>
#include <cwchar>

namespace Platform
{
    namespace
    {
        struct AccentPolicy { int AccentState; int AccentFlags; DWORD GradientColor; int AnimationId; };
        struct WCAData { int Attribute; void* Data; SIZE_T SizeOfData; };

        using PFN_SWCA = BOOL(WINAPI*)(HWND, WCAData*);
        using PFN_GetDpiForWindow = UINT(WINAPI*)(HWND);
        using PFN_SetDpiCtx = BOOL(WINAPI*)(HANDLE);

        PFN_SWCA pSetWCA = nullptr;
        PFN_GetDpiForWindow pGetDpiForWindow = nullptr;

        void TaskbarSet(HWND h, bool clear)
        {
            if (!h || !pSetWCA) return;
            AccentPolicy acc = { clear ? 2 : 0, clear ? 2 : 0, 0, 0 };
            WCAData d = { 19, &acc, sizeof(acc) };
            pSetWCA(h, &d);
            if (!clear) PostMessageW(h, 0x031E, 1, 0); // WM_DWMCOMPOSITIONCHANGED → Explorer stilini geri yükler
        }
    }

    void InitWin32Apis()
    {
        HMODULE u32 = GetModuleHandleW(L"user32.dll");
        if (!u32) return;
        if (auto f = reinterpret_cast<PFN_SetDpiCtx>(GetProcAddress(u32, "SetProcessDpiAwarenessContext")))
            f(reinterpret_cast<HANDLE>(-4)); // Per-Monitor V2
        pGetDpiForWindow = reinterpret_cast<PFN_GetDpiForWindow>(GetProcAddress(u32, "GetDpiForWindow"));
        pSetWCA = reinterpret_cast<PFN_SWCA>(GetProcAddress(u32, "SetWindowCompositionAttribute"));
    }

    UINT GetWindowDpi(HWND hwnd)
    {
        return pGetDpiForWindow ? pGetDpiForWindow(hwnd) : 96;
    }

    void ClassOf(HWND h, wchar_t* buf, int n)
    {
        buf[0] = 0;
        GetClassNameW(h, buf, n);
    }

    // Windows 11 24H2+ düzeni: Progman → [SHELLDLL_DefView (simgeler), WorkerW]. Progman kendi çizim
    // yüzeyi olmadan (WS_EX_NOREDIRECTIONBITMAP) çalıştığı için sıradan bir alt pencere ekranda HİÇ görünmez;
    // duvar kağıdı penceresi KATMANLI (WS_EX_LAYERED) olmalı ve doğrudan Progman'ın çocuğu olarak
    // simgelerin hemen altına, WorkerW'nin üstüne yerleşmeli.
    DesktopLayout FindDesktopLayer()
    {
        DesktopLayout out;
        HWND progman = FindWindowW(L"Progman", nullptr);
        out.progman = progman;
        if (!progman) return out;

        DWORD_PTR r = 0;
        SendMessageTimeoutW(progman, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1000, &r);
        SendMessageTimeoutW(progman, 0x052C, 0, 0, SMTO_NORMAL, 1000, &r);

        HWND worker = FindWindowExW(progman, nullptr, L"WorkerW", nullptr); // Windows 11 24H2+
        if (worker)
        {
            out.newLayout = true;
            out.defView = FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr);
            out.worker = worker;
            Diag::Log(L"24H2 düzeni: Progman=%p DefView=%p WorkerW=%p, Progman exstyle=%08llx",
                      progman, out.defView, worker,
                      static_cast<unsigned long long>(GetWindowLongPtrW(progman, GWL_EXSTYLE)));
            return out;
        }

        struct Ctx { HWND worker; } ctx = { nullptr };
        EnumWindows([](HWND top, LPARAM l) -> BOOL {
            if (FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr))
                reinterpret_cast<Ctx*>(l)->worker = FindWindowExW(nullptr, top, L"WorkerW", nullptr);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&ctx));

        out.worker = ctx.worker;
        Diag::Log(L"WorkerW (klasik düzen): %p", out.worker);
        return out;
    }

    void RefreshWallpaper()
    {
        wchar_t path[MAX_PATH * 2] = {};
        if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH * 2, path, 0) && path[0] &&
            GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
        {
            SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, path, 0); // aynı resmi yeniden uygula
        }
    }

    void TaskbarApply(bool clear)
    {
        TaskbarSet(FindWindowW(L"Shell_TrayWnd", nullptr), clear);
        HWND h = nullptr;
        while ((h = FindWindowExW(nullptr, h, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr)
            TaskbarSet(h, clear);
    }

    void CheckCover(CoverResult& c)
    {
        c.maximized = false;
        c.fullscreen = false;
        c.who[0] = 0;
        POINT pt = { 0, 0 };
        c.primary = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(c.primary, &mi);
        c.mon = mi.rcMonitor;

        EnumWindows([](HWND h, LPARAM l) -> BOOL {
            CoverResult& cr = *reinterpret_cast<CoverResult*>(l);
            if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;

            int cloaked = 0;
            if (SUCCEEDED(DwmGetWindowAttribute(h, 14, &cloaked, sizeof(cloaked))) && cloaked) return TRUE;

            LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
            if (ex & (WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE)) return TRUE;

            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            if (pid == cr.pid) return TRUE;

            wchar_t cls[128];
            ClassOf(h, cls, 128);
            if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") ||
                !wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd"))
                return TRUE;

            if (MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST) != cr.primary) return TRUE;
            if (IsZoomed(h))
            {
                cr.maximized = true;
                if (!cr.who[0]) wcsncpy(cr.who, cls, 127);
                return TRUE;
            }
            if (GetWindowTextLengthW(h) == 0) return TRUE;

            RECT r;
            GetWindowRect(h, &r);
            if (r.left <= cr.mon.left && r.top <= cr.mon.top && r.right >= cr.mon.right && r.bottom >= cr.mon.bottom)
            {
                cr.fullscreen = true;
                if (!cr.who[0]) wcsncpy(cr.who, cls, 127);
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&c));
    }

    void TrimMemory()
    {
        SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
    }
}
