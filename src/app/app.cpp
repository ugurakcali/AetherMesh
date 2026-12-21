#include "app/app.h"
#include "audio/audio.h"
#include "core/diag.h"
#include "platform/config.h"
#include "platform/desktop.h"
#include "platform/tray.h"
#include "scenes/scene_engine.h"
#include "ui/settings_gui.h"

#include <dwmapi.h>
#include <shellapi.h>
#include <cstdio>
#include <cwchar>

namespace App
{
    namespace
    {
        enum TimerId { TIMER_MON = 1, TIMER_TB = 2, TIMER_DIAG = 3, TIMER_TRIM = 4 };
        constexpr UINT WM_OPEN_GUI_IPC = WM_APP + 2;

        SceneEngine g_engine;
        Tray::TrayIcon g_tray;
        Platform::DesktopLayout g_layout;

        HINSTANCE g_inst = nullptr;
        HWND g_msgWnd = nullptr;
        HWND g_wall = nullptr;
        HWND g_parent = nullptr;
        HANDLE g_exitEvent = nullptr;
        UINT g_taskbarCreated = 0;

        bool g_manualPause = false;
        bool g_autoPause = false;
        bool g_taskbarClear = false;
        HWND g_lastFg = nullptr;
        bool g_exiting = false;
        bool g_quit = false;
        bool g_cycle = false; // her 30 dakikada bir sonraki sahneye geç

        double g_lastRecreate = -100.0;
        int g_frames = 0;
        int g_diagTicks = 0;
        int g_monTicks = 0;
        wchar_t g_lastReason[160] = L"";

        void SaveActiveScene()
        {
            Config::SetDword(L"Scene", static_cast<DWORD>(g_engine.ActiveIndex()));
            Config::SetString(L"SceneId", g_engine.ActiveId());
        }

