// AetherMesh Eklentisi: Kuantum Matrix (Siber Veri Yağmuru)
// Tek başına scenes\quantum_matrix.dll olarak derlenir; ana programı yeniden derlemeye gerek yoktur.
// Performans ilkesi: Tüm karakterler 4 renk tonunda tek bir yüksek çözünürlüklü GPU atlasına
// bir kez çizilir; her karede DirectWrite yerine DrawBitmap ile ultra-hızlı basılır.
// Canlı ayar dosyası: scenes\quantum_matrix.ini

#include "sdk/aether_plugin_helpers.h"

#include <cmath>
#include <cwchar>
#include <string>
#include <vector>

using namespace AetherSdk;

namespace
{
    // Atlas renk satırları (her satır aynı glif dizisinin farklı renk tonudur)
    enum AtlasRow
    {
        ROW_HEAD = 0,   // Parlak beyaz-nane öncü glif
        ROW_BODY,       // Ana veri akışı rengi (varsayılan: zümrüt)
        ROW_DIM,        // Uzak katman / soğuk renk (varsayılan: camgöbeği-yeşil)
        ROW_ACCENT,     // Fare vurgusu / kuantum glitch (varsayılan: mor)
        ROW_COUNT
    };

    // Tek tek font desteği kontrol edilecek aday karakter havuzu
    const wchar_t kCandidateGlyphs[] =
        L"0123456789ABCDEF"
        L"アイウエオカキクケコサシスセソタチツテトナニヌネノハヒフヘホマミムメモヤユヨラリルレロワヲン"
        L"∑∆ΩΦΨΛΠΘΞ";

    constexpr int kMaxGlyphs = 48;

    inline uint32_t Hash2(int a, int b)
    {
        uint32_t x = static_cast<uint32_t>(a) * 0x9E3779B1u ^ static_cast<uint32_t>(b) * 0x85EBCA77u;
        x ^= x >> 16;
        x *= 0x7FEB352Du;
        x ^= x >> 15;
        x *= 0x846CA68Bu;
        x ^= x >> 16;
        return x;
    }

    struct Settings
    {
        float speed = 1.0f;
        float density = 1.0f;
        float glow = 1.0f;
        float glitch = 1.0f;
        float bassReact = 1.0f;
        float mouseReact = 1.0f;
        uint32_t colBgTop = 0x02060b;
        uint32_t colBgBot = 0x041114;
        uint32_t colHead = 0xe8fff8;
        uint32_t colBody = 0x22f09e;
        uint32_t colDim = 0x0fd1b2;
        uint32_t colAccent = 0xa86bff;
    };

    struct Column
    {
        float x;          // Temel X (DIP)
        float y;          // Öncü glifin Y konumu (DIP)
        float speed;      // DIP / sn
        float cell;       // Glif hücre boyutu (DIP)
        int len;          // Kuyruk uzunluğu (glif sayısı)
        int layer;        // 0: uzak, 1: orta, 2: yakın
        int seed;         // Rastgele glif tohumu
        float mutRate;    // Glif değişim hızı
        float alphaMul;   // Sütun parlaklık çarpanı
        double glitchEnd; // Aktif glitch bitiş zamanı
        float glitchOff;  // Glitch yatay kayma
        int gapWait;      // Tekrar başlama gecikmesi sayacı
    };

    struct QuantumMatrixInst
    {
        Settings cfg;

        // Bir kez kurulan arka plan dokusu (gradient + atmosferik parlama + ince tarama çizgileri)
        BakedLayer bgBaked;

        // Karakter atlası: kGlyphCount sütun x ROW_COUNT satır
        ID2D1Bitmap* atlas = nullptr;
        int glyphCount = 0;
        float cellPx = 32.f;      // Atlas hücresi (piksel)
        float glyphW = 32.f;      // DIP karşılığı
        float glyphH = 32.f;

