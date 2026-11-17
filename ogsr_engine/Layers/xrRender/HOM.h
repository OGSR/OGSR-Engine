// HOM.h: interface for the CHOM class.
//
//////////////////////////////////////////////////////////////////////
#pragma once

#include "../../xr_3da/IGame_Persistent.h"
#include "occRasterizer.h"
#include "dxUIShader.h"

class CHOM
{
    xrXRC xrc;
    CDB::MODEL* m_pModel{};
    occTri* m_pTris{};

    // Built by DispatchRender (static-pass task) while other tasks test against the previous frame's result (details, lights, dynamic objects).
    // Each frame builds into the slot nobody reads and publishes it in one atomic store, so a test always gets a matching camera and depth.
    // A reader keeps its slot until the next-but-one build, i.e. for a whole frame
    struct result
    {
        Fmatrix xform_01; // world -> [0..1] occlusion viewport of the frame's camera
        occDepthLevel depth;
    };
    result m_results[2]{};
    std::atomic<const result*> m_current{};

    Fmatrix m_xform; // world -> occlusion raster, used while building only

    u32 VisibleTriangleCount{};
    u32 FrustumTriangleCount{};
    std::atomic<u32> CulledOutCount{}; // tested from several tasks

    // rs_dbg_hom_draw. Created while a level is loaded, released in Unload: CHOM lives in the global CRender, which is destroyed after the resource manager
    std::unique_ptr<dxUIShader> m_dbg_shader;

    void Render_DB(CFrustum& base, Fmatrix& xform_01);
    void dbg_draw_depth(const result& r);

public:
    void Load();
    void Unload();

    void DispatchRender();

    bool visible(vis_data& vis);
    bool visible(sPoly& P) const;

    bool Allowed() const { return !ps_r2_ls_flags_ext.test(R2FLAGEXT_DISABLE_HOM) && m_pModel; }

    CHOM() = default;
    ~CHOM() = default;

    // rs_dbg_hom_draw overlay. Called at the end of CRender::Render: on top of the world, under the UI, and in screenshots
    void dbg_render();

    void stats();
};
