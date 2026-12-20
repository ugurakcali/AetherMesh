#include "platform/tray.h"
#include "platform/config.h"

#include <cmath>
#include <cwchar>

namespace Tray
{
    namespace
    {
        float SegDist(float px, float py, float ax, float ay, float bx, float by)
        {
            float dx = bx - ax, dy = by - ay;
            float t = ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy);
            t = Clampf(t, 0.f, 1.f);
            float qx = ax + dx * t - px;
            float qy = ay + dy * t - py;
            return sqrtf(qx * qx + qy * qy);
        }

        // Tepsi simgesi (kodla çizilen neon ağ)
        HICON MakeIcon(int S)
        {
            BITMAPV5HEADER bi = {};
            bi.bV5Size = sizeof(bi);
            bi.bV5Width = S;
            bi.bV5Height = -S;
            bi.bV5Planes = 1;
            bi.bV5BitCount = 32;
            bi.bV5Compression = BI_BITFIELDS;
            bi.bV5RedMask = 0x00FF0000;
            bi.bV5GreenMask = 0x0000FF00;
            bi.bV5BlueMask = 0x000000FF;
            bi.bV5AlphaMask = 0xFF000000;

            void* bits = nullptr;
            HDC dc = GetDC(nullptr);
            HBITMAP color = CreateDIBSection(dc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
            ReleaseDC(nullptr, dc);
            if (!color) return LoadIcon(nullptr, IDI_APPLICATION);

            constexpr float P[5][2] = { { 6, 24 }, { 15, 6 }, { 26, 13 }, { 22, 27 }, { 14, 17 } };
            constexpr int E[6][2] = { { 0, 4 }, { 1, 4 }, { 2, 4 }, { 3, 4 }, { 1, 2 }, { 2, 3 } };
            float u = 32.f / S; // 1 piksel = u birim
            auto* px = static_cast<DWORD*>(bits);

            for (int y = 0; y < S; y++)
            {
                for (int x = 0; x < S; x++)
                {
                    float fx = (x + 0.5f) * u, fy = (y + 0.5f) * u;
                    float r = 0, g = 0, b = 0, a = 0;
                    auto over = [&](float cr, float cg, float cb, float ca) {
                        r = cr * ca + r * (1.f - ca);
                        g = cg * ca + g * (1.f - ca);
                        b = cb * ca + b * (1.f - ca);
                        a = ca + a * (1.f - ca);
                    };

                    float dl = 1e9f;
                    for (auto& e : E)
                        dl = fminf(dl, SegDist(fx, fy, P[e[0]][0], P[e[0]][1], P[e[1]][0], P[e[1]][1]));

                    float al = Clampf((1.0f - dl) / u + 0.5f, 0.f, 1.f) * 0.86f;
                    if (al > 0) over(0, 229, 255, al);

                    for (int i = 0; i < 4; i++)
                    {
                        float d = hypotf(fx - P[i][0], fy - P[i][1]);
                        float ad = Clampf((3.5f - d) / u + 0.5f, 0.f, 1.f);
                        if (ad > 0) over(160, 120, 255, ad);
                    }

                    float dc4 = hypotf(fx - P[4][0], fy - P[4][1]);
                    float a4 = Clampf((4.2f - dc4) / u + 0.5f, 0.f, 1.f);
                    if (a4 > 0) over(190, 250, 255, a4);

                    if (a > 0) { r /= a; g /= a; b /= a; }
                    px[y * S + x] = (static_cast<DWORD>(a * 255) << 24) |
                                    (static_cast<DWORD>(r) << 16) |
                                    (static_cast<DWORD>(g) << 8) |
                                    static_cast<DWORD>(b);
                }
            }

            HBITMAP mask = CreateBitmap(S, S, 1, 1, nullptr);
            ICONINFO ii = { TRUE, 0, 0, mask, color };
            HICON ic = CreateIconIndirect(&ii);
            DeleteObject(mask);
            DeleteObject(color);
            return ic;
        }
    }

    HICON LoadAppIcon(HINSTANCE inst, int size)
    {
        if (inst)
        {
            HICON h = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, size, size, LR_DEFAULTCOLOR));
            if (h) return h;
        }
        return MakeIcon(size);
    }

    void TrayIcon::Add(HWND msgWnd)
    {
        nid_.cbSize = sizeof(nid_);
        nid_.hWnd = msgWnd;
        nid_.uID = 1;
        nid_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        nid_.uCallbackMessage = WM_TRAY;
        if (!nid_.hIcon) nid_.hIcon = LoadAppIcon(GetModuleHandleW(nullptr), GetSystemMetrics(SM_CXSMICON));
        wcscpy(nid_.szTip, L"AetherMesh");
        Shell_NotifyIconW(NIM_ADD, &nid_);
    }

    void TrayIcon::Remove()
    {
        Shell_NotifyIconW(NIM_DELETE, &nid_);
        if (nid_.hIcon)
        {
            DestroyIcon(nid_.hIcon);
            nid_.hIcon = nullptr;
        }
    }

    void TrayIcon::ShowMenu(HWND msgWnd, const wchar_t* const* sceneNames, int sceneCount,
                            int activeScene, bool cycleEnabled, bool manualPause) const
    {
        HMENU m = CreatePopupMenu();
        AppendMenuW(m, MF_STRING, ID_OPEN_GUI, L"Galeri ve Ayarlar...");
        SetMenuDefaultItem(m, ID_OPEN_GUI, FALSE);
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);

        HMENU sm = CreatePopupMenu();
        for (int i = 0; i < sceneCount; i++)
            AppendMenuW(sm, MF_STRING, ID_SCENE0 + i, sceneNames[i]);
        if (sceneCount > 0)
            CheckMenuRadioItem(sm, ID_SCENE0, ID_SCENE0 + sceneCount - 1, ID_SCENE0 + activeScene, MF_BYCOMMAND);
        AppendMenuW(sm, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(sm, MF_STRING | (cycleEnabled ? MF_CHECKED : 0), ID_CYCLE, L"Sırayla değiştir (30 dk)");
        AppendMenuW(sm, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(sm, MF_STRING, ID_OPEN_SCENES, L"Sahneler klasörünü aç");
        AppendMenuW(sm, MF_STRING, ID_RELOAD_SCENES, L"Sahneleri yenile");

        AppendMenuW(m, MF_POPUP, reinterpret_cast<UINT_PTR>(sm), L"Sahne");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, ID_PAUSE, manualPause ? L"Devam Et" : L"Duraklat");
        AppendMenuW(m, MF_STRING | (Config::IsStartupEnabled() ? MF_CHECKED : 0), ID_STARTUP, L"Windows ile başlat");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, ID_EXIT, L"Çıkış");

        POINT pt;
        GetCursorPos(&pt);
        SetForegroundWindow(msgWnd);
        TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_RIGHTALIGN, pt.x, pt.y, 0, msgWnd, nullptr);
        PostMessageW(msgWnd, WM_NULL, 0, 0);
        DestroyMenu(m);
    }
}
