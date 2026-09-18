#include "stdafx.h"

#include "../xrRender/dxRenderDeviceRender.h"

// Bend map (agent/render_PLAN_bend_map.md B2, 512 x 512 since B4): the grass / bush push of all benders on a 512 x 512 map over 96 m around the camera, filled by one compute
// dispatch per frame (benders_map.cs) from grass_benders_gpu; the previous frame's map is kept for motion vectors. B2: filled and shown
// (r_benders_map_debug); read by the grass VS (B3) and the branch G-buffer / shadow VS (B4) instead of the per-vertex loop (gone in B5)
class BendersMapResources
{
public:
    static constexpr u32 size = 512;
    static constexpr float extent = 96.f; // m: covers the 45 m bender range (ssfx_grass_interactive.z) from the camera

    ref_rt map, aux, map_old, aux_old;
    ref_cs fill;
    ref_shader debug;

    Fvector4 origin{}, origin_old{}; // x, z of the map corner, reference height, texel size (bm_origin)
    bool cur_empty{true}, old_empty{true}; // the map / the previous map hold no bender (cleared)
    u32 count{}, count_old{}; // benders in the map / the previous map (debug view)

    const shared_str c_pos{"bm_pos"}, c_dir{"bm_dir"};
    static constexpr const char* c_setup{"bm_setup"}, *c_origin{"bm_origin"}, *c_debug{"bm_debug"};
};

void CRenderTarget::InitBendersMap()
{
    R_ASSERT(!m_benders);
    m_benders = xr_new<BendersMapResources>();
    auto& bm = *m_benders;

    bm.map.create(r2_RT_benders, bm.size, bm.size, DXGI_FORMAT_R16G16B16A16_FLOAT, 1, {CRT::CreateUAV});
    bm.aux.create(r2_RT_benders_aux, bm.size, bm.size, DXGI_FORMAT_R16G16B16A16_FLOAT, 1, {CRT::CreateUAV});
    bm.map_old.create(r2_RT_benders_old, bm.size, bm.size, DXGI_FORMAT_R16G16B16A16_FLOAT);
    bm.aux_old.create(r2_RT_benders_aux_old, bm.size, bm.size, DXGI_FORMAT_R16G16B16A16_FLOAT);
    //R_ASSERT(bm.map->has_UAV() && bm.aux->has_UAV());

    bm.fill = DEV->_CreateCS("benders_map");
    bm.debug.create("benders_map_debug");
}

void CRenderTarget::DestroyBendersMap()
{
    xr_delete(m_benders);
}

void CRenderTarget::phase_benders_map(CBackend& cmd_list)
{
    R_ASSERT(m_benders);
    auto& bm = *m_benders;

    const auto& g = grass_benders_gpu;
    const u32 count = (ps_r2_ls_flags_ext.test(R2FLAGEXT_SSFX_INTER_GRASS) || ps_r2_ls_flags_ext.test(R2FLAGEXT_SSFX_INTER_BRANCHES)) ? g.count : 0;

    // Nothing to bend now or in the previous frame: both maps are already cleared
    if (!count && bm.cur_empty && bm.old_empty)
        return;

    PIX_EVENT_CTX(cmd_list, phase_benders_map);

    HW.get_context(cmd_list.context_id)->CopyResource(bm.map_old->pSurface, bm.map->pSurface);
    HW.get_context(cmd_list.context_id)->CopyResource(bm.aux_old->pSurface, bm.aux->pSurface);

    bm.origin_old = bm.origin;
    bm.old_empty = bm.cur_empty;
    bm.count_old = bm.count;

    // Corner snapped to whole texels, so the map does not shimmer when the camera moves
    const float texel = bm.extent / bm.size;
    const Fvector& cam = Device.vCameraPosition;
    bm.origin.set(std::floor(cam.x / texel) * texel - bm.extent / 2.f, std::floor(cam.z / texel) * texel - bm.extent / 2.f, cam.y, texel);
    bm.cur_empty = !count;
    bm.count = count;

    cmd_list.set_CS(bm.fill);
    cmd_list.set_Constants(&bm.fill->constants);
    static_assert(GRASS_SHADER_DATA_COUNT <= 64, "benders_map.cs culls with one thread per bender in an 8 x 8 group (BM_MAX)");
    cmd_list.set_ConstantDirect(bm.c_pos, g.pos, sizeof g.pos);
    cmd_list.set_ConstantDirect(bm.c_dir, g.dir, sizeof g.dir);
    cmd_list.set_c(bm.c_setup, ps_ssfx_int_grass_params_1.x, ps_ssfx_int_grass_params_1.y, ps_ssfx_int_grass_params_1.z, static_cast<float>(count));
    cmd_list.set_c(bm.c_origin, bm.origin);
    cmd_list.set_CS_UAV(0, bm.map);
    cmd_list.set_CS_UAV(1, bm.aux);
    cmd_list.Dispatch(bm.size / 8, bm.size / 8, 1);
}

void CRenderTarget::benders_map_constants(Fvector4& cur, Fvector4& old) const
{
    cur.set(0.f, 0.f, 0.f, 0.f);
    old.set(0.f, 0.f, 0.f, 0.f);
    if (!m_benders)
        return;

    const auto& bm = *m_benders;
    if (!bm.cur_empty)
        cur.set(bm.origin.x, bm.origin.y, bm.origin.z, 1.f / bm.extent);
    if (!bm.old_empty)
        old.set(bm.origin_old.x, bm.origin_old.y, bm.origin_old.z, 1.f / bm.extent);
}

// Top left: the map, the previous map next to it (display size, after the post-process)
void CRenderTarget::phase_benders_map_debug(CBackend& cmd_list)
{
    if (!ps_r_benders_map_debug || !m_benders)
        return;

    PIX_EVENT_CTX(cmd_list, phase_benders_map_debug);

    auto& bm = *m_benders;
    const float side = std::floor(Device.dwHeight / 3.f), gap = 8.f;

    cmd_list.set_CullMode(CULL_NONE);
    cmd_list.set_Stencil(false);
    cmd_list.set_Geometry(TriangleGeom);

    for (u32 i = 0; i < 2; ++i)
    {
        cmd_list.SetViewport({gap + i * (side + gap), gap, side, side, 0.f, 1.f});
        cmd_list.set_Element(bm.debug->E[i]);
        cmd_list.set_c(bm.c_debug, static_cast<float>(ps_r_benders_map_debug), static_cast<float>(bm.size), static_cast<float>(i ? bm.count_old : bm.count), 0.f);
        cmd_list.Render(D3DPT_TRIANGLELIST, 0, 0, 3, 0, 1);
    }

    cmd_list.SetViewport({0.f, 0.f, static_cast<float>(Device.dwWidth), static_cast<float>(Device.dwHeight), 0.f, 1.f});
}
