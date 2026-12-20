#pragma once

#include "render/renderer.h"

struct FrameState
{
    double t = 0.0;
    float dt = 0.016f;
    float mx = 0.f;
    float my = 0.f;
    float mAct = 0.f;
    bool mouseMoved = false;
    double bass = 0.0;
    double musicVis = 0.0;
    const float* bands = nullptr;
};

class IScene
{
public:
    virtual ~IScene() = default;

    virtual const wchar_t* Id() const = 0;
    virtual const wchar_t* Name() const = 0;
    virtual bool UsesThemeBackground() const { return false; }
    virtual bool IsPlugin() const { return false; }

    virtual void OnEnter(RenderContext& rc) { (void)rc; }
    virtual void OnExit() {}
    virtual void OnResize(RenderContext& rc) { (void)rc; }
    virtual void OnDeviceLost() {}
    virtual void OnThemeChanged(RenderContext& rc) { (void)rc; }

    virtual void Update(RenderContext& rc, const FrameState& fs) { (void)rc; (void)fs; }
    virtual void Draw(RenderContext& rc, const FrameState& fs) = 0;
    virtual void WarmUp(RenderContext& rc, double t) { (void)rc; (void)t; }
};