        ID2D1RadialGradientBrush* headGlow = nullptr;
        ID2D1RadialGradientBrush* accentGlow = nullptr;
        ID2D1RadialGradientBrush* cursorGlow = nullptr;
        ID2D1LinearGradientBrush* scanBrush = nullptr;

        std::vector<Column> cols;
        double nextGlitch = 0.0;
        float scanY = -200.f;
        float scanActive = 0.f;
        double lastScan = -10.0;
        float builtW = 0.f, builtH = 0.f;
        Rng rng{ 0x9047A11u };

        void ReadSettings(const AetherHostApi* h, bool& layoutDirty, bool& colorDirty)
        {
            Settings next;
            next.speed = Clampf(h->GetFloat(h->configCtx, "speed", 1.0f), 0.1f, 4.0f);
            next.density = Clampf(h->GetFloat(h->configCtx, "density", 1.0f), 0.45f, 1.8f);
            next.glow = Clampf(h->GetFloat(h->configCtx, "glow", 1.0f), 0.0f, 2.0f);
            next.glitch = Clampf(h->GetFloat(h->configCtx, "glitch", 1.0f), 0.0f, 2.5f);
            next.bassReact = Clampf(h->GetFloat(h->configCtx, "bass_react", 1.0f), 0.0f, 3.0f);
            next.mouseReact = Clampf(h->GetFloat(h->configCtx, "mouse_react", 1.0f), 0.0f, 2.5f);

            next.colBgTop = h->GetHex(h->configCtx, "color_bg_top", 0x02060b);
            next.colBgBot = h->GetHex(h->configCtx, "color_bg_bot", 0x041114);
            next.colHead = h->GetHex(h->configCtx, "color_head", 0xe8fff8);
            next.colBody = h->GetHex(h->configCtx, "color_body", 0x22f09e);
            next.colDim = h->GetHex(h->configCtx, "color_dim", 0x0fd1b2);
            next.colAccent = h->GetHex(h->configCtx, "color_accent", 0xa86bff);

            layoutDirty = fabsf(next.density - cfg.density) > 0.01f;
            colorDirty = (next.colBgTop != cfg.colBgTop) || (next.colBgBot != cfg.colBgBot) ||
                         (next.colHead != cfg.colHead) || (next.colBody != cfg.colBody) ||
                         (next.colDim != cfg.colDim) || (next.colAccent != cfg.colAccent);
            cfg = next;
        }

        void ReleaseDevice()
        {
            bgBaked.Release();
            SafeRelease(atlas);
            SafeRelease(headGlow);
            SafeRelease(accentGlow);
            SafeRelease(cursorGlow);
            SafeRelease(scanBrush);
        }

        void ReleaseAll()
        {
            ReleaseDevice();
            cols.clear();
            builtW = builtH = 0.f;
        }

        // Yüklü font ailesi içinde gerçekten mevcut karakterleri seç (sıfır "□" kutusu!)
        std::wstring PickFontAndGlyphs(IDWriteFactory* dw, const wchar_t*& outFamily)
        {
            static const wchar_t* const kFonts[] = {
                L"MS Gothic",
                L"Yu Gothic UI",
                L"Meiryo UI",
                L"Consolas",
                L"Cascadia Mono",
                L"Segoe UI"
            };

            outFamily = L"Consolas";
            std::wstring chosen;

            IDWriteFontCollection* col = nullptr;
            if (FAILED(dw->GetSystemFontCollection(&col, FALSE)) || !col)
            {
                chosen = L"0123456789ABCDEF";
                return chosen;
            }

            IDWriteFont* bestFont = nullptr;
            for (const wchar_t* fam : kFonts)
            {
                UINT32 idx = 0;
                BOOL exists = FALSE;
                if (SUCCEEDED(col->FindFamilyName(fam, &idx, &exists)) && exists)
                {
                    IDWriteFontFamily* ff = nullptr;
                    if (SUCCEEDED(col->GetFontFamily(idx, &ff)))
                    {
                        IDWriteFont* f = nullptr;
                        if (SUCCEEDED(ff->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &f)))
                        {
                            // Katakana desteği var mı? ('ア' = 0x30A2)
                            BOOL hasKata = FALSE;
                            f->HasCharacter(0x30A2, &hasKata);
                            if (hasKata)
                            {
                                outFamily = fam;
                                bestFont = f;
                                ff->Release();
                                break;
                            }
                            if (!bestFont)
                            {
                                outFamily = fam;
                                bestFont = f;
                            }
                            else
                            {
                                f->Release();
                            }
                        }
                        ff->Release();
                    }
                }
            }

