#include "scenes/neon_mesh.h"

void NeonMeshScene::ReleaseBrushes()
{
    for (auto& b : lines_) SafeRelease(b);
    for (auto& b : mlines_) SafeRelease(b);
    SafeRelease(cglow_);
}

void NeonMeshScene::EnsureBrushes(RenderContext& rc)
{
    if (lines_[0] && mlines_[0] && cglow_) return;
    if (!rc.rt) return;

    ReleaseBrushes();
    ID2D1GradientStopCollection* s = nullptr;
    if ((s = rc.Stops(rc.th.a1, 1.f, rc.th.a2, 1.f)))
    {
        for (int b = 0; b < LinkBuckets; b++)
        {
            float op = 0.06f + 0.5f * powf((b + 1.f) / LinkBuckets, 1.4f);
            rc.rt->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(Point2F(0, 0), Point2F(rc.W, rc.H)),
                D2D1::BrushProperties(op), s, &lines_[b]);
        }
        s->Release();
    }
    if ((s = rc.Stops(Lighten(rc.th.a2, 0.2f), 1.f, Lighten(rc.th.a1, 0.2f), 1.f)))
    {
        for (int b = 0; b < MouseBuckets; b++)
        {
            rc.rt->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(Point2F(0, 0), Point2F(rc.W, rc.H)),
                D2D1::BrushProperties(0.22f + 0.3f * b), s, &mlines_[b]);
        }
        s->Release();
    }
    cglow_ = rc.Radial(rc.th.a2, 0.16f);
}

void NeonMeshScene::SyncParticles(RenderContext& rc)
{
    if (rc.W <= 0 || rc.H <= 0) return;
    size_t n = static_cast<size_t>(Clampf(rc.W * rc.H / 15000.f, 50.f, 170.f));
    while (ps_.size() > n) ps_.pop_back();
    while (ps_.size() < n)
    {
        Particle p;
        p.x = Rnd() * rc.W;
        p.y = Rnd() * rc.H;
        float ang = Rnd() * 6.2831853f;
        float sp = 6.f + Rnd() * 16.f;
        p.bx = p.vx = cosf(ang) * sp;
        p.by = p.vy = sinf(ang) * sp;
        p.r = 1.1f + Rnd() * 1.6f;
        p.tone = Rnd() < 0.5f ? 0 : 1;
        ps_.push_back(p);
    }
    for (auto& p : ps_)
    {
        if (p.x > rc.W) p.x = Rnd() * rc.W;
        if (p.y > rc.H) p.y = Rnd() * rc.H;
    }
}

void NeonMeshScene::OnEnter(RenderContext& rc)
{
    SyncParticles(rc);
}

void NeonMeshScene::OnExit()
{
    ReleaseBrushes();
    ps_.clear();
    trail_.clear();
    for (auto& v : lb_) v.clear();
    for (auto& v : mb_) v.clear();
}

void NeonMeshScene::OnResize(RenderContext& rc)
{
    ReleaseBrushes();
    SyncParticles(rc);
}

void NeonMeshScene::OnDeviceLost()
{
    ReleaseBrushes();
}

void NeonMeshScene::OnThemeChanged(RenderContext& rc)
{
    ReleaseBrushes();
    EnsureBrushes(rc);
}

void NeonMeshScene::Update(RenderContext& rc, const FrameState& fs)
{
    if (ps_.empty()) SyncParticles(rc);

    if (fs.mouseMoved)
        trail_.push_back({ fs.mx, fs.my, fs.t });

    size_t drop = 0;
    while (drop < trail_.size() && fs.t - trail_[drop].t > 0.55) drop++;
    if (drop) trail_.erase(trail_.begin(), trail_.begin() + static_cast<ptrdiff_t>(drop));

    float fdt = fs.dt;
    float ease = fminf(1.f, fdt * 0.8f);
    float boost = static_cast<float>(1.0 + fs.bass * 1.2);

    for (auto& p : ps_)
    {
        p.vx += (p.bx - p.vx) * ease;
        p.vy += (p.by - p.vy) * ease;
        if (fs.mAct > 0.f)
        {
            float dx = p.x - fs.mx, dy = p.y - fs.my;
            float d2 = dx * dx + dy * dy;
            if (d2 < MouseR * MouseR && d2 > 1.f)
            {
                float d = sqrtf(d2), fall = 1.f - d / MouseR;
                float radial = -(d - 120.f) * 1.1f * fall * fs.mAct; // ~120 px'lik halkada topla
                float swirl = 28.f * fall * fs.mAct;                 // hafif girdap
                p.vx += (dx / d * radial - dy / d * swirl) * fdt;
                p.vy += (dy / d * radial + dx / d * swirl) * fdt;
            }
        }
        float sp = sqrtf(p.vx * p.vx + p.vy * p.vy);
        if (sp > 140.f) { p.vx *= 140.f / sp; p.vy *= 140.f / sp; }
        p.x += p.vx * fdt * boost;
        p.y += p.vy * fdt * boost;
        if (p.x < -40.f) p.x = rc.W + 40.f; else if (p.x > rc.W + 40.f) p.x = -40.f;
        if (p.y < -40.f) p.y = rc.H + 40.f; else if (p.y > rc.H + 40.f) p.y = -40.f;
    }

    for (auto& v : lb_) v.clear();
    for (auto& v : mb_) v.clear();

    float L = static_cast<float>(LinkDist * (1.0 + fs.bass * 0.3));
    float L2 = L * L;
    size_t n = ps_.size();
    for (size_t i = 0; i < n; i++)
    {
        const Particle& a = ps_[i];
        for (size_t j = i + 1; j < n; j++)
        {
            const Particle& b = ps_[j];
            float dx = a.x - b.x; if (dx > L || dx < -L) continue;
            float dy = a.y - b.y; if (dy > L || dy < -L) continue;
            float d2 = dx * dx + dy * dy; if (d2 >= L2) continue;
            float f = 1.f - sqrtf(d2) / L;
            int k = static_cast<int>(f * f * LinkBuckets * 1.3f);
            if (k > LinkBuckets - 1) k = LinkBuckets - 1;
            lb_[k].push_back(Point2F(a.x, a.y));
            lb_[k].push_back(Point2F(b.x, b.y));
        }
    }

    if (fs.mAct > 0.01f)
    {
        float R = MouseR * 1.1f;
        float R2 = R * R;
        for (const auto& p : ps_)
        {
            float dx = p.x - fs.mx, dy = p.y - fs.my;
            float d2 = dx * dx + dy * dy;
            if (d2 >= R2) continue;
            float f = (1.f - sqrtf(d2) / R) * fs.mAct;
            int k = static_cast<int>(f * MouseBuckets);
            if (k > MouseBuckets - 1) k = MouseBuckets - 1;
            mb_[k].push_back(Point2F(fs.mx, fs.my));
            mb_[k].push_back(Point2F(p.x, p.y));
        }
    }
}

