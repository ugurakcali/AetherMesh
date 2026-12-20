#include "scenes/rainy_city.h"
#include "core/diag.h"

void RainyCityScene::ReleaseBrushes()
{
    SafeRelease(ctSky_);
    SafeRelease(ctStreet_);
    for (auto& b : ctGlow_) SafeRelease(b);
    SafeRelease(ctHaze_);
    baked_.Release();
}

void RainyCityScene::OnExit()
{
    ReleaseBrushes();
    for (auto& s : city_) s.ReleaseAll();
    for (auto& s : win_) s.ReleaseAll();
    drops_.clear();
    splashes_.clear();
    signs_.clear();
    flick_.clear();
}

void RainyCityScene::OnResize(RenderContext&)
{
    ReleaseBrushes();
    for (auto& s : city_) s.ReleaseAll();
    for (auto& s : win_) s.ReleaseAll();
    drops_.clear();
    splashes_.clear();
    signs_.clear();
    flick_.clear();
}

void RainyCityScene::OnDeviceLost()
{
    ReleaseBrushes();
    for (auto& s : city_) s.ReleaseRealization();
    for (auto& s : win_) s.ReleaseRealization();
}

void RainyCityScene::BuildCity(RenderContext& rc)
{
    RngScope rng(0xC17Bu);
    constexpr float tops[3][2] = { { 0.30f, 0.58f }, { 0.42f, 0.72f }, { 0.58f, 0.86f } };
    constexpr float wmin[3] = { 26.f, 40.f, 60.f };
    constexpr float wmax[3] = { 70.f, 110.f, 150.f };
    float street = rc.H * 0.9f;

    std::vector<ID2D1Geometry*> winGeo[6];
    signs_.clear();
    flick_.clear();

    for (int L = 0; L < 3; L++)
    {
        std::vector<ID2D1Geometry*> parts;
        for (float x = -20.f - Rnd() * 30.f; x < rc.W + 20.f;)
        {
            float w = wmin[L] + Rnd() * (wmax[L] - wmin[L]);
            float top = rc.H * (tops[L][0] + Rnd() * (tops[L][1] - tops[L][0]));
            rc.AddRect(parts, x, top, x + w, street + 2.f);
            if (Rnd() < 0.3f) rc.AddRect(parts, x + w * 0.3f, top - rc.H * 0.03f, x + w * 0.7f, top + 1.f);           // basamaklı çatı
            if (Rnd() < 0.25f) rc.AddRect(parts, x + w * 0.5f - 0.8f, top - rc.H * 0.07f, x + w * 0.5f + 0.8f, top); // anten

            if (L > 0)
            {
                float cw = (L == 1) ? 7.f : 9.f;
                float ch = (L == 1) ? 9.f : 12.f;
                float ww = (L == 1) ? 3.f : 4.f;
                float wh = (L == 1) ? 4.f : 6.f;
                float lit = (L == 1) ? 0.18f : 0.26f;

                for (float wy = top + 8.f; wy < street - 10.f; wy += ch)
                {
                    for (float wx = x + 5.f; wx < x + w - 5.f - ww; wx += cw)
                    {
                        if (Rnd() > lit) continue;
                        float c = Rnd();
                        int col = (c < 0.68f) ? 0 : ((c < 0.9f) ? 1 : 2);
                        if (L == 2 && flick_.size() < 18 && Rnd() < 0.05f)
                        {
                            flick_.push_back({ wx, wy, ww, wh, col, Rnd() * 100.f });
                            continue;
                        }
                        rc.AddRect(winGeo[(L - 1) * 3 + col], wx, wy, wx + ww, wy + wh);
                    }
                }

                if (L == 2 && Rnd() < 0.7f && signs_.size() < 8)
                {
                    bool vert = Rnd() < 0.6f;
                    float sw = vert ? 7.f : w * 0.5f;
                    float sh = vert ? 40.f + Rnd() * 60.f : 9.f;
                    float sxp = vert ? (Rnd() < 0.5f ? x + 3.f : x + w - 10.f) : x + w * 0.25f;
                    float syp = top + 20.f + Rnd() * fmaxf(0.f, street - top - 80.f - sh);
                    signs_.push_back({ sxp, syp, sw, sh, static_cast<int>(Rnd() * 2.999f) });
                }
            }
            x += w + (L == 0 ? Rnd() * 10.f : Rnd() * 24.f);
        }
        rc.Group(parts, city_[L]);
    }
    for (int i = 0; i < 6; i++) rc.Group(winGeo[i], win_[i]);
}