            if (bestFont)
            {
                for (const wchar_t* p = kCandidateGlyphs; *p && static_cast<int>(chosen.size()) < kMaxGlyphs; ++p)
                {
                    BOOL has = FALSE;
                    if (SUCCEEDED(bestFont->HasCharacter(static_cast<UINT32>(*p), &has)) && has)
                        chosen.push_back(*p);
                }
                bestFont->Release();
            }
            col->Release();

            if (chosen.empty()) chosen = L"0123456789ABCDEF";
            return chosen;
        }

        void BuildAtlas(const AetherHostApi* h)
        {
            SafeRelease(atlas);
            const wchar_t* fam = L"Consolas";
            std::wstring glyphs = PickFontAndGlyphs(h->dw, fam);
            glyphCount = static_cast<int>(glyphs.size());
            if (glyphCount <= 0) return;

            // Yüksek DPI ekranda bile keskin olması için 36 px hücrede oluştur
            cellPx = 36.f;
            glyphW = cellPx;
            glyphH = cellPx;
            UINT32 aw = static_cast<UINT32>(glyphCount * cellPx);
            UINT32 ah = static_cast<UINT32>(ROW_COUNT * cellPx);

            ID2D1BitmapRenderTarget* art = nullptr;
            HRESULT hr = h->rt->CreateCompatibleRenderTarget(
                D2D1::SizeF(static_cast<float>(aw), static_cast<float>(ah)),
                D2D1::SizeU(aw, ah),
                &art);
            if (FAILED(hr) || !art) return;

            IDWriteTextFormat* fmt = nullptr;
            h->dw->CreateTextFormat(fam, nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, cellPx * 0.72f, L"ja-JP", &fmt);
            if (!fmt)
            {
                art->Release();
                return;
            }
            fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

            ID2D1SolidColorBrush* br = nullptr;
            art->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &br);

            const AetherColor3 rowCols[ROW_COUNT] = {
                Hex(cfg.colHead),
                Hex(cfg.colBody),
                Hex(cfg.colDim),
                Hex(cfg.colAccent),
            };

            art->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
            art->BeginDraw();
            art->Clear(D2D1::ColorF(0, 0, 0, 0));

