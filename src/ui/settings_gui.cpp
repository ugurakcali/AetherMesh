#include "ui/settings_gui.h"
#include "platform/desktop.h"
#include "platform/tray.h"

#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wincodec.h>

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <unordered_map>

namespace SettingsGui
{
    namespace
    {
        constexpr const wchar_t* kWndClass = L"AetherMeshSettingsGui";
        constexpr UINT_PTR kTimerThumb = 71;

        // Koyu modern palet
        constexpr D2D1_COLOR_F kColBg      = { 0.051f, 0.063f, 0.102f, 1.0f }; // #0d101a
        constexpr D2D1_COLOR_F kColPanel   = { 0.075f, 0.094f, 0.145f, 1.0f }; // #131825
        constexpr D2D1_COLOR_F kColCard    = { 0.090f, 0.114f, 0.176f, 1.0f }; // #171d2d
        constexpr D2D1_COLOR_F kColCardHov = { 0.118f, 0.149f, 0.227f, 1.0f }; // #1e263a
        constexpr D2D1_COLOR_F kColBorder  = { 0.165f, 0.208f, 0.302f, 1.0f }; // #2a354d
        constexpr D2D1_COLOR_F kColAccent  = { 0.133f, 0.827f, 0.933f, 1.0f }; // #22d3ee
        constexpr D2D1_COLOR_F kColAccent2 = { 0.545f, 0.361f, 0.965f, 1.0f }; // #8b5cf6
        constexpr D2D1_COLOR_F kColText    = { 0.925f, 0.945f, 0.980f, 1.0f }; // #ecf1fa
        constexpr D2D1_COLOR_F kColMuted   = { 0.545f, 0.600f, 0.710f, 1.0f }; // #8b99b5
        constexpr D2D1_COLOR_F kColBtn     = { 0.110f, 0.141f, 0.216f, 1.0f }; // #1c2437
        constexpr D2D1_COLOR_F kColBtnHov  = { 0.155f, 0.196f, 0.294f, 1.0f }; // #27324b
        constexpr D2D1_COLOR_F kColPause   = { 0.960f, 0.620f, 0.043f, 1.0f }; // #f59e0b

        enum ControlKind { CTRL_SLIDER, CTRL_COLOR, CTRL_BOOL };
        struct IniControl
        {
            std::string key;
            std::wstring label;
            ControlKind kind = CTRL_SLIDER;
            float minV = 0.f, maxV = 3.f;
            float floatVal = 1.f;
            uint32_t hexVal = 0xffffff;
            bool boolVal = true;
            D2D1_RECT_F rect = {}; // track rect for slider, swatch rect for color, pill rect for bool
            D2D1_RECT_F rowRect = {};
        };

        enum HitType { HIT_NONE, HIT_CARD, HIT_BTN, HIT_SLIDER, HIT_COLOR, HIT_BOOL };
        enum BtnId
        {
            BTN_FOLDER = 1,
            BTN_REFRESH,
            BTN_PAUSE,
            BTN_STARTUP,
            BTN_CYCLE,
            BTN_EDIT_INI,
            BTN_REBUILD_THUMBS,
            BTN_COUNT
        };

        struct HitTarget
        {
            HitType type = HIT_NONE;
            int id = 0;
            D2D1_RECT_F rect = {};
        };

        HINSTANCE g_inst = nullptr;
        GuiCallbacks g_cbs;
        HWND g_hwnd = nullptr;

        ID2D1Factory* g_factory = nullptr;
        IDWriteFactory* g_dw = nullptr;
        IDWriteTextFormat *g_fmtTitle = nullptr, *g_fmtSub = nullptr, *g_fmtBody = nullptr, *g_fmtSmall = nullptr, *g_fmtBadge = nullptr;
        IDWriteInlineObject* g_trimSign = nullptr;
        ID2D1HwndRenderTarget* g_rt = nullptr;
        ID2D1SolidColorBrush* g_br = nullptr;
        IWICImagingFactory* g_wic = nullptr;
        HICON g_iconBig = nullptr, g_iconSmall = nullptr;

        std::unordered_map<std::wstring, ID2D1Bitmap*> g_thumbs;
        std::vector<HitTarget> g_hits;
        std::vector<IniControl> g_controls;
        IniConfig g_activeIni;
        int g_loadedIniScene = -1;

        float g_winW = 1040.f, g_winH = 680.f, g_dpiScale = 1.f;
        float g_scrollY = 0.f, g_maxScrollY = 0.f;
        float g_panelScrollY = 0.f, g_maxPanelScrollY = 0.f;
        HitType g_hoverType = HIT_NONE;
        int g_hoverId = -1;
        int g_dragSliderIdx = -1;
        DWORD g_lastIniSave = 0;
        bool g_iniDirtySave = false;

        std::wstring g_thumbDirCache;

        std::wstring LabelForKey(const std::string& k)
        {
            if (k == "speed") return L"Hız";
            if (k == "density") return L"Yoğunluk";
            if (k == "rain_density") return L"Yağmur Yoğunluğu";
            if (k == "size") return L"Boyut";
            if (k == "tilt") return L"Eğim Açısı";
            if (k == "stars") return L"Yıldız Sayısı";
            if (k == "glow") return L"Parıltı";
            if (k == "glitch") return L"Kuantum Glitch";
            if (k == "wind") return L"Rüzgâr";
            if (k == "amplitude") return L"Dalga Yüksekliği";
            if (k == "link_dist") return L"Bağlantı Mesafesi";
            if (k == "bass_react") return L"Bas Tepkisi";
            if (k == "mouse_react") return L"Fare Tepkisi";
            if (k == "show_grid") return L"Arka Plan Izgarası";
            if (k == "color_core") return L"Çekirdek Rengi";
            if (k == "color_mid") return L"Orta Halka Rengi";
            if (k == "color_outer") return L"Dış Disk Rengi";
            if (k == "color_edge") return L"Kenar Rengi";
            if (k == "color_head") return L"Öncü Glif Rengi";
            if (k == "color_body") return L"Ana Akış Rengi";
            if (k == "color_dim") return L"Uzak Akış Rengi";
            if (k == "color_accent") return L"Vurgu / Glitch Rengi";
            if (k == "color_bg") return L"Arka Plan Rengi";
            if (k == "color_bg_top") return L"Üst Arka Plan";
            if (k == "color_bg_bot") return L"Alt Arka Plan";
            if (k == "color_top") return L"Üst Su Rengi";
            if (k == "color_bot") return L"Derinlik Rengi";
            if (k == "color_jelly_1") return L"Denizanası 1";
            if (k == "color_jelly_2") return L"Denizanası 2";
            if (k == "color_sky_top") return L"Gökyüzü Üst";
            if (k == "color_sky_bot") return L"Gökyüzü Alt";
            if (k == "color_petal") return L"Yaprak Rengi";
            if (k == "color_moon") return L"Ay Rengi";
            if (k == "color_warm") return L"Ateşböceği Rengi";
            if (k == "color_sun_top") return L"Güneş Üst";
            if (k == "color_sun_bot") return L"Güneş Alt";
            if (k == "color_grid") return L"Izgara Rengi";
            if (k == "color_rim") return L"Uzak Dağ Rengi";
            if (k == "color_neon_1") return L"Neon 1";
            if (k == "color_neon_2") return L"Neon 2";
            if (k == "color_neon_3") return L"Neon 3";
            if (k == "color_1") return L"Renk 1";
            if (k == "color_2") return L"Renk 2";
            if (k == "color_3") return L"Renk 3";

            std::wstring out;
            for (char ch : k)
                out.push_back(ch == '_' ? L' ' : static_cast<wchar_t>(ch));
            if (!out.empty() && out[0] >= L'a' && out[0] <= L'z') out[0] -= 32;
            return out;
        }