void NeonMeshScene::DrawTrail(RenderContext& rc, const FrameState& fs)
{
    if (fs.mAct <= 0.01f) return;
    if (cglow_)
    {
        cglow_->SetOpacity(fs.mAct);
        rc.FillGlow(cglow_, fs.mx, fs.my, 150.f, 150.f);
    }
    C3 tc = Lighten(rc.th.a2, 0.35f);
    for (size_t i = 1; i < trail_.size(); i++)
    {
        float life = static_cast<float>(1.0 - (fs.t - trail_[i].t) / 0.55);
        if (life <= 0.f) continue;
        rc.solid->SetColor(CF(tc, life * 0.85f * fs.mAct));
        rc.rt->DrawLine(Point2F(trail_[i - 1].x, trail_[i - 1].y),
                        Point2F(trail_[i].x, trail_[i].y),
                        rc.solid, 0.8f + 3.2f * life, rc.roundCap);
    }
}

void NeonMeshScene::Draw(RenderContext& rc, const FrameState& fs)
{
    EnsureBrushes(rc);

    rc.solid->SetColor(D2D1::ColorF(1, 1, 1, 10.f / 255.f));
    float ox = -fmodf(static_cast<float>(fs.t * 5.0), GridSize);
    float oy = -fmodf(static_cast<float>(fs.t * 2.5), GridSize);
    for (float x = ox; x <= rc.W + GridSize; x += GridSize)
        rc.rt->DrawLine(Point2F(x, 0), Point2F(x, rc.H), rc.solid, 1.f);
    for (float y = oy; y <= rc.H + GridSize; y += GridSize)
        rc.rt->DrawLine(Point2F(0, y), Point2F(rc.W, y), rc.solid, 1.f);

    for (int k = 0; k < LinkBuckets; k++)
    {
        if (!lines_[k]) continue;
        float w = k >= LinkBuckets - 2 ? 1.2f : 1.0f;
        for (size_t i = 0; i < lb_[k].size(); i += 2)
            rc.rt->DrawLine(lb_[k][i], lb_[k][i + 1], lines_[k], w);
    }

    for (int k = 0; k < MouseBuckets; k++)
    {
        if (!mlines_[k]) continue;
        for (size_t i = 0; i < mb_[k].size(); i += 2)
            rc.rt->DrawLine(mb_[k][i], mb_[k][i + 1], mlines_[k], 1.2f);
    }

    float pulse = static_cast<float>(1.0 + fs.bass * 0.9);
    for (const auto& p : ps_)
    {
        float r = p.r * 4.2f * pulse;
        rc.FillGlow(p.tone ? rc.glow2 : rc.glow1, p.x, p.y, r, r);
    }

    C3 c1 = Lighten(rc.th.a1, 0.55f);
    C3 c2 = Lighten(rc.th.a2, 0.55f);
    rc.solid->SetColor(CF(c1, 1.f));
    for (const auto& p : ps_)
        if (!p.tone) rc.rt->FillEllipse(D2D1::Ellipse(Point2F(p.x, p.y), p.r * 0.9f, p.r * 0.9f), rc.solid);
    rc.solid->SetColor(CF(c2, 1.f));
    for (const auto& p : ps_)
        if (p.tone) rc.rt->FillEllipse(D2D1::Ellipse(Point2F(p.x, p.y), p.r * 0.9f, p.r * 0.9f), rc.solid);

    DrawTrail(rc, fs);
}