        // Eklenti klasörü: önce exe klasöründeki scenes\, yoksa geçerli çalışma klasöründeki scenes\ kullanılır
        std::wstring ResolvePluginBaseDir()
        {
            std::wstring exeBase = Diag::g_dir;
            WIN32_FIND_DATAW fd = {};
            HANDLE h = FindFirstFileW((exeBase + L"scenes\\*.dll").c_str(), &fd);
            if (h != INVALID_HANDLE_VALUE) { FindClose(h); return exeBase; }

            wchar_t cwd[MAX_PATH] = {};
            if (GetCurrentDirectoryW(MAX_PATH, cwd))
            {
                std::wstring cwdBase = cwd;
                if (!cwdBase.empty() && cwdBase.back() != L'\\') cwdBase.push_back(L'\\');
                DWORD attr = GetFileAttributesW((cwdBase + L"scenes").c_str());
                if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY))
                    return cwdBase;
            }
            return exeBase;
        }

        bool Running()
        {
            return !g_manualPause && !g_autoPause && g_wall != nullptr;
        }

        void Reposition()
        {
            if (!g_wall || !g_parent) return;
            int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
            int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
            int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
            int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);

            POINT org = { 0, 0 };
            ClientToScreen(g_parent, &org); // ebeveynin istemci alanı başlangıcı (ekran koordinatı)
            if (g_layout.newLayout && g_layout.defView) // simgelerin hemen altına (WorkerW'nin üstüne) yerleş
                SetWindowPos(g_wall, g_layout.defView, vx - org.x, vy - org.y, vw, vh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            else
                SetWindowPos(g_wall, nullptr, vx - org.x, vy - org.y, vw, vh, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);

            UINT dpi = Platform::GetWindowDpi(g_wall);
            g_engine.SetOrigin(vx, vy);
            g_engine.Resize(vw, vh, dpi / 96.f);
        }

        LRESULT CALLBACK WallProc(HWND h, UINT m, WPARAM w, LPARAM l)
        {
            switch (m)
            {
            case WM_ERASEBKGND: return 1;
            case WM_PAINT:
            {
                PAINTSTRUCT ps;
                BeginPaint(h, &ps);
                EndPaint(h, &ps);
                return 0;
            }
            case WM_NCHITTEST: return HTTRANSPARENT;
            case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
            case WM_DESTROY:
                if (h == g_wall)
                {
                    g_wall = nullptr;
                    g_engine.ReleaseDevice();
                    g_engine.SetHwnd(nullptr);
                }
                return 0;
            }
            return DefWindowProcW(h, m, w, l);
        }

        void CreateWall()
        {
            g_layout = Platform::FindDesktopLayer();
            if (!g_layout.worker)
            {
                Diag::Log(L"WorkerW bulunamadı");
                return;
            }
            g_parent = g_layout.newLayout ? g_layout.progman : g_layout.worker;
            DWORD ex = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | (g_layout.newLayout ? WS_EX_LAYERED : 0);
            g_wall = CreateWindowExW(ex, L"AetherMeshWall", L"AetherMesh",
                                     WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                                     0, 0, 16, 16, g_parent, nullptr, g_inst, nullptr);
            if (!g_wall)
            {
                Diag::Log(L"pencere oluşturulamadı: %lu", GetLastError());
                return;
            }
            if (g_layout.newLayout && !SetLayeredWindowAttributes(g_wall, 0, 255, LWA_ALPHA))
                Diag::Log(L"SetLayeredWindowAttributes başarısız: %lu", GetLastError());

            g_engine.rc.allowFlip = !g_layout.newLayout; // Windows 10/klasik WorkerW'de DXGI Flip-Model; 24H2 WS_EX_LAYERED'da güvenli yedek yol
            g_engine.SetHwnd(g_wall);
            Reposition();
            g_engine.Frame(Diag::Now(), 0.016); // örtülü başlasa bile ilk kare hazır olsun (masaüstü siyah görünmesin)
            Diag::Log(L"pencere yerleştirildi, %dx%d, ölçek=%.2f",
                      g_engine.rc.pxW, g_engine.rc.pxH, g_engine.rc.scale);
        }

        void Recreate()
        {
            double t = Diag::Now();
            if (t - g_lastRecreate < 2.0) return;
            g_lastRecreate = t;
            Diag::Log(L"pencere yeniden oluşturuluyor");
            if (g_wall && IsWindow(g_wall)) DestroyWindow(g_wall);
            g_wall = nullptr;
            g_engine.ReleaseDevice();
            g_engine.SetHwnd(nullptr);
            CreateWall();
        }

        void UpdateRunState()
        {
            bool run = Running();
            static bool wasRunning = true;
            Audio::SetPaused(!run);
            if (!run && wasRunning) Platform::TrimMemory(); // örtülüyken belleği bırak
            wasRunning = run;
        }

        void MonitorTick()
        {
            if (g_exiting) return;
            if (!g_wall || !IsWindow(g_wall) || !IsWindow(g_parent) || GetParent(g_wall) != g_parent)
            {
                Recreate();
                return;
            }

            // Explorer z-sırasını değiştirirse simgelerin hemen altına geri koy
            if (g_layout.newLayout && g_layout.defView && IsWindow(g_layout.defView) &&
                GetWindow(g_layout.defView, GW_HWNDNEXT) != g_wall)
            {
                SetWindowPos(g_wall, g_layout.defView, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                Diag::Log(L"z-sırası düzeltildi");
            }

            Platform::CoverResult c;
            c.pid = GetCurrentProcessId();
            Platform::CheckCover(c);

            g_autoPause = (c.maximized || c.fullscreen) && !Diag::g_forceRun;
            bool wantClear = !(c.maximized || c.fullscreen);
            HWND fg = GetForegroundWindow();
            if (wantClear != g_taskbarClear)
            {
                g_taskbarClear = wantClear;
                g_lastFg = fg;
                Platform::TaskbarApply(wantClear);
                if (wantClear) SetTimer(g_msgWnd, TIMER_TB, 150, nullptr);
                else KillTimer(g_msgWnd, TIMER_TB);
            }
            else if (wantClear && fg != g_lastFg)
            {
                // Odak değiştiğinde (ör. Başlat Menüsü/Görev Çubuğu) tek atımlık şeffaflık tazeleme; sürekli DWM yükü yaratmaz
                g_lastFg = fg;
                SetTimer(g_msgWnd, TIMER_TB, 150, nullptr);
            }

            wchar_t reason[160];
            if (g_autoPause) swprintf(reason, 160, L"örtülü: %ls", c.who);
            else wcscpy(reason, L"masaüstü görünür");
            if (wcscmp(reason, g_lastReason))
            {
                wcscpy(g_lastReason, reason);
                Diag::Log(L"%ls", reason);
            }

            UpdateRunState();

            // Her 500 ms'de bir scenes\ klasöründeki DLL ve INI değişikliklerini canlı denetle
            if ((++g_monTicks & 1) == 0 && g_engine.SyncPlugins())
                SettingsGui::NotifyChanged();

            if (g_cycle && Diag::Now() - g_engine.modeStart > 1800.0 && !g_autoPause)
            {
                int s = (g_engine.ActiveIndex() + 1) % g_engine.SceneCount();
                g_engine.SetMode(s);
                SaveActiveScene();
                SettingsGui::NotifyChanged();
            }
        }

        void Cleanup()
        {
            if (g_exiting) return;
            g_exiting = true;
            SettingsGui::Close();
            KillTimer(g_msgWnd, TIMER_MON);
            KillTimer(g_msgWnd, TIMER_TB);
            Audio::Stop();
            Platform::TaskbarApply(false);
            g_tray.Remove();
            if (g_wall && IsWindow(g_wall)) DestroyWindow(g_wall);
            Platform::RefreshWallpaper();
        }

        void SpawnThumbnailGenerator(bool forceAll)
        {
            wchar_t exe[MAX_PATH] = {};
            GetModuleFileNameW(nullptr, exe, MAX_PATH);
            std::wstring args = forceAll ? L"--thumbs-all" : L"--thumbs";
            ShellExecuteW(nullptr, nullptr, exe, args.c_str(), Diag::g_dir, SW_HIDE);
        }

        void WireGui()
        {
            GuiCallbacks cbs;
            cbs.getSceneCount = [] { return g_engine.SceneCount(); };
            cbs.getActiveIndex = [] { return g_engine.ActiveIndex(); };
            cbs.getSceneId = [](int i) { return g_engine.SceneIdAt(i); };
            cbs.getSceneName = [](int i) { return g_engine.SceneNameAt(i); };
            cbs.getSceneIniPath = [](int i) { return g_engine.SceneIniPathAt(i); };
            cbs.getScenesDir = [] { return g_engine.ScenesDir(); };

            cbs.getPaused = [] { return g_manualPause; };
            cbs.getCycle = [] { return g_cycle; };
            cbs.getStartup = [] { return Config::IsStartupEnabled(); };

            cbs.selectScene = [](int idx) {
                if (idx >= 0 && idx < g_engine.SceneCount())
                {
                    g_engine.SetMode(idx);
                    SaveActiveScene();
                    Diag::Log(L"sahne (GUI): %ls", g_engine.ActiveName());
                }
            };
            cbs.togglePause = [] {
                g_manualPause = !g_manualPause;
                UpdateRunState();
            };
            cbs.toggleCycle = [] {
                g_cycle = !g_cycle;
                Config::SetDword(L"Cycle", g_cycle ? 1 : 0);
            };
            cbs.toggleStartup = [] {
                Config::ToggleStartup();
            };
            cbs.openScenesDir = [] {
                ShellExecuteW(nullptr, L"open", g_engine.ScenesDir(), nullptr, nullptr, SW_SHOWNORMAL);
            };
            cbs.reloadScenes = [] {
                g_engine.SyncPlugins();
            };
            cbs.reloadSceneConfig = [](int idx) {
                g_engine.ReloadSceneConfig(idx);
            };
            cbs.ensureThumbnails = [](bool forceAll) {
                if (forceAll) { SpawnThumbnailGenerator(true); return; }
                bool missing = false;
                for (int i = 0; i < g_engine.SceneCount(); i++)
                {
                    std::wstring p = SettingsGui::ThumbPathFor(g_engine.SceneIdAt(i));
                    if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) { missing = true; break; }
                }
                if (missing) SpawnThumbnailGenerator(false);
            };
            SettingsGui::Init(g_inst, cbs);
        }

        void DiagTick()
        {
            Diag::Log(L"fps≈%.1f çalışıyor=%d  sahne=%d  hazırlık %.3f ms  EndDraw %.3f ms (kare başına)",
                      g_frames / 5.0, static_cast<int>(Running()), g_engine.ActiveIndex(),
                      g_frames ? g_engine.perfDraw * 1000.0 / g_frames : 0.0,
                      g_frames ? g_engine.perfEnd * 1000.0 / g_frames : 0.0);
            g_engine.perfDraw = 0.0;
            g_engine.perfEnd = 0.0;
            g_frames = 0;

            if (++g_diagTicks == 1)
            {
                HWND progman = FindWindowW(L"Progman", nullptr);
                Diag::Log(L"Progman çocukları (üstten alta):");
                for (HWND c = FindWindowExW(progman, nullptr, nullptr, nullptr); c; c = FindWindowExW(progman, c, nullptr, nullptr))
                {
                    wchar_t cls[128];
                    Platform::ClassOf(c, cls, 128);
                    Diag::Log(L"  %ls%ls", cls,
                              c == g_wall ? L"  <- AetherMesh (doğrudan)"
                                          : (c == g_layout.worker ? L"  <- WorkerW" : L""));
                    for (HWND g = FindWindowExW(c, nullptr, nullptr, nullptr); g; g = FindWindowExW(c, g, nullptr, nullptr))
                    {
                        Platform::ClassOf(g, cls, 128);
                        Diag::Log(L"      %ls%ls", cls, g == g_wall ? L"  <- AetherMesh" : L"");
                    }
                }
            }

            Diag::LogMem(L"çalışırken");

            if (!g_autoPause)
            {
                HDC sdc = GetDC(nullptr);
                int sw = GetSystemMetrics(SM_CXSCREEN);
                int sh = GetSystemMetrics(SM_CYSCREEN);
                constexpr float pts[4][2] = { { 0.50f, 0.50f }, { 0.62f, 0.78f }, { 0.40f, 0.30f }, { 0.80f, 0.55f } };
                wchar_t buf[256] = L"ekran pikselleri:";
                int dark = 0;
                for (const auto& p : pts)
                {
                    COLORREF c = GetPixel(sdc, static_cast<int>(sw * p[0]), static_cast<int>(sh * p[1]));
                    int r = GetRValue(c), g = GetGValue(c), b = GetBValue(c);
                    if (r + g + b < 260 && b > g + 6 && b >= r) dark++;
                    wchar_t one[40];
                    swprintf(one, 40, L" (%d,%d,%d)", r, g, b);
                    wcscat(buf, one);
                }
                ReleaseDC(nullptr, sdc);
                Diag::Log(L"%ls → %ls", buf, dark >= 3 ? L"AetherMesh görünüyor" : L"görünmüyor ya da üstte pencere var");
            }

            if (g_diagTicks == 3 && g_wall && Diag::HasFlagFile(L"AetherMesh.snap"))
            {
                wchar_t path[MAX_PATH];
                Diag::BuildPath(path, MAX_PATH, L"AetherMesh_snapshot.png");
                g_engine.SnapshotPng(path, Diag::Now());
            }
            if (g_diagTicks == 3 && g_wall && Diag::HasFlagFile(L"AetherMesh.snapall"))
            {
                g_engine.SnapshotAll(Diag::g_dir);
            }
        }

        LRESULT CALLBACK MsgProc(HWND h, UINT m, WPARAM w, LPARAM l)
        {
            if (m == g_taskbarCreated && g_taskbarCreated)
            {
                g_tray.Add(g_msgWnd);
                g_taskbarClear = !g_taskbarClear;
                MonitorTick();
                return 0;
            }

            switch (m)
            {
            case WM_TIMER:
                if (w == TIMER_MON) MonitorTick();
                else if (w == TIMER_TB)
                {
                    KillTimer(h, TIMER_TB);
                    if (g_taskbarClear && !g_exiting) Platform::TaskbarApply(true);
                }
                else if (w == TIMER_DIAG) DiagTick();
                else if (w == TIMER_TRIM)
                {
                    KillTimer(h, TIMER_TRIM);
                    Diag::LogMem(L"kırpma öncesi");
                    Platform::TrimMemory();
                    Diag::LogMem(L"kırpma sonrası");
                }
                return 0;

            case WM_OPEN_GUI_IPC:
                g_engine.SyncPlugins();
                SettingsGui::Open();
                return 0;

            case Tray::WM_TRAY:
                if (l == WM_RBUTTONUP || l == WM_CONTEXTMENU)
                {
                    g_engine.SyncPlugins();
                    g_tray.ShowMenu(g_msgWnd, g_engine.SceneNames(), g_engine.SceneCount(),
                                    g_engine.ActiveIndex(), g_cycle, g_manualPause);
                }
                else if (l == WM_LBUTTONUP || l == WM_LBUTTONDBLCLK)
                {
                    g_engine.SyncPlugins();
                    SettingsGui::Open();
                }
                return 0;

            case WM_COMMAND:
                switch (LOWORD(w))
                {
                case Tray::ID_OPEN_GUI:
                    g_engine.SyncPlugins();
                    SettingsGui::Open();
                    break;
                case Tray::ID_PAUSE:
                    g_manualPause = !g_manualPause;
                    UpdateRunState();
                    SettingsGui::NotifyChanged();
                    break;
                case Tray::ID_STARTUP:
                    Config::ToggleStartup();
                    SettingsGui::NotifyChanged();
                    break;
                case Tray::ID_EXIT:
                    Cleanup();
                    g_quit = true;
                    break;
                case Tray::ID_CYCLE:
                    g_cycle = !g_cycle;
                    Config::SetDword(L"Cycle", g_cycle ? 1 : 0);
                    SettingsGui::NotifyChanged();
                    break;
                case Tray::ID_OPEN_SCENES:
                    ShellExecuteW(nullptr, L"open", g_engine.ScenesDir(), nullptr, nullptr, SW_SHOWNORMAL);
                    break;
                case Tray::ID_RELOAD_SCENES:
                    g_engine.SyncPlugins();
                    SettingsGui::NotifyChanged();
                    break;
                default:
                    if (LOWORD(w) >= Tray::ID_SCENE0 && LOWORD(w) < Tray::ID_SCENE0 + g_engine.SceneCount())
                    {
                        int s = LOWORD(w) - Tray::ID_SCENE0;
                        g_engine.SetMode(s);
                        SaveActiveScene();
                        SettingsGui::NotifyChanged();
                        Diag::Log(L"sahne: %ls", g_engine.ActiveName());
                    }
                    break;
                }
                return 0;

            case WM_DISPLAYCHANGE:
            case WM_DPICHANGED:
            case WM_SETTINGCHANGE:
                if (m != WM_SETTINGCHANGE || w == SPI_SETWORKAREA) Reposition();
                return 0;

            case WM_QUERYENDSESSION:
                return TRUE;

            case WM_ENDSESSION:
                if (w) Cleanup();
                return 0;
            }
            return DefWindowProcW(h, m, w, l);
        }
    }

    int Run(HINSTANCE inst, PWSTR cmd)
    {
        g_inst = inst;
        Diag::Init(g_engine.rc.renderK);

        if (cmd && wcsstr(cmd, L"--exit"))
        {
            HANDLE ev = OpenEventW(EVENT_MODIFY_STATE, FALSE, L"AetherMesh.Exit.v2");
            if (ev) { SetEvent(ev); CloseHandle(ev); }
            return 0;
        }

        // Ekran dışı PNG önizleme: AetherMesh.exe --snap <sahneNoVeyaId> <dosyaYolu>
        if (cmd)
        {
            if (const wchar_t* sp = wcsstr(cmd, L"--snap "))
            {
                wchar_t sceneArg[128] = {};
                wchar_t outPath[MAX_PATH] = {};
                if (swscanf(sp + 7, L"%127ls %259ls", sceneArg, outPath) == 2 && outPath[0])
                {
                    Platform::InitWin32Apis();
                    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
                    int rcCode = 1;
                    std::wstring baseDir = ResolvePluginBaseDir();
                    if (g_engine.Init(baseDir.c_str()))
                    {
                        int sceneIdx = g_engine.FindById(sceneArg);
                        if (sceneIdx < 0) sceneIdx = _wtoi(sceneArg);
                        g_engine.SetOrigin(0, 0);
                        g_engine.Resize(1920, 1080, 1.f);
                        g_engine.rc.W = 1920.f;
                        g_engine.rc.H = 1080.f;
                        g_engine.SetMode(sceneIdx, true);
                        double t = Diag::Now();
                        g_engine.WarmUpActive(t);
                        g_engine.SnapshotPng(outPath, t);
                        g_engine.Shutdown();
                        rcCode = 0;
                    }
                    CoUninitialize();
                    return rcCode;
                }
            }
        }

        // Önbelleğe 16:9 küçük önizleme PNG'leri üret: --thumbs (eksikler) veya --thumbs-all (tümü)
        if (cmd && (wcsstr(cmd, L"--thumbs-all") || wcsstr(cmd, L"--thumbs")))
        {
            bool forceAll = wcsstr(cmd, L"--thumbs-all") != nullptr;
            Platform::InitWin32Apis();
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            std::wstring baseDir = ResolvePluginBaseDir();
            if (g_engine.Init(baseDir.c_str()))
            {
                for (int i = 0; i < g_engine.SceneCount(); i++)
                {
                    std::wstring tp = SettingsGui::ThumbPathFor(g_engine.SceneIdAt(i));
                    if (!forceAll && GetFileAttributesW(tp.c_str()) != INVALID_FILE_ATTRIBUTES)
                        continue;
                    g_engine.SnapshotSceneTo(i, tp.c_str(), 480, 270);
                }
                g_engine.Shutdown();
            }
            CoUninitialize();
            return 0;
        }

        // GUI PNG ekran görüntüsü (tanı): AetherMesh.exe --gui-snap <dosyaYolu> [genislik yukseklik]
        if (cmd)
        {
            if (const wchar_t* gp = wcsstr(cmd, L"--gui-snap "))
            {
                wchar_t outPath[MAX_PATH] = {};
                int gw = 1080, gh = 720;
                int parsed = swscanf(gp + 11, L"%259ls %d %d", outPath, &gw, &gh);
                if (parsed >= 1 && outPath[0])
                {
                    Platform::InitWin32Apis();
                    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
                    std::wstring baseDir = ResolvePluginBaseDir();
                    if (g_engine.Init(baseDir.c_str()))
                    {
                        wchar_t savedId[128] = {};
                        if (Config::GetString(L"SceneId", savedId, 128))
                        {
                            int byId = g_engine.FindById(savedId);
                            if (byId >= 0) g_engine.SetMode(byId, true);
                        }
                        WireGui();
                        SettingsGui::SnapshotPng(outPath, gw, gh);
                        g_engine.Shutdown();
                    }
                    CoUninitialize();
                    return 0;
                }
            }
        }

        HANDLE mtx = CreateMutexW(nullptr, TRUE, L"AetherMesh.SingleInstance.v2");
        if (GetLastError() == ERROR_ALREADY_EXISTS)
        {
            if (cmd && wcsstr(cmd, L"--gui"))
            {
                if (HWND existing = FindWindowW(L"AetherMeshMsg", L"AetherMesh"))
                    PostMessageW(existing, WM_OPEN_GUI_IPC, 0, 0);
            }
            return 0;
        }
        g_exitEvent = CreateEventW(nullptr, TRUE, FALSE, L"AetherMesh.Exit.v2");

        Platform::InitWin32Apis();
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        Diag::LogMem(L"başlangıç");

        std::wstring baseDir = ResolvePluginBaseDir();
        if (!g_engine.Init(baseDir.c_str()))
        {
            Diag::Log(L"Direct2D başlatılamadı");
            CloseHandle(mtx);
            CoUninitialize();
            return 1;
        }
        Diag::LogMem(L"D2D/DWrite fabrikaları sonrası");

        {
            int s = static_cast<int>(Config::GetDword(L"Scene", 0));
            wchar_t savedId[128] = {};
            if (Config::GetString(L"SceneId", savedId, 128))
            {
                int byId = g_engine.FindById(savedId);
                if (byId >= 0) s = byId;
            }
            g_cycle = Config::GetDword(L"Cycle", 0) != 0;
            Diag::ReadSceneOverride(s, Diag::g_skip);
            g_engine.SetMode(s, true);
            Diag::Log(L"sahne: %ls", g_engine.ActiveName());
        }

        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpfnWndProc = WallProc;
        wc.lpszClassName = L"AetherMeshWall";
        RegisterClassExW(&wc);

        wc.lpfnWndProc = MsgProc;
        wc.lpszClassName = L"AetherMeshMsg";
        RegisterClassExW(&wc);

        g_msgWnd = CreateWindowExW(WS_EX_TOOLWINDOW, L"AetherMeshMsg", L"AetherMesh",
                                   WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
        g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

        Audio::StartThread();
        WireGui();
        CreateWall();
        g_tray.Add(g_msgWnd);
        if (cmd && wcsstr(cmd, L"--gui")) SettingsGui::Open();

        SetTimer(g_msgWnd, TIMER_MON, 250, nullptr);
        SetTimer(g_msgWnd, TIMER_TRIM, 6000, nullptr); // açılıştan sonra başlangıç çöplerini bırak
        if (Diag::g_enabled) SetTimer(g_msgWnd, TIMER_DIAG, 5000, nullptr);
        MonitorTick();

        double last = Diag::Now();
        MSG msg;
        while (!g_quit)
        {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                if (msg.message == WM_QUIT) { g_quit = true; break; }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (g_quit) break;
            if (WaitForSingleObject(g_exitEvent, 0) == WAIT_OBJECT_0) { Cleanup(); break; }

            if (Running())
            {
                double t = Diag::Now();
                // Fare masaüstünde/müzik etkinken ~60 fps, sakinken ~24 fps (kalite kaybı olmadan düşük GPU)
                double budget = g_engine.lively ? (1.0 / 60.0 - 0.004) : (1.0 / 24.0 - 0.003);
                if (t - last >= budget)
                {
                    double dt = fmin(0.05, t - last);
                    last = t;
                    if (g_engine.Frame(t, dt)) g_frames++;
                }
                if (FAILED(DwmFlush())) Sleep(8); // ekran bileşimine senkron bekle
            }
            else
            {
                MsgWaitForMultipleObjects(1, &g_exitEvent, FALSE, INFINITE, QS_ALLINPUT);
                last = Diag::Now();
            }
        }

        Cleanup();
        g_engine.Shutdown();
        if (g_exitEvent) CloseHandle(g_exitEvent);
        CloseHandle(mtx);
        CoUninitialize();
        return 0;
    }
}