        void RangeForKey(const std::string& k, float& minV, float& maxV)
        {
            minV = 0.1f; maxV = 3.0f;
            if (k == "tilt") { minV = -45.f; maxV = 45.f; }
            else if (k == "size") { minV = 0.45f; maxV = 1.65f; }
            else if (k == "speed") { minV = 0.1f; maxV = 3.5f; }
            else if (k == "link_dist") { minV = 60.f; maxV = 260.f; }
            else if (k == "wind") { minV = -2.0f; maxV = 3.0f; }
            else if (k == "bass_react" || k == "mouse_react") { minV = 0.0f; maxV = 3.0f; }
            else if (k == "glow" || k == "glitch") { minV = 0.0f; maxV = 2.5f; }
            else if (k == "density" || k == "rain_density" || k == "stars" || k == "amplitude") { minV = 0.3f; maxV = 2.2f; }
        }

        void LoadActiveIniControls(bool force = false)
        {
            if (!g_cbs.getActiveIndex || !g_cbs.getSceneIniPath) return;
            int active = g_cbs.getActiveIndex();
            if (!force && active == g_loadedIniScene) return;
            g_loadedIniScene = active;
            g_controls.clear();

            std::wstring iniPath = g_cbs.getSceneIniPath(active);
            g_activeIni.SetPath(iniPath);
            if (!g_activeIni.Load()) return;

            for (const auto& e : g_activeIni.Entries())
            {
                IniControl c;
                c.key = e.key;
                c.label = LabelForKey(e.key);
                if (e.key.rfind("color_", 0) == 0)
                {
                    c.kind = CTRL_COLOR;
                    c.hexVal = g_activeIni.GetHex(e.key.c_str(), 0xffffff);
                }
                else if (e.key.rfind("show_", 0) == 0)
                {
                    c.kind = CTRL_BOOL;
                    c.boolVal = g_activeIni.GetBool(e.key.c_str(), 1) != 0;
                }
                else
                {
                    c.kind = CTRL_SLIDER;
                    RangeForKey(e.key, c.minV, c.maxV);
                    c.floatVal = g_activeIni.GetFloat(e.key.c_str(), 1.0f);
                }
                g_controls.push_back(c);
            }
        }

        void CommitIniControl(const IniControl& c, bool immediate)
        {
            char buf[64];
            if (c.kind == CTRL_COLOR)
                snprintf(buf, sizeof(buf), "%06x", c.hexVal & 0xFFFFFFu);
            else if (c.kind == CTRL_BOOL)
                snprintf(buf, sizeof(buf), "%d", c.boolVal ? 1 : 0);
            else if (c.maxV >= 20.f)
                snprintf(buf, sizeof(buf), "%.0f", c.floatVal);
            else
                snprintf(buf, sizeof(buf), "%.2f", c.floatVal);

            g_activeIni.SetRaw(c.key, buf);
            DWORD now = GetTickCount();
            if (immediate || (now - g_lastIniSave > 90))
            {
                g_activeIni.Save();
                g_lastIniSave = now;
                g_iniDirtySave = false;
                if (g_cbs.reloadSceneConfig) g_cbs.reloadSceneConfig(g_loadedIniScene);
            }
            else
            {
                g_iniDirtySave = true;
            }
        }