            if (br)
            {
                // Önce ROW_HEAD ve ROW_ACCENT için gerçek glif-şekilli neon hale (atlas içine fırınlanır: 0 ms/kare maliyet!)
                const float glowOffsets[8][2] = {
                    { -1.8f, 0.f }, { 1.8f, 0.f }, { 0.f, -1.8f }, { 0.f, 1.8f },
                    { -1.3f, -1.3f }, { 1.3f, -1.3f }, { -1.3f, 1.3f }, { 1.3f, 1.3f }
                };
                for (int r = 0; r < ROW_COUNT; r++)
                {
                    for (int g = 0; g < glyphCount; g++)
                    {
                        wchar_t ch = glyphs[static_cast<size_t>(g)];
                        D2D1_RECT_F rc = D2D1::RectF(g * cellPx, r * cellPx, (g + 1) * cellPx, (r + 1) * cellPx);

                        if (r == ROW_HEAD || r == ROW_ACCENT)
                        {
                            AetherColor3 gc = (r == ROW_HEAD) ? Hex(cfg.colBody) : Hex(cfg.colAccent);
                            br->SetColor(CF(gc, 0.16f));
                            for (const auto& off : glowOffsets)
                            {
                                D2D1_RECT_F grc = D2D1::RectF(rc.left + off[0] * 1.9f, rc.top + off[1] * 1.9f,
                                                              rc.right + off[0] * 1.9f, rc.bottom + off[1] * 1.9f);
                                art->DrawText(&ch, 1, fmt, grc, br);
                            }
                            br->SetColor(CF(Lighten(gc, 0.45f), 0.30f));
                            for (int i = 0; i < 4; i++)
                            {
                                D2D1_RECT_F grc = D2D1::RectF(rc.left + glowOffsets[i][0] * 0.9f, rc.top + glowOffsets[i][1] * 0.9f,
                                                              rc.right + glowOffsets[i][0] * 0.9f, rc.bottom + glowOffsets[i][1] * 0.9f);
                                art->DrawText(&ch, 1, fmt, grc, br);
                            }
                        }
                        else if (r == ROW_BODY)
                        {
                            br->SetColor(CF(Hex(cfg.colBody), 0.15f));
                            for (int i = 0; i < 4; i++)
                            {
                                D2D1_RECT_F grc = D2D1::RectF(rc.left + glowOffsets[i][0], rc.top + glowOffsets[i][1],
                                                              rc.right + glowOffsets[i][0], rc.bottom + glowOffsets[i][1]);
                                art->DrawText(&ch, 1, fmt, grc, br);
                            }
                        }

                        br->SetColor(CF(rowCols[r], 1.f));
                        art->DrawText(&ch, 1, fmt, rc, br);
                    }
                }
            }

            hr = art->EndDraw();
            if (SUCCEEDED(hr)) art->GetBitmap(&atlas);