void RainyCityScene::InitRain(RenderContext& rc)
{
    drops_.clear();
    splashes_.clear();
    int n = static_cast<int>(Clampf(rc.W * rc.H / 4200.f, 120.f, 340.f));
    drops_.reserve(static_cast<size_t>(n));
    for (int i = 0; i < n; i++)
    {
        Drop d;
        d.layer = i % 3;
        d.x = Rnd() * (rc.W + 200.f) - 100.f;
        d.y = Rnd() * rc.H;
        d.len = (8.f + Rnd() * 8.f) * (1.f + d.layer * 0.6f);
        d.spd = (520.f + Rnd() * 260.f) * (1.f + d.layer * 0.45f);
        d.end = rc.H * 0.9f + Rnd() * rc.H * 0.1f * (d.layer == 2 ? 1.f : 0.5f);
        drops_.push_back(d);
    }
}

void RainyCityScene::Update(RenderContext& rc, const FrameState& fs)
{
    if (drops_.empty()) InitRain(rc);
    float wind = -0.16f + (fs.mAct > 0.f ? fs.mAct * (fs.mx / rc.W - 0.5f) * 0.7f : 0.f); // fare rüzgâr yönünü değiştirir
    rainWind_ += (wind - rainWind_) * fminf(1.f, fs.dt * 2.f);

    for (auto& d : drops_)
    {
        d.y += d.spd * fs.dt;
        d.x += rainWind_ * d.spd * fs.dt;
        if (d.x < -100.f) d.x += rc.W + 200.f; else if (d.x > rc.W + 100.f) d.x -= rc.W + 200.f;
        if (d.y >= d.end)
        {
            if (d.layer > 0 && splashes_.size() < 60) splashes_.push_back({ d.x, d.end, fs.t });
            d.y = -d.len - Rnd() * 80.f;
            d.x = Rnd() * (rc.W + 200.f) - 100.f;
            d.end = rc.H * 0.9f + Rnd() * rc.H * 0.1f * (d.layer == 2 ? 1.f : 0.5f);
        }
    }

    for (size_t i = 0; i < splashes_.size();)
    {
        if (fs.t - splashes_[i].t0 > 0.35)
        {
            splashes_[i] = splashes_.back();
            splashes_.pop_back();
        }
        else i++;
    }
}

void RainyCityScene::WarmUp(RenderContext& rc, double t)
{
    FrameState fs;
    fs.dt = 0.02f;
    for (int i = 0; i < 20; i++)
    {
        fs.t = t + i * 0.02;
        Update(rc, fs);
    }
}