        bool EnsureFactories()
        {
            if (!g_factory && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_factory))) return false;
            if (!g_dw && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&g_dw)))) return false;
            if (!g_wic)
            {
                static constexpr CLSID kWic = { 0xcacaf262, 0x9370, 0x4615, { 0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a } };
                CoCreateInstance(kWic, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), reinterpret_cast<void**>(&g_wic));
            }

            if (!g_fmtTitle)
            {
                const wchar_t* fam = L"Segoe UI";
                IDWriteFontCollection* col = nullptr;
                if (SUCCEEDED(g_dw->GetSystemFontCollection(&col, FALSE)))
                {
                    UINT32 idx = 0; BOOL exists = FALSE;
                    col->FindFamilyName(L"Segoe UI Variable Display", &idx, &exists);
                    if (exists) fam = L"Segoe UI Variable Display";
                    col->Release();
                }
                g_dw->CreateTextFormat(fam, nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 20.f, L"tr-TR", &g_fmtTitle);
                g_dw->CreateTextFormat(fam, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.f, L"tr-TR", &g_fmtSub);
                g_dw->CreateTextFormat(fam, nullptr, DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.f, L"tr-TR", &g_fmtBody);
                g_dw->CreateTextFormat(fam, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.5f, L"tr-TR", &g_fmtSmall);
                g_dw->CreateTextFormat(fam, nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 9.5f, L"tr-TR", &g_fmtBadge);

                // Tek satır metinlerde asla dikey kırılma olmasın: sığmayan kısım "..." ile kesilsin
                DWRITE_TRIMMING trim = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
                if (g_fmtBody)
                {
                    g_dw->CreateEllipsisTrimmingSign(g_fmtBody, &g_trimSign);
                    g_fmtBody->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                    g_fmtBody->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                    if (g_trimSign) g_fmtBody->SetTrimming(&trim, g_trimSign);
                }
                for (IDWriteTextFormat* f : { g_fmtTitle, g_fmtSub, g_fmtSmall })
                {
                    if (!f) continue;
                    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                    if (g_trimSign) f->SetTrimming(&trim, g_trimSign);
                }
                if (g_fmtSmall) g_fmtSmall->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                if (g_fmtSub) g_fmtSub->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                if (g_fmtBadge)
                {
                    g_fmtBadge->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                    g_fmtBadge->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                    g_fmtBadge->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                }
            }
            return g_fmtTitle && g_fmtBody && g_fmtSmall;
        }

        void ClearThumbs()
        {
            for (auto& kv : g_thumbs) SafeRelease(kv.second);
            g_thumbs.clear();
        }

        void ReleaseTarget()
        {
            ClearThumbs();
            SafeRelease(g_br);
            SafeRelease(g_rt);
        }

        ID2D1Bitmap* LoadThumbFor(ID2D1RenderTarget* rt, const wchar_t* sceneId)
        {
            if (!rt || !g_wic || !sceneId || !sceneId[0]) return nullptr;
            auto it = g_thumbs.find(sceneId);
            if (it != g_thumbs.end()) return it->second;

            std::wstring path = ThumbPathFor(sceneId);
            if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
                return nullptr;

            static constexpr GUID kPBGRA = { 0x6fddc324, 0x4e03, 0x4bfe, { 0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x10 } };
            IWICBitmapDecoder* dec = nullptr;
            IWICBitmapFrameDecode* frame = nullptr;
            IWICFormatConverter* conv = nullptr;
            ID2D1Bitmap* bmp = nullptr;

            if (SUCCEEDED(g_wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &dec)) &&
                SUCCEEDED(dec->GetFrame(0, &frame)) &&
                SUCCEEDED(g_wic->CreateFormatConverter(&conv)) &&
                SUCCEEDED(conv->Initialize(frame, kPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
            {
                rt->CreateBitmapFromWicBitmap(conv, nullptr, &bmp);
            }
            SafeRelease(conv);
            SafeRelease(frame);
            SafeRelease(dec);

            if (bmp) g_thumbs[sceneId] = bmp;
            return bmp;
        }

        void DrawButton(ID2D1RenderTarget* rt, ID2D1SolidColorBrush* br, const D2D1_RECT_F& r,
                        const wchar_t* text, int id, bool active = false, bool warn = false)
        {
            bool hov = (g_hoverType == HIT_BTN && g_hoverId == id);
            D2D1_COLOR_F bg = warn ? (hov ? D2D1::ColorF(0.28f, 0.19f, 0.06f, 1.f) : D2D1::ColorF(0.20f, 0.14f, 0.05f, 1.f))
                            : (active ? (hov ? D2D1::ColorF(0.08f, 0.28f, 0.34f, 1.f) : D2D1::ColorF(0.06f, 0.22f, 0.28f, 1.f))
                                      : (hov ? kColBtnHov : kColBtn));
            D2D1_COLOR_F bd = warn ? kColPause : (active ? kColAccent : (hov ? D2D1::ColorF(0.28f, 0.35f, 0.49f, 1.f) : kColBorder));

            br->SetColor(bg);
            rt->FillRoundedRectangle(D2D1::RoundedRect(r, 7.f, 7.f), br);
            br->SetColor(bd);
            rt->DrawRoundedRectangle(D2D1::RoundedRect(r, 7.f, 7.f), br, 1.0f);

            br->SetColor(warn ? kColPause : (active ? kColAccent : kColText));
            if (g_fmtSmall)
            {
                g_fmtSmall->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                rt->DrawText(text, static_cast<UINT32>(wcslen(text)), g_fmtSmall, r, br);
                g_fmtSmall->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            }
            g_hits.push_back({ HIT_BTN, id, r });
        }

        void DrawToggleRow(ID2D1RenderTarget* rt, ID2D1SolidColorBrush* br, const D2D1_RECT_F& row,
                           const wchar_t* label, bool on, HitType hitType, int id)
        {
            bool hov = (g_hoverType == hitType && g_hoverId == id);
            if (hov)
            {
                br->SetColor(kColCardHov);
                rt->FillRoundedRectangle(D2D1::RoundedRect(row, 6.f, 6.f), br);
            }
            br->SetColor(kColText);
            D2D1_RECT_F tr = D2D1::RectF(row.left + 8.f, row.top, row.right - 48.f, row.bottom);
            rt->DrawText(label, static_cast<UINT32>(wcslen(label)), g_fmtSmall, tr, br);

            float pw = 34.f, ph = 18.f;
            float px = row.right - pw - 8.f;
            float py = (row.top + row.bottom - ph) * 0.5f;
            D2D1_RECT_F pill = D2D1::RectF(px, py, px + pw, py + ph);
            br->SetColor(on ? kColAccent : kColBorder);
            rt->FillRoundedRectangle(D2D1::RoundedRect(pill, ph * 0.5f, ph * 0.5f), br);

            float cx = on ? (pill.right - ph * 0.5f) : (pill.left + ph * 0.5f);
            br->SetColor(on ? kColBg : kColText);
            rt->FillEllipse(D2D1::Ellipse(Point2F(cx, py + ph * 0.5f), 6.2f, 6.2f), br);

            g_hits.push_back({ hitType, id, row });
        }

        void Render(ID2D1RenderTarget* rt, ID2D1SolidColorBrush* br, float W, float H)
        {
            if (W < 64.f || H < 64.f) return;
            g_hits.clear();
            LoadActiveIniControls(false);

            rt->BeginDraw();
            rt->Clear(kColBg);

            // ── Üst Başlık Çubuğu ──
            constexpr float kHeaderH = 68.f;
            float kPanelW = (W < 820.f) ? 268.f : 308.f;
            br->SetColor(kColPanel);
            rt->FillRectangle(D2D1::RectF(0, 0, W, kHeaderH), br);
            br->SetColor(kColBorder);
            rt->DrawLine(Point2F(0, kHeaderH), Point2F(W, kHeaderH), br, 1.0f);

            // Küçük neon logo simgesi
            br->SetColor(kColAccent);
            rt->DrawLine(Point2F(24, 38), Point2F(36, 20), br, 1.8f);
            rt->DrawLine(Point2F(36, 20), Point2F(46, 32), br, 1.8f);
            rt->DrawLine(Point2F(24, 38), Point2F(46, 32), br, 1.8f);
            br->SetColor(kColAccent2);
            rt->FillEllipse(D2D1::Ellipse(Point2F(24, 38), 3.6f, 3.6f), br);
            rt->FillEllipse(D2D1::Ellipse(Point2F(36, 20), 3.6f, 3.6f), br);
            rt->FillEllipse(D2D1::Ellipse(Point2F(46, 32), 3.6f, 3.6f), br);
            br->SetColor(D2D1::ColorF(0.82f, 0.98f, 1.f, 1.f));
            rt->FillEllipse(D2D1::Ellipse(Point2F(35, 31), 2.8f, 2.8f), br);

            int sceneCount = g_cbs.getSceneCount ? g_cbs.getSceneCount() : 0;
            int activeIdx = g_cbs.getActiveIndex ? g_cbs.getActiveIndex() : 0;
            bool paused = g_cbs.getPaused && g_cbs.getPaused();

            bool compactHeader = (W < 760.f);
            float btnW1 = compactHeader ? 84.f : 104.f;
            float btnW2 = compactHeader ? 74.f : 108.f;
            float btnW3 = compactHeader ? 78.f : 118.f;
            float bx = W - 18.f;
            DrawButton(rt, br, D2D1::RectF(bx - btnW1, 19.f, bx, 49.f), paused ? L"Devam Et" : L"Duraklat", BTN_PAUSE, false, paused);
            bx -= btnW1 + 10.f;
            DrawButton(rt, br, D2D1::RectF(bx - btnW2, 19.f, bx, 49.f), compactHeader ? L"Yenile" : L"Sahneleri Yenile", BTN_REFRESH);
            bx -= btnW2 + 10.f;
            DrawButton(rt, br, D2D1::RectF(bx - btnW3, 19.f, bx, 49.f), compactHeader ? L"Klasör" : L"Sahneler Klasörü", BTN_FOLDER);
            float titleMaxX = fmaxf(120.f, bx - btnW3 - 14.f);

            br->SetColor(kColText);
            rt->DrawText(L"AetherMesh", 10, g_fmtTitle, D2D1::RectF(60, 14, titleMaxX, 41), br);
            wchar_t sub[128];
            swprintf(sub, 128, L"%d sahne eklentisi yüklü  ·  %ls", sceneCount, paused ? L"Duraklatıldı" : L"Aktif");
            br->SetColor(kColMuted);
            rt->DrawText(sub, static_cast<UINT32>(wcslen(sub)), g_fmtSub, D2D1::RectF(60, 41, titleMaxX, 59), br);

            // ── Sol Ana Alan: Kaydırılabilir Sahne Galerisi ──
            float gridRight = W - kPanelW;
            D2D1_RECT_F gridClip = D2D1::RectF(0, kHeaderH, gridRight, H);
            rt->PushAxisAlignedClip(gridClip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

            float pad = 18.f, gap = 14.f;
            float availW = fmaxf(160.f, gridRight - pad * 2.f);
            int cols = (availW >= 610.f) ? 3 : ((availW >= 340.f) ? 2 : 1);
            float cardW = (availW - gap * (cols - 1)) / cols;
            float thumbH = cardW * (9.f / 16.f);
            float cardH = thumbH + 40.f;

            int rows = (sceneCount + cols - 1) / cols;
            float contentH = pad * 2.f + rows * cardH + (rows > 0 ? (rows - 1) * gap : 0.f);
            g_maxScrollY = fmaxf(0.f, contentH - (H - kHeaderH));
            g_scrollY = Clampf(g_scrollY, 0.f, g_maxScrollY);

            for (int i = 0; i < sceneCount; i++)
            {
                int r = i / cols, c = i % cols;
                float cx = pad + c * (cardW + gap);
                float cy = kHeaderH + pad + r * (cardH + gap) - g_scrollY;
                if (cy + cardH < kHeaderH - 20.f || cy > H + 20.f) continue;

                D2D1_RECT_F card = D2D1::RectF(cx, cy, cx + cardW, cy + cardH);
                bool isAct = (i == activeIdx);
                bool isHov = (g_hoverType == HIT_CARD && g_hoverId == i);

                br->SetColor(isHov ? kColCardHov : kColCard);
                rt->FillRoundedRectangle(D2D1::RoundedRect(card, 10.f, 10.f), br);

                // Önizleme görseli
                D2D1_RECT_F tr = D2D1::RectF(cx + 6.f, cy + 6.f, cx + cardW - 6.f, cy + 6.f + thumbH - 4.f);
                const wchar_t* sid = g_cbs.getSceneId ? g_cbs.getSceneId(i) : L"";
                ID2D1Bitmap* thumb = LoadThumbFor(rt, sid);
                if (thumb)
                {
                    rt->DrawBitmap(thumb, tr, 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                }
                else
                {
                    br->SetColor(D2D1::ColorF(0.06f, 0.08f, 0.14f, 1.f));
                    rt->FillRoundedRectangle(D2D1::RoundedRect(tr, 6.f, 6.f), br);
                    br->SetColor(kColMuted);
                    if (g_fmtSmall)
                    {
                        g_fmtSmall->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                        rt->DrawText(L"Önizleme hazırlanıyor...", 24, g_fmtSmall, tr, br);
                        g_fmtSmall->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                    }
                }

                // Sahne adı (tek satır, aktif rozeti varsa sağdan boşluk bırak)
                const wchar_t* sname = g_cbs.getSceneName ? g_cbs.getSceneName(i) : L"";
                float labelRight = isAct ? (cx + cardW - 60.f) : (cx + cardW - 12.f);
                br->SetColor(isAct ? kColAccent : kColText);
                rt->DrawText(sname, static_cast<UINT32>(wcslen(sname)), g_fmtBody,
                             D2D1::RectF(cx + 12.f, cy + thumbH + 6.f, fmaxf(cx + 30.f, labelRight), cy + cardH - 4.f), br);

                // Aktif rozeti
                if (isAct)
                {
                    D2D1_RECT_F bgR = D2D1::RectF(cx + cardW - 54.f, cy + thumbH + 13.f, cx + cardW - 10.f, cy + thumbH + 31.f);
                    br->SetColor(D2D1::ColorF(0.133f, 0.827f, 0.933f, 0.18f));
                    rt->FillRoundedRectangle(D2D1::RoundedRect(bgR, 5.f, 5.f), br);
                    br->SetColor(kColAccent);
                    rt->DrawText(L"AKTİF", 5, g_fmtBadge, bgR, br);
                }

                br->SetColor(isAct ? kColAccent : (isHov ? D2D1::ColorF(0.30f, 0.38f, 0.54f, 1.f) : kColBorder));
                rt->DrawRoundedRectangle(D2D1::RoundedRect(card, 10.f, 10.f), br, isAct ? 2.0f : 1.0f);

                g_hits.push_back({ HIT_CARD, i, card });
            }

            // İnce kaydırma çubuğu
            if (g_maxScrollY > 1.f)
            {
                float viewH = H - kHeaderH;
                float barH = fmaxf(36.f, viewH * (viewH / contentH));
                float barY = kHeaderH + (viewH - barH) * (g_scrollY / g_maxScrollY);
                br->SetColor(D2D1::ColorF(1.f, 1.f, 1.f, 0.16f));
                rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(gridRight - 7.f, barY + 4.f, gridRight - 3.f, barY + barH - 4.f), 2.f, 2.f), br);
            }
            rt->PopAxisAlignedClip();

            // ── Sağ Panel: Canlı Sahne Ayarları & Genel Ayarlar ──
            br->SetColor(kColPanel);
            rt->FillRectangle(D2D1::RectF(gridRight, kHeaderH, W, H), br);
            br->SetColor(kColBorder);
            rt->DrawLine(Point2F(gridRight, kHeaderH), Point2F(gridRight, H), br, 1.0f);

            float px = gridRight + 18.f;
            float pw = kPanelW - 36.f;
            float py = kHeaderH + 18.f;

            // Alt sabit genel ayarlar bölümü (140 px)
            constexpr float kGenH = 140.f;
            float controlsTop = py + 50.f;
            float controlsBot = fmaxf(controlsTop + 20.f, H - kGenH - 6.f);

            const wchar_t* curName = (g_cbs.getSceneName && activeIdx >= 0 && activeIdx < sceneCount)
                ? g_cbs.getSceneName(activeIdx) : L"Sahne";
            br->SetColor(kColMuted);
            rt->DrawText(L"SEÇİLİ SAHNE AYARLARI", 21, g_fmtBadge, D2D1::RectF(px, py, px + pw, py + 16.f), br);
            br->SetColor(kColAccent);
            rt->DrawText(curName, static_cast<UINT32>(wcslen(curName)), g_fmtTitle, D2D1::RectF(px, py + 16.f, px + pw, py + 44.f), br);

            br->SetColor(kColBorder);
            rt->DrawLine(Point2F(px, controlsTop - 4.f), Point2F(px + pw, controlsTop - 4.f), br, 1.0f);

            // Canlı INI kontrolleri (kaydırılabilir)
            rt->PushAxisAlignedClip(D2D1::RectF(gridRight + 1.f, controlsTop, W, controlsBot), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            float ctrlTotalH = 0.f;
            for (const auto& c : g_controls)
                ctrlTotalH += (c.kind == CTRL_SLIDER) ? 46.f : 32.f;
            ctrlTotalH += 44.f;
            g_maxPanelScrollY = fmaxf(0.f, ctrlTotalH - (controlsBot - controlsTop));
            g_panelScrollY = Clampf(g_panelScrollY, 0.f, g_maxPanelScrollY);

            float cy = controlsTop + 6.f - g_panelScrollY;
            for (size_t i = 0; i < g_controls.size(); i++)
            {
                auto& c = g_controls[i];
                if (c.kind == CTRL_SLIDER)
                {
                    c.rowRect = D2D1::RectF(px, cy, px + pw, cy + 40.f);
                    wchar_t vbuf[32];
                    if (c.maxV >= 20.f) swprintf(vbuf, 32, L"%.0f", c.floatVal);
                    else swprintf(vbuf, 32, L"%.2f", c.floatVal);

                    br->SetColor(kColText);
                    rt->DrawText(c.label.c_str(), static_cast<UINT32>(c.label.size()), g_fmtSmall,
                                 D2D1::RectF(px, cy, px + pw - 50.f, cy + 18.f), br);
                    br->SetColor(kColAccent);
                    g_fmtSmall->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                    rt->DrawText(vbuf, static_cast<UINT32>(wcslen(vbuf)), g_fmtSmall,
                                 D2D1::RectF(px + pw - 60.f, cy, px + pw, cy + 18.f), br);
                    g_fmtSmall->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);

                    float trackY = cy + 28.f;
                    D2D1_RECT_F trk = D2D1::RectF(px + 2.f, trackY - 2.5f, px + pw - 2.f, trackY + 2.5f);
                    c.rect = D2D1::RectF(px, cy + 16.f, px + pw, cy + 40.f);

                    br->SetColor(kColBorder);
                    rt->FillRoundedRectangle(D2D1::RoundedRect(trk, 2.5f, 2.5f), br);

                    float u = Clampf((c.floatVal - c.minV) / fmaxf(0.001f, c.maxV - c.minV), 0.f, 1.f);
                    float kx = trk.left + (trk.right - trk.left) * u;
                    br->SetColor(kColAccent);
                    rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(trk.left, trk.top, kx, trk.bottom), 2.5f, 2.5f), br);
                    br->SetColor((g_dragSliderIdx == static_cast<int>(i)) ? D2D1::ColorF(1, 1, 1, 1) : kColAccent);
                    rt->FillEllipse(D2D1::Ellipse(Point2F(kx, trackY), 6.2f, 6.2f), br);
                    if (cy + 40.f >= controlsTop && cy <= controlsBot)
                        g_hits.push_back({ HIT_SLIDER, static_cast<int>(i), c.rect });
                    cy += 46.f;
                }
                else if (c.kind == CTRL_COLOR)
                {
                    c.rowRect = D2D1::RectF(px, cy, px + pw, cy + 28.f);
                    bool hov = (g_hoverType == HIT_COLOR && g_hoverId == static_cast<int>(i));
                    if (hov) { br->SetColor(kColCardHov); rt->FillRoundedRectangle(D2D1::RoundedRect(c.rowRect, 6.f, 6.f), br); }

                    br->SetColor(kColText);
                    rt->DrawText(c.label.c_str(), static_cast<UINT32>(c.label.size()), g_fmtSmall,
                                 D2D1::RectF(px + 6.f, cy, px + pw - 96.f, cy + 28.f), br);

                    wchar_t hbuf[16];
                    swprintf(hbuf, 16, L"#%06X", c.hexVal & 0xFFFFFFu);
                    br->SetColor(kColMuted);
                    g_fmtSmall->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                    rt->DrawText(hbuf, static_cast<UINT32>(wcslen(hbuf)), g_fmtSmall,
                                 D2D1::RectF(px + pw - 98.f, cy, px + pw - 36.f, cy + 28.f), br);
                    g_fmtSmall->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);

                    D2D1_RECT_F sw = D2D1::RectF(px + pw - 28.f, cy + 5.f, px + pw - 6.f, cy + 23.f);
                    c.rect = c.rowRect;
                    br->SetColor(D2D1::ColorF(((c.hexVal >> 16) & 255) / 255.f,
                                              ((c.hexVal >> 8) & 255) / 255.f,
                                              (c.hexVal & 255) / 255.f, 1.f));
                    rt->FillRoundedRectangle(D2D1::RoundedRect(sw, 4.f, 4.f), br);
                    br->SetColor(D2D1::ColorF(1, 1, 1, 0.35f));
                    rt->DrawRoundedRectangle(D2D1::RoundedRect(sw, 4.f, 4.f), br, 1.0f);
                    if (cy + 28.f >= controlsTop && cy <= controlsBot)
                        g_hits.push_back({ HIT_COLOR, static_cast<int>(i), c.rowRect });
                    cy += 32.f;
                }
                else
                {
                    c.rowRect = D2D1::RectF(px, cy, px + pw, cy + 28.f);
                    if (cy + 28.f >= controlsTop && cy <= controlsBot)
                        DrawToggleRow(rt, br, c.rowRect, c.label.c_str(), c.boolVal, HIT_BOOL, static_cast<int>(i));
                    cy += 32.f;
                }
            }

            if (g_controls.empty())
            {
                br->SetColor(kColMuted);
                rt->DrawText(L"Bu sahne için ayar dosyası bulunamadı.", 38, g_fmtSmall,
                             D2D1::RectF(px, cy + 8.f, px + pw, cy + 36.f), br);
            }
            else if (cy + 34.f >= controlsTop && cy <= controlsBot)
            {
                DrawButton(rt, br, D2D1::RectF(px, cy + 6.f, px + pw, cy + 34.f), L"Ayar Dosyasını (.ini) Aç", BTN_EDIT_INI);
            }

            // Sağ panel için ince kaydırma çubuğu
            if (g_maxPanelScrollY > 1.f)
            {
                float pvH = controlsBot - controlsTop;
                float barH = fmaxf(28.f, pvH * (pvH / ctrlTotalH));
                float barY = controlsTop + (pvH - barH) * (g_panelScrollY / g_maxPanelScrollY);
                br->SetColor(D2D1::ColorF(1.f, 1.f, 1.f, 0.16f));
                rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(W - 6.f, barY + 2.f, W - 2.f, barY + barH - 2.f), 2.f, 2.f), br);
            }
            rt->PopAxisAlignedClip();

            // Alt Genel Ayarlar
            float gy = H - kGenH;
            br->SetColor(kColBorder);
            rt->DrawLine(Point2F(px, gy), Point2F(px + pw, gy), br, 1.0f);
            br->SetColor(kColMuted);
            rt->DrawText(L"GENEL AYARLAR", 13, g_fmtBadge, D2D1::RectF(px, gy + 10.f, px + pw, gy + 26.f), br);

            bool startup = g_cbs.getStartup && g_cbs.getStartup();
            bool cycle = g_cbs.getCycle && g_cbs.getCycle();
            DrawToggleRow(rt, br, D2D1::RectF(px - 6.f, gy + 30.f, px + pw + 6.f, gy + 60.f), L"Windows ile başlat", startup, HIT_BTN, BTN_STARTUP);
            DrawToggleRow(rt, br, D2D1::RectF(px - 6.f, gy + 64.f, px + pw + 6.f, gy + 94.f), L"30 dk'da bir değiştir", cycle, HIT_BTN, BTN_CYCLE);
            DrawButton(rt, br, D2D1::RectF(px, gy + 104.f, px + pw, gy + 134.f), L"Önizlemeleri Yenile", BTN_REBUILD_THUMBS);

            HRESULT hr = rt->EndDraw();
            if (hr == static_cast<HRESULT>(D2DERR_RECREATE_TARGET))
                ReleaseTarget();
        }

        void UpdateSliderAt(int idx, float mx)
        {
            if (idx < 0 || idx >= static_cast<int>(g_controls.size())) return;
            auto& c = g_controls[static_cast<size_t>(idx)];
            if (c.kind != CTRL_SLIDER) return;
            float w = fmaxf(1.f, c.rect.right - c.rect.left - 4.f);
            float u = Clampf((mx - (c.rect.left + 2.f)) / w, 0.f, 1.f);
            c.floatVal = c.minV + u * (c.maxV - c.minV);
            CommitIniControl(c, false);
            if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
        }

        void PickColorFor(int idx)
        {
            if (idx < 0 || idx >= static_cast<int>(g_controls.size())) return;
            auto& c = g_controls[static_cast<size_t>(idx)];
            if (c.kind != CTRL_COLOR) return;

            static COLORREF customCols[16] = {};
            CHOOSECOLORW cc = {};
            cc.lStructSize = sizeof(cc);
            cc.hwndOwner = g_hwnd;
            cc.lpCustColors = customCols;
            cc.Flags = CC_FULLOPEN | CC_RGBINIT;
            DWORD r = (c.hexVal >> 16) & 255u;
            DWORD g = (c.hexVal >> 8) & 255u;
            DWORD b = c.hexVal & 255u;
            cc.rgbResult = RGB(r, g, b);
            if (ChooseColorW(&cc))
            {
                c.hexVal = (static_cast<uint32_t>(GetRValue(cc.rgbResult)) << 16) |
                           (static_cast<uint32_t>(GetGValue(cc.rgbResult)) << 8) |
                           static_cast<uint32_t>(GetBValue(cc.rgbResult));
                CommitIniControl(c, true);
                if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
            }
        }

        void HandleClick(float mx, float my)
        {
            for (auto it = g_hits.rbegin(); it != g_hits.rend(); ++it)
            {
                if (mx < it->rect.left || mx > it->rect.right || my < it->rect.top || my > it->rect.bottom) continue;
                switch (it->type)
                {
                case HIT_CARD:
                    if (g_cbs.selectScene) g_cbs.selectScene(it->id);
                    LoadActiveIniControls(true);
                    g_panelScrollY = 0.f;
                    break;
                case HIT_SLIDER:
                    g_dragSliderIdx = it->id;
                    SetCapture(g_hwnd);
                    UpdateSliderAt(it->id, mx);
                    return;
                case HIT_COLOR:
                    PickColorFor(it->id);
                    return;
                case HIT_BOOL:
                    if (it->id >= 0 && it->id < static_cast<int>(g_controls.size()))
                    {
                        g_controls[static_cast<size_t>(it->id)].boolVal = !g_controls[static_cast<size_t>(it->id)].boolVal;
                        CommitIniControl(g_controls[static_cast<size_t>(it->id)], true);
                    }
                    break;
                case HIT_BTN:
                    switch (it->id)
                    {
                    case BTN_FOLDER: if (g_cbs.openScenesDir) g_cbs.openScenesDir(); break;
                    case BTN_REFRESH:
                        if (g_cbs.reloadScenes) g_cbs.reloadScenes();
                        LoadActiveIniControls(true);
                        if (g_cbs.ensureThumbnails) g_cbs.ensureThumbnails(false);
                        break;
                    case BTN_PAUSE: if (g_cbs.togglePause) g_cbs.togglePause(); break;
                    case BTN_STARTUP: if (g_cbs.toggleStartup) g_cbs.toggleStartup(); break;
                    case BTN_CYCLE: if (g_cbs.toggleCycle) g_cbs.toggleCycle(); break;
                    case BTN_EDIT_INI:
                        if (!g_activeIni.Path().empty())
                            ShellExecuteW(nullptr, L"open", g_activeIni.Path().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                        break;
                    case BTN_REBUILD_THUMBS:
                        ClearThumbs();
                        if (g_cbs.ensureThumbnails) g_cbs.ensureThumbnails(true);
                        break;
                    }
                    break;
                default: break;
                }
                if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
                return;
            }
        }

        void UpdateHover(float mx, float my)
        {
            HitType nt = HIT_NONE;
            int nid = -1;
            for (auto it = g_hits.rbegin(); it != g_hits.rend(); ++it)
            {
                if (mx >= it->rect.left && mx <= it->rect.right && my >= it->rect.top && my <= it->rect.bottom)
                {
                    nt = it->type; nid = it->id; break;
                }
            }
            if (nt != g_hoverType || nid != g_hoverId)
            {
                g_hoverType = nt; g_hoverId = nid;
                SetCursor(LoadCursorW(nullptr, nt == HIT_NONE ? IDC_ARROW : IDC_HAND));
                if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
            }
        }

        bool EnsureWindowTarget()
        {
            if (g_rt) return true;
            if (!g_hwnd || !EnsureFactories()) return false;

            RECT rc; GetClientRect(g_hwnd, &rc);
            UINT w = static_cast<UINT>(std::max<LONG>(1, rc.right - rc.left));
            UINT h = static_cast<UINT>(std::max<LONG>(1, rc.bottom - rc.top));
            UINT dpi = Platform::GetWindowDpi(g_hwnd);
            if (!dpi) dpi = 96;
            g_dpiScale = dpi / 96.f;
            g_winW = w / g_dpiScale;
            g_winH = h / g_dpiScale;

            D2D1_RENDER_TARGET_PROPERTIES rp = D2D1::RenderTargetProperties(
                D2D1_RENDER_TARGET_TYPE_DEFAULT,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
                static_cast<float>(dpi), static_cast<float>(dpi));
            D2D1_HWND_RENDER_TARGET_PROPERTIES hp = D2D1::HwndRenderTargetProperties(g_hwnd, D2D1::SizeU(w, h));
            if (FAILED(g_factory->CreateHwndRenderTarget(rp, hp, &g_rt))) return false;
            g_rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
            g_rt->CreateSolidColorBrush(kColText, &g_br);
            return g_br != nullptr;
        }

        LRESULT CALLBACK GuiProc(HWND h, UINT m, WPARAM w, LPARAM l)
        {
            switch (m)
            {
            case WM_ERASEBKGND: return 1;
            case WM_PAINT:
            {
                PAINTSTRUCT ps;
                BeginPaint(h, &ps);
                if (EnsureWindowTarget()) Render(g_rt, g_br, g_winW, g_winH);
                EndPaint(h, &ps);
                return 0;
            }
            case WM_SIZE:
                if (w == SIZE_MINIMIZED) return 0;
                if (g_rt)
                {
                    UINT cw = LOWORD(l), ch = HIWORD(l);
                    if (cw > 0 && ch > 0)
                    {
                        g_rt->Resize(D2D1::SizeU(cw, ch));
                        g_winW = cw / g_dpiScale;
                        g_winH = ch / g_dpiScale;
                    }
                }
                InvalidateRect(h, nullptr, FALSE);
                return 0;
            case WM_DPICHANGED:
            {
                ReleaseTarget();
                const RECT* r = reinterpret_cast<const RECT*>(l);
                SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
                InvalidateRect(h, nullptr, FALSE);
                return 0;
            }
            case WM_MOUSEMOVE:
            {
                float mx = static_cast<short>(LOWORD(l)) / g_dpiScale;
                float my = static_cast<short>(HIWORD(l)) / g_dpiScale;
                if (g_dragSliderIdx >= 0) UpdateSliderAt(g_dragSliderIdx, mx);
                else UpdateHover(mx, my);
                return 0;
            }
            case WM_LBUTTONDOWN:
            {
                float mx = static_cast<short>(LOWORD(l)) / g_dpiScale;
                float my = static_cast<short>(HIWORD(l)) / g_dpiScale;
                HandleClick(mx, my);
                return 0;
            }
            case WM_LBUTTONUP:
                if (g_dragSliderIdx >= 0)
                {
                    int idx = g_dragSliderIdx;
                    g_dragSliderIdx = -1;
                    ReleaseCapture();
                    if (g_iniDirtySave && idx >= 0 && idx < static_cast<int>(g_controls.size()))
                        CommitIniControl(g_controls[static_cast<size_t>(idx)], true);
                }
                return 0;
            case WM_MOUSEWHEEL:
            {
                POINT pt = { static_cast<short>(LOWORD(l)), static_cast<short>(HIWORD(l)) };
                ScreenToClient(h, &pt);
                float mx = pt.x / g_dpiScale;
                float kPanelW = (g_winW < 820.f) ? 268.f : 308.f;
                float delta = static_cast<short>(HIWORD(w)) / 120.f * -48.f;
                if (mx >= g_winW - kPanelW) g_panelScrollY = Clampf(g_panelScrollY + delta, 0.f, g_maxPanelScrollY);
                else g_scrollY = Clampf(g_scrollY + delta, 0.f, g_maxScrollY);
                InvalidateRect(h, nullptr, FALSE);
                return 0;
            }
            case WM_TIMER:
                if (w == kTimerThumb)
                {
                    // Eksik küçük resimleri hazırlandıkça otomatik yakala
                    bool missing = false;
                    int cnt = g_cbs.getSceneCount ? g_cbs.getSceneCount() : 0;
                    for (int i = 0; i < cnt; i++)
                    {
                        const wchar_t* sid = g_cbs.getSceneId(i);
                        if (g_thumbs.find(sid) == g_thumbs.end() &&
                            GetFileAttributesW(ThumbPathFor(sid).c_str()) != INVALID_FILE_ATTRIBUTES)
                        {
                            InvalidateRect(h, nullptr, FALSE);
                        }
                        else if (g_thumbs.find(sid) == g_thumbs.end()) missing = true;
                    }
                    if (!missing) KillTimer(h, kTimerThumb);
                }
                return 0;
            case WM_GETMINMAXINFO:
            {
                auto* mmi = reinterpret_cast<MINMAXINFO*>(l);
                float s = (g_dpiScale > 0.5f) ? g_dpiScale : 1.f;
                if (h)
                {
                    UINT d = Platform::GetWindowDpi(h);
                    if (d) s = d / 96.f;
                }
                mmi->ptMinTrackSize.x = static_cast<LONG>(860.f * s);
                mmi->ptMinTrackSize.y = static_cast<LONG>(560.f * s);
                return 0;
            }
            case WM_DESTROY:
                KillTimer(h, kTimerThumb);
                ReleaseTarget();
                g_hwnd = nullptr;
                g_hoverType = HIT_NONE;
                g_hoverId = -1;
                g_dragSliderIdx = -1;
                return 0;
            }
            return DefWindowProcW(h, m, w, l);
        }
    }

    std::wstring ThumbDir()
    {
        if (!g_thumbDirCache.empty()) return g_thumbDirCache;
        wchar_t base[MAX_PATH] = {};
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, base)))
        {
            std::wstring d = std::wstring(base) + L"\\AetherMesh";
            CreateDirectoryW(d.c_str(), nullptr);
            d += L"\\thumbs\\";
            CreateDirectoryW(d.c_str(), nullptr);
            g_thumbDirCache = d;
        }
        return g_thumbDirCache;
    }

    std::wstring ThumbPathFor(const wchar_t* sceneId)
    {
        if (!sceneId || !sceneId[0]) return L"";
        return ThumbDir() + sceneId + L".png";
    }

    void Init(HINSTANCE inst, const GuiCallbacks& cbs)
    {
        g_inst = inst;
        g_cbs = cbs;
        if (!g_iconBig) g_iconBig = Tray::LoadAppIcon(inst, 48);
        if (!g_iconSmall) g_iconSmall = Tray::LoadAppIcon(inst, 24);
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.hInstance = inst;
        wc.hIcon = g_iconBig;
        wc.hIconSm = g_iconSmall;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpfnWndProc = GuiProc;
        wc.lpszClassName = kWndClass;
        RegisterClassExW(&wc);
    }

    void Open()
    {
        if (g_hwnd && IsWindow(g_hwnd))
        {
            ShowWindow(g_hwnd, SW_RESTORE);
            SetForegroundWindow(g_hwnd);
            InvalidateRect(g_hwnd, nullptr, FALSE);
            return;
        }
        if (!EnsureFactories()) return;
        LoadActiveIniControls(true);

        // Çalışma alanını ve monitör DPI'sını doğru hesapla (200% HiDPI ekranda küçük açılma hatası düzeltildi!)
        HDC sdc = GetDC(nullptr);
        UINT dpi = static_cast<UINT>(GetDeviceCaps(sdc, LOGPIXELSX));
        ReleaseDC(nullptr, sdc);
        if (!dpi) dpi = 96;
        float sc = dpi / 96.f;

        RECT wa = {};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        int waW = wa.right - wa.left;
        int waH = wa.bottom - wa.top;

        int ww = static_cast<int>(1080.f * sc);
        int wh = static_cast<int>(720.f * sc);
        if (ww > static_cast<int>(waW * 0.92f)) ww = static_cast<int>(waW * 0.92f);
        if (wh > static_cast<int>(waH * 0.92f)) wh = static_cast<int>(waH * 0.92f);
        int wx = wa.left + (waW - ww) / 2;
        int wy = wa.top + (waH - wh) / 2;

        g_dpiScale = sc;
        g_hwnd = CreateWindowExW(
            0, kWndClass, L"AetherMesh — Galeri ve Ayarlar",
            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
            wx, wy, ww, wh, nullptr, nullptr, g_inst, nullptr);
        if (!g_hwnd) return;

        // Gerçek pencere DPI'sına göre boyutu ince ayarla (çoklu monitör uyumlu)
        UINT wd = Platform::GetWindowDpi(g_hwnd);
        if (wd && wd != dpi)
        {
            sc = wd / 96.f;
            g_dpiScale = sc;
            ww = std::min(static_cast<int>(waW * 0.92f), static_cast<int>(1080.f * sc));
            wh = std::min(static_cast<int>(waH * 0.92f), static_cast<int>(720.f * sc));
            SetWindowPos(g_hwnd, nullptr, wa.left + (waW - ww) / 2, wa.top + (waH - wh) / 2, ww, wh, SWP_NOZORDER);
        }

        // Başlık çubuğu & görev çubuğu simgesini doğrudan ata (aynı handle yeniden kullanılır, sızıntı yok)
        if (g_iconBig) SendMessageW(g_hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(g_iconBig));
        if (g_iconSmall) SendMessageW(g_hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(g_iconSmall));

        // Windows 11 koyu başlık çubuğu & yuvarlatılmış köşeler
        BOOL dark = TRUE;
        DwmSetWindowAttribute(g_hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));
        int corner = 2; /*DWMWCP_ROUND*/
        DwmSetWindowAttribute(g_hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &corner, sizeof(corner));

        if (g_cbs.ensureThumbnails) g_cbs.ensureThumbnails(false);
        SetTimer(g_hwnd, kTimerThumb, 500, nullptr);
        SetForegroundWindow(g_hwnd);
    }

    void Close()
    {
        if (g_hwnd && IsWindow(g_hwnd)) DestroyWindow(g_hwnd);
        g_hwnd = nullptr;
    }

    bool IsOpen()
    {
        return g_hwnd != nullptr && IsWindow(g_hwnd);
    }

    void NotifyChanged()
    {
        if (!IsOpen()) return;
        LoadActiveIniControls(true);
        InvalidateRect(g_hwnd, nullptr, FALSE);
    }

    void ReloadThumbnails()
    {
        ClearThumbs();
        if (IsOpen())
        {
            SetTimer(g_hwnd, kTimerThumb, 500, nullptr);
            InvalidateRect(g_hwnd, nullptr, FALSE);
        }
    }

    bool SnapshotPng(const wchar_t* path, int width, int height)
    {
        if (!EnsureFactories() || !g_wic || !path || !path[0]) return false;
        LoadActiveIniControls(true);

        static constexpr GUID kPBGRA = { 0x6fddc324, 0x4e03, 0x4bfe, { 0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x10 } };
        static constexpr GUID kPng   = { 0x1b7cfaf4, 0x713f, 0x473c, { 0xbb, 0xcd, 0x61, 0x37, 0x42, 0x5f, 0xae, 0xaf } };

        IWICBitmap* bmp = nullptr;
        ID2D1RenderTarget* rt = nullptr;
        ID2D1SolidColorBrush* br = nullptr;
        IWICStream* st = nullptr;
        IWICBitmapEncoder* enc = nullptr;
        IWICBitmapFrameEncode* fr = nullptr;
        bool ok = false;

        if (SUCCEEDED(g_wic->CreateBitmap(static_cast<UINT>(width), static_cast<UINT>(height), kPBGRA, WICBitmapCacheOnLoad, &bmp)) &&
            SUCCEEDED(g_factory->CreateWicBitmapRenderTarget(
                bmp,
                D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                             D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                                             96.f, 96.f),
                &rt)) &&
            SUCCEEDED(rt->CreateSolidColorBrush(kColText, &br)))
        {
            rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
            Render(rt, br, static_cast<float>(width), static_cast<float>(height));
            ClearThumbs();

            if (SUCCEEDED(g_wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(path, GENERIC_WRITE)) &&
                SUCCEEDED(g_wic->CreateEncoder(kPng, nullptr, &enc)) && SUCCEEDED(enc->Initialize(st, WICBitmapEncoderNoCache)) &&
                SUCCEEDED(enc->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) &&
                SUCCEEDED(fr->SetSize(static_cast<UINT>(width), static_cast<UINT>(height))))
            {
                WICPixelFormatGUID pf = kPBGRA;
                fr->SetPixelFormat(&pf);
                ok = SUCCEEDED(fr->WriteSource(bmp, nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(enc->Commit());
            }
        }

        SafeRelease(fr);
        SafeRelease(enc);
        SafeRelease(st);
        SafeRelease(br);
        SafeRelease(rt);
        SafeRelease(bmp);
        return ok;
    }
}