            SafeRelease(br);
            SafeRelease(fmt);
            SafeRelease(art);
        }

        void EnsureBrushes(const AetherHostApi* h)
        {
            if (headGlow && accentGlow && cursorGlow && scanBrush && atlas) return;
            if (!atlas) BuildAtlas(h);
            if (!headGlow) headGlow = Radial(h, Hex(cfg.colBody), 0.24f);
            if (!accentGlow) accentGlow = Radial(h, Hex(cfg.colAccent), 0.28f);
            if (!cursorGlow) cursorGlow = Radial(h, Hex(cfg.colAccent), 0.15f);
            if (!scanBrush)
            {
                scanBrush = LinBrush(h, 0, 0, 0, 72.f, {
                    { 0.00f, CF(Hex(cfg.colDim), 0.00f) },
                    { 0.78f, CF(Hex(cfg.colBody), 0.08f) },
                    { 0.94f, CF(Hex(cfg.colHead), 0.22f) },
                    { 1.00f, CF(Hex(cfg.colDim), 0.00f) },
                });
            }
        }

        void InitColumns(const AetherHostApi* h)
        {
            cols.clear();
            builtW = h->W;
            builtH = h->H;
            if (h->W <= 0 || h->H <= 0) return;

            Rng crng(0x2A71C0DEu);
            // 3 derinlik katmanı: dengeli doluluk + ultra hafif çizim bütçesi
            const float stepBase[3] = { 30.f, 23.f, 40.f };
            const float cellSz[3]   = { 12.5f, 16.5f, 21.5f };
            const float spdMin[3]   = { 38.f, 82.f, 138.f };
            const float spdMax[3]   = { 72.f, 152.f, 240.f };
            const int lenMin[3]     = { 9, 12, 10 };
            const int lenMax[3]     = { 18, 26, 20 };
            const float alphaL[3]   = { 0.44f, 0.88f, 1.00f };

            for (int L = 0; L < 3; L++)
            {
                float step = stepBase[L] / Clampf(cfg.density, 0.45f, 1.8f);
                for (float x = crng.Next() * step; x < h->W + step; x += step)
                {
                    // Her sütun dolu olmasın — nefes alan estetik boşluklar daha sinematik görünür
                    if (L == 2 && crng.Next() < 0.32f) continue;

                    Column c = {};
                    c.x = x + (crng.Next() - 0.5f) * (step * 0.35f);
                    c.cell = cellSz[L];
                    c.len = lenMin[L] + static_cast<int>(crng.Next() * (lenMax[L] - lenMin[L] + 1));
                    c.speed = spdMin[L] + crng.Next() * (spdMax[L] - spdMin[L]);
                    c.y = crng.Next() * (h->H + c.len * c.cell * 1.4f) - c.len * c.cell * 0.4f;
                    c.layer = L;
                    c.seed = static_cast<int>(crng.Next() * 10000.f);
                    c.mutRate = 1.6f + crng.Next() * 4.5f;
                    c.alphaMul = alphaL[L] * (0.78f + 0.22f * crng.Next());
                    c.glitchEnd = -1.0;
                    c.glitchOff = 0.f;
                    c.gapWait = 0;
                    cols.push_back(c);
                }
            }
        }

        void BakeBackground(const AetherHostApi* h)
        {
            auto drawBg = [&](const AetherHostApi* sh) {
                ID2D1LinearGradientBrush* bg = LinBrush(sh, 0, 0, 0, sh->H, {
                    { 0.0f, CF(Hex(cfg.colBgTop), 1.f) },
                    { 1.0f, CF(Hex(cfg.colBgBot), 1.f) },
                });
                if (bg)
                {
                    sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, sh->H), bg);
                    bg->Release();
                }

                // Yumuşak kuantum atmosfer ışımaları
                ID2D1RadialGradientBrush* g1 = Radial(sh, Hex(cfg.colBody), 0.10f);
                ID2D1RadialGradientBrush* g2 = Radial(sh, Hex(cfg.colAccent), 0.07f);
                FillGlow(sh, g1, sh->W * 0.22f, sh->H * 0.78f, sh->W * 0.55f, sh->H * 0.48f);
                FillGlow(sh, g2, sh->W * 0.78f, sh->H * 0.22f, sh->W * 0.48f, sh->H * 0.45f);
                SafeRelease(g1);
                SafeRelease(g2);

                // İnce CRT / siber tarama çizgileri
                sh->solid->SetColor(D2D1::ColorF(0, 0, 0, 0.11f));
                for (float y = 0; y < sh->H; y += 4.f)
                    sh->rt->FillRectangle(D2D1::RectF(0, y, sh->W, y + 1.f), sh->solid);

                // Kenar karartması (masaüstü simgeleri ve HUD okunaklı kalsın)
                ID2D1GradientStopCollection* vs = Stops(sh, { 0, 0, 0 }, 0.f, { 0, 0, 0 }, 0.34f, 0.46f, 1.f);
                if (vs)
                {
                    ID2D1RadialGradientBrush* vign = nullptr;
                    if (SUCCEEDED(sh->rt->CreateRadialGradientBrush(
                            D2D1::RadialGradientBrushProperties(Point2F(sh->W * 0.5f, sh->H * 0.5f), Point2F(0, 0), sh->W * 0.72f, sh->H * 0.78f),
                            vs, &vign)))
                    {
                        sh->rt->FillRectangle(D2D1::RectF(0, 0, sh->W, sh->H), vign);
                        vign->Release();
                    }
                    vs->Release();
                }
            };
            bgBaked.Bake(h, drawBg);
        }
    };

    void* PlgCreate(const AetherHostApi* h)
    {
        auto* self = new QuantumMatrixInst();
        bool l = false, c = false;
        self->ReadSettings(h, l, c);
        return self;
    }

    void PlgDestroy(void* inst)
    {
        auto* self = static_cast<QuantumMatrixInst*>(inst);
        if (!self) return;
        self->ReleaseAll();
        delete self;
    }

    void PlgOnEnter(void* inst, const AetherHostApi* h)
    {
        auto* self = static_cast<QuantumMatrixInst*>(inst);
        bool l = false, c = false;
        self->ReadSettings(h, l, c);
        if (l) self->cols.clear();
        if (c) self->ReleaseDevice();
        self->nextGlitch = h->Now() + 1.5;
        self->lastScan = h->Now();
    }

    void PlgOnExit(void* inst)
    {
        static_cast<QuantumMatrixInst*>(inst)->ReleaseAll();
    }

    void PlgOnResize(void* inst, const AetherHostApi*)
    {
        static_cast<QuantumMatrixInst*>(inst)->ReleaseAll();
    }

    void PlgOnDeviceLost(void* inst)
    {
        static_cast<QuantumMatrixInst*>(inst)->ReleaseDevice();
    }

    void PlgOnConfigReload(void* inst, const AetherHostApi* h)
    {
        auto* self = static_cast<QuantumMatrixInst*>(inst);
        bool l = false, c = false;
        self->ReadSettings(h, l, c);
        if (l) self->cols.clear();
        if (c) self->ReleaseDevice();
    }

    void PlgUpdate(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* self = static_cast<QuantumMatrixInst*>(inst);
        if (self->cols.empty() || fabsf(self->builtW - h->W) > 1.f || fabsf(self->builtH - h->H) > 1.f)
            self->InitColumns(h);

        float bassF = static_cast<float>(fs->bass) * self->cfg.bassReact;
        float globalMul = self->cfg.speed * (1.f + bassF * 1.15f);
        float mouseR = 120.f;

        // Aralıklı kuantum glitch dalgası
        if (self->cfg.glitch > 0.05f && fs->t > self->nextGlitch && !self->cols.empty())
        {
            self->nextGlitch = fs->t + (1.2 + self->rng.Next() * 3.0) / self->cfg.glitch;
            int burst = 1 + static_cast<int>(self->rng.Next() * 3.f);
            for (int b = 0; b < burst; b++)
            {
                size_t idx = static_cast<size_t>(self->rng.Next() * self->cols.size()) % self->cols.size();
                auto& c = self->cols[idx];
                c.glitchEnd = fs->t + 0.14 + self->rng.Next() * 0.22;
                c.glitchOff = (self->rng.Next() < 0.5f ? -1.f : 1.f) * (3.f + self->rng.Next() * 6.f);
            }
        }

        // Periyodik dikey veri tarama ışını (müzikle sıklaşır)
        double scanCooldown = (bassF > 0.35f) ? 3.5 : 9.0;
        if (fs->t - self->lastScan > scanCooldown && self->scanActive <= 0.f)
        {
            self->lastScan = fs->t;
            self->scanY = -120.f;
            self->scanActive = 1.f;
        }
        if (self->scanActive > 0.f)
        {
            self->scanY += (260.f + bassF * 220.f) * fs->dt;
            if (self->scanY > h->H + 140.f) self->scanActive = 0.f;
        }

        for (auto& c : self->cols)
        {
            float nearM = 0.f;
            if (fs->mAct > 0.f && self->cfg.mouseReact > 0.f)
            {
                float d = fabsf(c.x - fs->mx);
                if (d < mouseR) nearM = (1.f - d / mouseR) * fs->mAct * self->cfg.mouseReact;
            }
            c.y += c.speed * fs->dt * globalMul * (1.f + nearM * 0.85f);
            if (c.y - c.len * c.cell > h->H + 30.f)
            {
                c.y = -self->rng.Next() * (h->H * 0.45f) - c.cell;
                c.seed = static_cast<int>(self->rng.Next() * 10000.f);
            }
        }
    }

    void PlgWarmUp(void* inst, const AetherHostApi* h, double t)
    {
        auto* self = static_cast<QuantumMatrixInst*>(inst);
        if (self->cols.empty()) self->InitColumns(h);
        // İlk karede güzel bir tarama çizgisi ve birkaç glitch göster
        self->scanY = h->H * 0.42f;
        self->scanActive = 1.f;
        self->lastScan = t;
        for (size_t i = 0; i < self->cols.size(); i += 19)
        {
            self->cols[i].glitchEnd = t + 0.5;
            self->cols[i].glitchOff = (i & 1) ? 4.f : -4.f;
        }
        AetherFrameState fs = {};
        fs.t = t;
        fs.dt = 0.03f;
        for (int i = 0; i < 25; i++)
        {
            fs.t = t + i * 0.03;
            PlgUpdate(inst, h, &fs);
        }
    }

    void PlgDraw(void* inst, const AetherHostApi* h, const AetherFrameState* fs)
    {
        auto* self = static_cast<QuantumMatrixInst*>(inst);
        if (self->cols.empty() || fabsf(self->builtW - h->W) > 1.f || fabsf(self->builtH - h->H) > 1.f)
            self->InitColumns(h);

        self->EnsureBrushes(h);
        self->BakeBackground(h);
        if (!self->bgBaked.Draw(h))
            h->rt->Clear(CF(Hex(self->cfg.colBgTop), 1.f));

        if (!self->atlas || self->glyphCount <= 0) return;

        float bassF = static_cast<float>(fs->bass) * self->cfg.bassReact;
        float parX = fs->mAct * (fs->mx - h->W * 0.5f) / h->W;
        float mouseR = 120.f;
        float glowMul = self->cfg.glow * (1.f + bassF * 0.45f);
        float ft = static_cast<float>(fs->t);

        // Yumuşak dikey tarama ışını (arka planda)
        if (self->scanActive > 0.f && self->scanBrush)
        {
            self->scanBrush->SetTransform(D2D1::Matrix3x2F::Translation(0.f, self->scanY));
            self->scanBrush->SetOpacity(fminf(1.f, 0.75f + bassF * 0.35f));
            h->rt->FillRectangle(D2D1::RectF(0.f, self->scanY, h->W, self->scanY + 72.f), self->scanBrush);
        }

        // Fare etrafındaki yumuşak kuantum halesi
        if (fs->mAct > 0.02f && self->cfg.mouseReact > 0.f && self->cursorGlow && glowMul > 0.05f)
        {
            self->cursorGlow->SetOpacity(fs->mAct * fminf(1.f, glowMul));
            FillGlow(h, self->cursorGlow, fs->mx, fs->my, 150.f, 150.f);
        }

        // Öncü glif parıltıları (küçük, renkli neon hale — beyaz top görünümü yok!)
        if (glowMul > 0.05f)
        {
            for (const auto& c : self->cols)
            {
                if (c.layer == 0 || c.y < -c.cell || c.y > h->H + c.cell) continue;
                float px = c.x - parX * (c.layer == 2 ? 22.f : 10.f);
                bool isGlitch = fs->t < c.glitchEnd;
                float nearM = (fs->mAct > 0.f && self->cfg.mouseReact > 0.f)
                    ? Clampf((1.f - fabsf(px - fs->mx) / mouseR) * fs->mAct * self->cfg.mouseReact, 0.f, 1.f)
                    : 0.f;
                ID2D1RadialGradientBrush* g = (isGlitch || nearM > 0.35f) ? self->accentGlow : self->headGlow;
                if (!g) continue;
                float r = c.cell * (c.layer == 2 ? 1.08f : 0.88f) * (1.f + bassF * 0.20f);
                g->SetOpacity(fminf(1.f, c.alphaMul * 0.65f * glowMul));
                FillGlow(h, g, px + c.cell * 0.5f, c.y + c.cell * 0.45f, r, r * 1.15f);
            }
        }

        // Glif yağmuru (atlas DrawBitmap: Direct2D'nin en ucuz çizim yolu!)
        for (int L = 0; L < 3; L++)
        {
            float par = parX * (L == 2 ? 22.f : (L == 1 ? 10.f : 3.f));
            for (const auto& c : self->cols)
            {
                if (c.layer != L) continue;
                float x = c.x - par;
                if (x < -c.cell || x > h->W + c.cell) continue;

                bool isGlitch = fs->t < c.glitchEnd;
                float nearM = (fs->mAct > 0.f && self->cfg.mouseReact > 0.f)
                    ? Clampf((1.f - fabsf(x - fs->mx) / mouseR) * fs->mAct * self->cfg.mouseReact, 0.f, 1.f)
                    : 0.f;

                int headRow = isGlitch ? ROW_ACCENT : ROW_HEAD;
                int tTick = static_cast<int>(ft * (c.mutRate * (1.f + nearM * 3.5f + (isGlitch ? 5.f : 0.f))));

                // Hücre içi hafif titreşim / basamaklı akış
                float stepY = c.cell * 1.04f;
                int headGrid = static_cast<int>(floorf(c.y / stepY));
                float drawBaseY = headGrid * stepY;

                for (int k = 0; k < c.len; k++)
                {
                    float y = drawBaseY - k * stepY;
                    if (y < -c.cell || y > h->H) continue;

                    float tFrac = static_cast<float>(k) / c.len;
                    float fade = powf(1.f - tFrac, 0.78f);
                    float alpha = Clampf(fade * c.alphaMul * (k == 0 ? 1.0f : (0.94f + bassF * 0.20f)), 0.f, 1.f);
                    if (alpha < 0.03f) continue;

                    int row;
                    if (k == 0) row = headRow;
                    else if (isGlitch || nearM > 0.32f) row = ROW_ACCENT;
                    else if (L == 0 || tFrac > 0.62f) row = ROW_DIM;
                    else row = ROW_BODY;

                    // Organik, tekrarsız kuantum hash glif seçimi
                    int rowCoord = headGrid - k;
                    uint32_t hv = Hash2(c.seed, rowCoord);
                    if (k == 0 || ((hv & 7u) == 0u) || isGlitch)
                        hv = Hash2(static_cast<int>(hv), tTick);
                    int gi = static_cast<int>(hv % static_cast<uint32_t>(self->glyphCount));

                    float dx = (isGlitch && ((k & 3) == 0)) ? c.glitchOff : 0.f;
                    D2D1_RECT_F src = D2D1::RectF(gi * self->cellPx, row * self->cellPx,
                                                  (gi + 1) * self->cellPx, (row + 1) * self->cellPx);
                    D2D1_RECT_F dst = D2D1::RectF(x + dx, y, x + dx + c.cell, y + c.cell);

                    h->rt->DrawBitmap(self->atlas, dst, alpha, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, src);

                    // Glitch anında hafif kromatik kayma yankısı
                    if (isGlitch && k < 6 && self->cfg.glitch > 0.2f)
                    {
                        D2D1_RECT_F srcEcho = D2D1::RectF(gi * self->cellPx, ROW_DIM * self->cellPx,
                                                          (gi + 1) * self->cellPx, (ROW_DIM + 1) * self->cellPx);
                        D2D1_RECT_F dstEcho = D2D1::RectF(x - c.glitchOff * 0.8f, y, x - c.glitchOff * 0.8f + c.cell, y + c.cell);
                        h->rt->DrawBitmap(self->atlas, dstEcho, alpha * 0.45f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, srcEcho);
                    }
                }
            }
        }
    }

    const AetherSceneDesc kDesc = {
        AETHER_PLUGIN_API_VERSION,
        sizeof(AetherSceneDesc),
        L"quantum_matrix",
        L"Kuantum Matrix",
        AETHER_SCENE_NONE,
        PlgCreate,
        PlgDestroy,
        PlgOnEnter,
        PlgOnExit,
        PlgOnResize,
        PlgOnDeviceLost,
        nullptr,
        PlgOnConfigReload,
        PlgUpdate,
        PlgDraw,
        PlgWarmUp
    };
}

AETHER_PLUGIN_EXPORT const AetherSceneDesc* AetherGetScene(uint32_t hostApiVersion)
{
    if (hostApiVersion != AETHER_PLUGIN_API_VERSION) return nullptr;
    return &kDesc;
}
