#include "render/hud.h"
#include "audio/audio.h"

#include <cstdio>
#include <cwchar>

bool Hud::Init(IDWriteFactory* dw)
{
    const wchar_t* fam = L"Segoe UI";
    IDWriteFontCollection* col = nullptr;
    if (SUCCEEDED(dw->GetSystemFontCollection(&col, FALSE)))
    {
        UINT32 idx = 0;
        BOOL exists = FALSE;
        col->FindFamilyName(L"Segoe UI Variable Display", &idx, &exists);
        if (exists) fam = L"Segoe UI Variable Display";
        col->Release();
    }
    dw->CreateTextFormat(fam, nullptr, DWRITE_FONT_WEIGHT_LIGHT, DWRITE_FONT_STYLE_NORMAL,
                         DWRITE_FONT_STRETCH_NORMAL, 96.f, L"tr-TR", &timeFmt_);
    dw->CreateTextFormat(fam, nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                         DWRITE_FONT_STRETCH_NORMAL, 14.f, L"tr-TR", &dateFmt_);
    return timeFmt_ && dateFmt_;
}

void Hud::Shutdown()
{
    InvalidateLayout();
    SafeRelease(timeFmt_);
    SafeRelease(dateFmt_);
}

void Hud::InvalidateLayout()
{
    SafeRelease(timeL_);
    SafeRelease(dateL_);
    layoutKey_ = -1;
}

void Hud::Draw(RenderContext& rc, double musicVis, const float* bands)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    int key = st.wDay * 1440 + st.wHour * 60 + st.wMinute;
    if (layoutKey_ != key || !timeL_)
    {
        layoutKey_ = key;
        SafeRelease(timeL_);
        SafeRelease(dateL_);
        wchar_t tbuf[16];
        swprintf(tbuf, 16, L"%02d:%02d", st.wHour, st.wMinute);
        wchar_t d0[128] = {}, d1[128] = {};
        GetDateFormatEx(L"tr-TR", 0, &st, L"dddd'  ·  'd MMMM yyyy", d0, 128, nullptr);
        LCMapStringEx(L"tr-TR", LCMAP_UPPERCASE | LCMAP_LINGUISTIC_CASING, d0, -1, d1, 128, nullptr, nullptr, 0);
        rc.dw->CreateTextLayout(tbuf, static_cast<UINT32>(wcslen(tbuf)), timeFmt_, 2000, 400, &timeL_);
        rc.dw->CreateTextLayout(d1, static_cast<UINT32>(wcslen(d1)), dateFmt_, 2000, 100, &dateL_);
    }
    if (!timeL_ || !dateL_) return;

    DWRITE_TEXT_METRICS tm, dm;
    timeL_->GetMetrics(&tm);
    dateL_->GetMetrics(&dm);
    DWRITE_LINE_METRICS lm;
    UINT32 cnt = 1;
    timeL_->GetLineMetrics(&lm, 1, &cnt);

    float px0 = -rc.originX / rc.scale;
    float py0 = -rc.originY / rc.scale;
    float pw = GetSystemMetrics(SM_CXSCREEN) / rc.scale;
    float xr = px0 + pw - 72.f;
    float y = py0 + 44.f;

    rc.solid->SetColor(D2D1::ColorF(1, 1, 1, 236.f / 255.f));
    rc.rt->DrawTextLayout(Point2F(xr - tm.width, y), timeL_, rc.solid);

    float lw = fmaxf(tm.width, dm.width);
    float ly = y + lm.baseline + 18.f;
    float sec = (st.wSecond + st.wMilliseconds / 1000.f) / 60.f;

    rc.solid->SetColor(D2D1::ColorF(1, 1, 1, 34.f / 255.f));
    rc.rt->DrawLine(Point2F(xr - lw, ly), Point2F(xr, ly), rc.solid, 2.f);
    rc.solid->SetColor(CF(Lighten(rc.th.a2, 0.15f), 0.9f));
    rc.rt->DrawLine(Point2F(xr - lw, ly), Point2F(xr - lw + lw * sec, ly), rc.solid, 2.f);

    float dy = ly + 12.f;
    rc.solid->SetColor(D2D1::ColorF(1, 1, 1, 150.f / 255.f));
    rc.rt->DrawTextLayout(Point2F(xr - dm.width, dy), dateL_, rc.solid);

    if (musicVis > 0.01 && rc.spec)
    {
        constexpr float bw = 4.f, gap = 3.f, maxH = 38.f;
        float top = dy + dm.height + 18.f;
        float baseY = top + maxH;
        constexpr int nb = Audio::Bands;
        float x0 = xr - (nb * (bw + gap) - gap);
        rc.spec->SetStartPoint(Point2F(0, baseY));
        rc.spec->SetEndPoint(Point2F(0, top));
        rc.spec->SetOpacity(static_cast<float>(fmin(1.0, musicVis)) * 0.95f);

        for (int i = 0; i < nb; i++)
        {
            float hh = fmaxf(2.f, bands[i] * maxH);
            float bx = x0 + i * (bw + gap);
            rc.rt->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(bx, baseY - hh, bx + bw, baseY), 2, 2),
                rc.spec);
        }
    }
}
