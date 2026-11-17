#include "stdafx.h"
#include "flod.h"

#include "../../xr_3da/igame_persistent.h"
#include "../../xr_3da/environment.h"

#include <execution>

// #define LODS_CALC_LOGGING

extern float r_ssaLOD_A;
extern float r_ssaLOD_B;

namespace
{
constexpr u32 shid = 4; // l_special;
constexpr u32 uiVertexPerImposter = 4;

void calc_lod(R_dsgraph::_LodItem& P, float ssaRange)
{
    // sort out redundancy
    if (!P.pVisual)
        return;

    P.E = &*P.pVisual->shader->E[shid];

    // calculate alpha
    const float ssaDiff = P.ssa - r_ssaLOD_B;
    const float scale = ssaDiff / ssaRange;
    int iA = iFloor((1 - scale) * 255.f);
    const u32 uA = static_cast<u32>(clampr(iA, 0, 255));

    FLOD* lodV = smart_cast<FLOD*>(P.pVisual);
    auto& vis_data = lodV->getVisData();

    // calculate direction and shift
    Fvector Ldir, shift;
    Ldir.sub(vis_data.sphere.P, Device.vCameraPosition).normalize();
    shift.mul(Ldir, -.5f * vis_data.sphere.R);

    // gen geometry
    FLOD::_face* facets = lodV->facets;
    svector<std::pair<float, u32>, 8> selector;
    for (u32 s = 0; s < 8; s++)
        selector.push_back(mk_pair(Ldir.dotproduct(facets[s].N), s));
    std::sort(selector.begin(), selector.end(), [](auto& _1, auto& _2) { return _1.first < _2.first; });

    const float dot_best = selector[selector.size() - 1].first;
    const float dot_next = selector[selector.size() - 2].first;
    const float dot_next_2 = selector[selector.size() - 3].first;

    const u32 id_best = selector[selector.size() - 1].second;
    const u32 id_next = selector[selector.size() - 2].second;

    // Now we have two "best" planes, calculate factor, and approx normal
    // Equal dots (e.g. camera right above the group) would divide by zero: use the best facet only
    const float fA = dot_best, fB = dot_next, fC = dot_next_2;
    const float spread = fA - fC;
    const float alpha = spread > EPS ? 0.5f + 0.5f * (1 - (fB - fC) / spread) : 1.f;

    int iF = iFloor(alpha * 255.5f);
    const u32 uF = static_cast<u32>(clampr(iF, 0, 255));

    P.uA = uA;
    P.uF = uF;

    P.FA = &facets[id_best];
    P.FB = &facets[id_next];

    P.shift = shift;
}

void fill_lod(const R_dsgraph::_LodItem& P, FLOD::_hw* V)
{
    const FLOD::_face& FA = *P.FA;
    const FLOD::_face& FB = *P.FB;

    constexpr int vid[uiVertexPerImposter] = {3, 0, 2, 1};
    for (const int id : vid)
    {
        V->p0.add(FB.v[id].v, P.shift);
        V->p1.add(FA.v[id].v, P.shift);
        V->n0 = FB.N;
        V->n1 = FA.N;
        V->sun_af = color_argb(P.uF, FB.v[id].c_sun, FA.v[id].c_sun, P.uA);
        V->t0 = FB.v[id].t;
        V->t1 = FA.v[id].t;
        V->rgbh0 = FB.v[id].c_rgb_hemi;
        V->rgbh1 = FA.v[id].c_rgb_hemi;
        V++;
    }
}
} // namespace

