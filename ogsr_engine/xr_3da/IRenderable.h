#pragma once

#include "render.h"

//////////////////////////////////////////////////////////////////////////
class ENGINE_API IRenderable
{
public:
    struct
    {
        Fmatrix xform{};
        IRenderVisual* visual{};
        IRender_ObjectSpecific* pROS{};
        bool pROS_Allowed{};
        bool force_near_projection{}; // force object rendering with small near values (like in HUD mode)
        bool invisible{}; // object should be invisible on the scene graph
        bool hud{}; // At the current moment, object is being rendered on HUD
        bool ui{}; // At the current moment, object is being rendered into a 3D model tile of the UI (CUIModels)
    } renderable;

public:
    IRenderable();
    virtual ~IRenderable();

    IRender_ObjectSpecific* renderable_ROS();

    virtual void renderable_Render(u32 context_id, IRenderable* root) = 0;
    virtual BOOL renderable_ShadowReceive() { return FALSE; };

    bool renderable_ForceNearProjection() const { return renderable.force_near_projection; }
    void renderable_ForceNearProjection(bool value) { renderable.force_near_projection = value; }
    bool renderable_Invisible() const { return renderable.invisible; }
    void renderable_Invisible(bool value) { renderable.invisible = value; }
    bool renderable_HUD() const  { return renderable.hud; }
    void renderable_HUD(bool value) { renderable.hud = value; }
    bool renderable_UI() const { return renderable.ui; }
    void renderable_UI(bool value) { renderable.ui = value; }

    virtual float GetHotness() { return 0.0; }
    virtual float GetTransparency() { return 0.0; }
};