void RainyCityScene::Draw(RenderContext& rc, const FrameState& fs)
{
    static const C3 neon[3] = { Hex(0xff3da8), Hex(0x29d9ff), Hex(0xa77bff) };
    static const C3 winc[3] = { Hex(0xffc46b), Hex(0x8fe8ff), Hex(0xff8fd8) };
    float street = rc.H * 0.9f;

    if (!city_[0].geo) BuildCity(rc);
    if (!ctSky_)
    {
        ctSky_ = rc.LinBrush(0, 0, 0, street, {
            RenderContext::GS(0.f, 0x04030b, 1.f),
            RenderContext::GS(0.45f, 0x120a24, 1.f),
            RenderContext::GS(0.75f, 0x2a1238, 1.f),
            RenderContext::GS(1.f, 0x4a1a4c, 1.f)
        }); // şehir pusu gökte
        ctStreet_ = rc.LinBrush(0, street, 0, rc.H, {
            RenderContext::GS(0.f, 0x140b22, 1.f),
            RenderContext::GS(1.f, 0x030208, 1.f)
        });
        for (int c = 0; c < 3; c++) ctGlow_[c] = rc.Radial(neon[c], 0.55f);
        ctHaze_ = rc.Radial(Hex(0xff5fa2), 0.16f);
    }
    if (!ctSky_ || !ctStreet_) return;

    auto drawStatic = [&] {
        rc.rt->FillRectangle(D2D1::RectF(0, 0, rc.W, street + 1.f), ctSky_);
        auto I = D2D1::Matrix3x2F::Identity();
        rc.solid->SetColor(CF(Hex(0x1a1030), 1.f)); rc.DrawShape(city_[0], rc.solid, I);
        rc.solid->SetColor(CF(Hex(0x0f0a1f), 1.f)); rc.DrawShape(city_[1], rc.solid, I);
        for (int c = 0; c < 3; c++) { rc.solid->SetColor(CF(winc[c], 0.45f)); rc.DrawShape(win_[c], rc.solid, I); }
        rc.solid->SetColor(CF(Hex(0x07050f), 1.f)); rc.DrawShape(city_[2], rc.solid, I);
        for (int c = 0; c < 3; c++) { rc.solid->SetColor(CF(winc[c], 0.85f)); rc.DrawShape(win_[3 + c], rc.solid, I); }
        rc.rt->FillRectangle(D2D1::RectF(0, street, rc.W, rc.H), ctStreet_);
    };
    baked_.Bake(rc, drawStatic);
    if (!baked_.Draw(rc)) drawStatic();

    // Ara sıra yanıp sönen pencereler
    for (const auto& f : flick_)
    {
        float v = sinf(static_cast<float>(fs.t) * 0.21f + f.ph) + sinf(static_cast<float>(fs.t) * 0.077f + f.ph * 1.7f);
        if (v < 0.4f) continue;
        rc.solid->SetColor(CF(winc[f.col], 0.85f));
        rc.rt->FillRectangle(D2D1::RectF(f.x, f.y, f.x + f.w, f.y + f.h), rc.solid);
    }

    // Neon tabelalar ve ıslak zemindeki yansımaları
    for (size_t i = 0; i < signs_.size() && !(Diag::g_skip & 4); i++)
    {
        const auto& s = signs_[i];
        if (!ctGlow_[s.col]) continue;
        float cyc = fmodf(static_cast<float>(fs.t) * 0.37f + i * 1.618f, 9.f);
        bool off = cyc > 8.6f && fmodf(static_cast<float>(fs.t) * 23.f, 1.f) < 0.5f; // neon cızırtısı
        float b = (off ? 0.12f : 1.f) * (1.f + static_cast<float>(fs.bass) * 0.5f);
        float cx = s.x + s.w / 2.f, cy = s.y + s.h / 2.f;

        ctGlow_[s.col]->SetOpacity(fminf(1.f, 0.55f * b));
        rc.FillGlow(ctGlow_[s.col], cx, cy, s.w * 0.9f + 26.f, s.h * 0.7f + 26.f);

        ctGlow_[s.col]->SetOpacity(fminf(1.f, 0.35f * b));
        rc.FillGlow(ctGlow_[s.col], cx + sinf(static_cast<float>(fs.t) * 1.7f + i) * 3.f,
                    street + (rc.H - street) * 0.45f, s.w * 0.8f + 10.f, (rc.H - street) * 0.55f);
        ctGlow_[s.col]->SetOpacity(1.f);

        rc.solid->SetColor(CF(Lighten(neon[s.col], 0.45f), fminf(1.f, 0.95f * b)));
        rc.rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(s.x, s.y, s.x + s.w, s.y + s.h), 2, 2), rc.solid);
    }

    // Yağmur (3 derinlik katmanı) ve sıçramalar
    constexpr float al[3] = { 0.10f, 0.17f, 0.28f };
    constexpr float wd[3] = { 0.7f, 0.9f, 1.2f };
    for (int L = 0; L < 3 && !(Diag::g_skip & 1); L++)
    {
        rc.solid->SetColor(D2D1::ColorF(0.70f, 0.80f, 1.0f, al[L]));
        for (const auto& d : drops_)
        {
            if (d.layer == L)
                rc.rt->DrawLine(Point2F(d.x, d.y), Point2F(d.x - rainWind_ * d.len, d.y - d.len), rc.solid, wd[L]);
        }
    }

    for (const auto& s : splashes_)
    {
        if (Diag::g_skip & 2) break;
        float p = static_cast<float>((fs.t - s.t0) / 0.35);
        float r = 2.f + 9.f * p;
        rc.solid->SetColor(D2D1::ColorF(0.75f, 0.85f, 1.0f, (1.f - p) * 0.35f));
        rc.rt->DrawEllipse(D2D1::Ellipse(Point2F(s.x, s.y), r, r * 0.28f), rc.solid, 0.8f);
    }
}