// Everything but the draws: per impostor facets and alpha, the sort, the vertices. Runs in a task started by the static build of the main view
// (render_main::calculate_static), so the main thread only copies the vertices and draws; r_dsgraph_render_lods does it inline if that did not happen.
void R_dsgraph_structure::r_dsgraph_prepare_lods()
{
    ZoneScoped;

    lods_vertices.clear();
    lods_prepared = true;

    if (lstLODs.empty())
        return;

    if (ps_r2_ls_flags_ext.test(R2FLAGEXT_DISABLE_STATIC_LOD_TEXTURES))
    {
        lstLODs.clear();
        return;
    }

    float ssaRange = r_ssaLOD_A - r_ssaLOD_B;
    ssaRange = std::max(ssaRange, EPS_S);

    const bool need_mt = ps_r2_ls_flags.test(R2FLAG_EXP_MT_LODS) && lstLODs.size() > 500;

    {
        ZoneScopedN("calculate");
        ZoneValue(lstLODs.size());

#ifdef LODS_CALC_LOGGING
        CTimer TT;
        TT.Start();
#endif
        if (need_mt)
        {
            std::for_each(std::execution::par_unseq, lstLODs.begin(), lstLODs.end(), [ssaRange](auto& item) { calc_lod(item, ssaRange); });
        }
        else
        {
            for (auto& P : lstLODs)
                calc_lod(P, ssaRange);
        }
#ifdef LODS_CALC_LOGGING
        Msg("~~[%s] %s calculate [%u] lods time=[%f] ms", __FUNCTION__, need_mt ? "MT" : "", lstLODs.size(), TT.GetElapsed_ms_total());
#endif
    }

    // The list is in traversal order: group impostors by shader element so each one is a single run (one draw per batch),
    // and larger ssa (closer / bigger) first inside a run for early-Z
    {
        ZoneScopedN("sort");

        std::sort(lstLODs.begin(), lstLODs.end(), [](const R_dsgraph::_LodItem& a, const R_dsgraph::_LodItem& b) {
            if (a.E != b.E)
                return a.E < b.E;
            return a.ssa > b.ssa;
        });
    }

    {
        ZoneScopedN("vertices");

        lods_vertices.resize(lstLODs.size() * uiVertexPerImposter);

        FLOD::_hw* const V = lods_vertices.data();
        const R_dsgraph::_LodItem* const first = lstLODs.data();

#ifdef LODS_CALC_LOGGING
        CTimer TT;
        TT.Start();
#endif
        if (need_mt)
        {
            std::for_each(std::execution::par_unseq, lstLODs.begin(), lstLODs.end(), [V, first](const auto& item) { fill_lod(item, V + (&item - first) * uiVertexPerImposter); });
        }
        else
        {
            for (const auto& P : lstLODs)
                fill_lod(P, V + (&P - first) * uiVertexPerImposter);
        }
#ifdef LODS_CALC_LOGGING
        Msg("~~[%s] %s fill [%u] lods time=[%f] ms", __FUNCTION__, need_mt ? "MT" : "", lstLODs.size(), TT.GetElapsed_ms_total());
#endif
    }
}

void R_dsgraph_structure::r_dsgraph_render_lods()
{
    ZoneScoped;

    PIX_EVENT_CTX(cmd_list, dsgraph_render_lods);

    if (!lods_prepared)
        r_dsgraph_prepare_lods();

    lods_prepared = false;

    if (lstLODs.empty())
        return;

    VERIFY(lods_vertices.size() == lstLODs.size() * uiVertexPerImposter);

    FLOD* firstV = smart_cast<FLOD*>(lstLODs[0].pVisual);
    const u32 stride = firstV->geom->vb_stride;
    R_ASSERT(stride == sizeof(FLOD::_hw));

    // One batch must fit the dynamic VB and QuadIB: a draw past the end of QuadIB reads index 0 and the extra quads collapse to nothing
    const u32 uiImpostersFit = std::min(RImplementation.Vertex.GetSize() / (stride * uiVertexPerImposter), CRender::QuadIB_quads_max);

    {
        ZoneScopedN("render");

        const u32 total = static_cast<u32>(lstLODs.size());
        for (u32 base = 0; base < total;)
        {
            const u32 batch = std::min(total - base, uiImpostersFit);

            // *** Fill VB (vertices built by r_dsgraph_prepare_lods)
            u32 vOffset;
            void* V = RImplementation.Vertex.Lock(batch * uiVertexPerImposter, stride, vOffset);
            CopyMemory(V, lods_vertices.data() + base * uiVertexPerImposter, batch * uiVertexPerImposter * sizeof(FLOD::_hw));

            RImplementation.Vertex.Unlock(batch * uiVertexPerImposter, stride);

            // *** Render: one draw per run of consecutive impostors with the same shader element
            cmd_list.set_xform_world(Fidentity);
            for (u32 uiPass = 0; uiPass < SHADER_PASSES_MAX; ++uiPass)
            {
                for (u32 start = 0; start < batch;)
                {
                    ShaderElement* E = lstLODs[base + start].E;

                    u32 end = start + 1;
                    while (end < batch && lstLODs[base + end].E == E)
                        ++end;

                    const u32 p_count = end - start;
                    if (uiPass < E->passes.size())
                    {
                        cmd_list.set_Element(E, uiPass);
                        cmd_list.set_Geometry(firstV->geom);
                        cmd_list.Render(D3DPT_TRIANGLELIST, vOffset + start * uiVertexPerImposter, 0, uiVertexPerImposter * p_count, 0, 2 * p_count);
                        cmd_list.stat.r.s_flora_lods.add(uiVertexPerImposter * p_count);
                    }

                    start = end;
                }
            }

            base += batch;
        }
    }

    lstLODs.clear();
}