#include "stdafx.h"

#include "../../xr_3da/render.h"
#include "../../xr_3da/CustomHUD.h"

#include "FBasicVisual.h"
#include "HUDInitializer.h"

extern float psHUD_FOV;
extern float ps_r__LOD_k;

using namespace R_dsgraph;

void R_dsgraph_structure::r_dsgraph_render_graph_static(const u32 _priority, const bool skip_tree_branches)
{
    Device.Statistic->RenderDUMP.Begin();

    cmd_list.set_xform_world(Fidentity);

    // **************************************************** NORMAL
    {
        ZoneScopedN("dsgraph_render_static");

        PIX_EVENT_CTX(cmd_list, dsgraph_render_static);

        // Render several passes
        for (u32 iPass = 0; iPass < SHADER_PASSES_MAX; ++iPass)
        {
            auto& map = mapNormalPasses[_priority][iPass];

            if (map.empty())
                continue;

            ID3DState* state{};
            STextureList* textures{};

            normalSorted.reserve(map.size());
            for (auto it = map.cbegin(); it != map.cend(); ++it)
            {
                normalSorted.push_back(it);
            }

            std::ranges::sort(normalSorted, [](const auto& a, const auto& b) { return a->second.ssa > b->second.ssa; });

            for (auto& it : normalSorted)
            {
                if (it->second.items->empty() && it->second.trees->empty())
                    continue;

                cmd_list.set_VS(it->first->vs);
                cmd_list.set_GS(it->first->gs);
                cmd_list.set_PS(it->first->ps);
                cmd_list.set_HS(it->first->hs);
                cmd_list.set_DS(it->first->ds);

                cmd_list.set_Constants(it->first->constants);
                if (it->first->state._get()->state != state)
                {
                    cmd_list.set_States(state = it->first->state._get()->state);
                }
                if (it->first->T._get() != textures)
                {
                    cmd_list.set_Textures(textures = it->first->T._get());
                    cmd_list.apply_lmaterial();
                }

                const mapNormalItems& items = it->second;

                auto& normal_items = *items.items;
                // sort by SSA
                std::ranges::sort(normal_items, [](const auto& lhs, const auto& rhs) {
                    return lhs.ssa > rhs.ssa;
                });
                for (const auto& item : normal_items)
                {
                    const float lod = calcLOD(item.ssa);
                    cmd_list.lod.set_lod(lod);

                    {
                        ZoneScopedN("render_static_visual");

                        item.pVisual->Render(cmd_list, clampr(1.f - (1.f - lod) * ps_r__LOD_k, 0.01f, 1.f), phase != CRender::PHASE_NORMAL);
                    }
                }

                if (!items.trees->empty())
                {
                    if (ps_r2_ls_flags_ext.test(R2FLAGEXT_SSFX_INTER_BRANCHES))
                    {
                        // The branch VS (G-buffer and shadow, render_PLAN_alpha_test.md A7) bend from the bend map (render_PLAN_bend_map.md).
                        // Only sun cascade 0 (the nearest) and local lights get it: benders are actors near the camera, the far cascades and
                        // the rain map draw millions of tree vertices and would not show the bending (both maps marked empty, no fetches)
                        // SIMP: для теней отключено! В новом dx12 рендере уже пусть отсекается по каскадно, тут не не вижу смысла возиться.
                        const bool far_smap = phase != CRender::PHASE_NORMAL; /*phase != CRender::PHASE_NORMAL && (sun_cascade > 0 || skip_tree_branches);*/

                        constexpr const char* bm_cur{"bm_cur"}, *bm_old{"bm_old"};
                        Fvector4 cur{}, old{};
                        if (!far_smap)
                            RImplementation.Target->benders_map_constants(cur, old);
                        cmd_list.set_c(bm_cur, cur);
                        cmd_list.set_c(bm_old, old);
                    }

                    const float lod = 1.f; // fixed lod for shaders
                    cmd_list.lod.set_lod(lod);

                    for (const auto& tree : *items.trees)
                    {
                        {
                            ZoneScopedN("render_static_visual_trees");

                            if (skip_tree_branches && tree.second.pVisual->GetShaderFlags(SE_R2_SHADOW).bTreeBranch)
                                continue;

                            tree.second.pVisual->RenderInstanced(cmd_list, tree.second.data);
                        }
                    }
                }

                items.items->clear();
                items.trees->clear();
            }
            normalSorted.clear();
            map.clear();
        }
    }
}

void R_dsgraph_structure::r_dsgraph_render_graph_dynamic(u32 _priority)
{
    // **************************************************** MATRIX
    // Perform sorting based on ScreenSpaceArea
    // Sorting by SSA and changes minimizations
    {
        ZoneScopedN("dsgraph_render_dynamic");

        PIX_EVENT_CTX(cmd_list, dsgraph_render_dynamic);

        // Render several passes
        for (u32 iPass = 0; iPass < SHADER_PASSES_MAX; ++iPass)
        {
            auto& map = mapMatrixPasses[_priority][iPass];

            ID3DState* state{};
            STextureList* textures{};

            for (const auto& it : map)
            {
                if (it.second.items->empty())
                    continue;

                // cmd_list.set_Pass(it->first);

                cmd_list.set_VS(it.first->vs);
                cmd_list.set_GS(it.first->gs);
                cmd_list.set_PS(it.first->ps);
                cmd_list.set_HS(it.first->hs);
                cmd_list.set_DS(it.first->ds);

                cmd_list.set_Constants(it.first->constants);
                if (it.first->state._get()->state != state)
                {
                    cmd_list.set_States(state = it.first->state._get()->state);
                }
                if (it.first->T._get() != textures)
                {
                    cmd_list.set_Textures(textures = it.first->T._get());
                    cmd_list.apply_lmaterial();
                }

                const mapMatrixItems& items = it.second;
                for (auto& item : *items.items)
                {
                    // The near-camera override must not replace a shadow light's projection
                    // or viewport, which subsequent casters and details also inherit.
                    const bool need_near_projection = phase == CRender::PHASE_NORMAL && item.pObject && item.pObject->renderable_ForceNearProjection();

                    if (need_near_projection)
                    {
                        cmd_list.set_xform_project(Device.mProjectNear);
                        RImplementation.rmNear(cmd_list);
                    }

                    cmd_list.set_xform_world(item.Matrix);
                    RImplementation.apply_object(cmd_list, item.pObject, phase == CRender::PHASE_NORMAL);
                    cmd_list.apply_lmaterial();

                    const float lod = calcLOD(item.ssa);
                    cmd_list.lod.set_lod(lod);
                    item.pVisual->Render(cmd_list, lod, phase != CRender::PHASE_NORMAL);

                    if (need_near_projection)
                    {
                        cmd_list.set_xform_project(Device.mProject);
                        RImplementation.rmNormal(cmd_list);
                    }
                }
                items.items->clear();
            }
            map.clear();
        }
    }

    Device.Statistic->RenderDUMP.End();
}

void R_dsgraph_structure::r_dsgraph_render_graph(const u32 _priority, const bool skip_tree_branches)
{    
    PIX_EVENT_CTX(cmd_list, dsgraph_render_graph);

    r_dsgraph_render_graph_static(_priority, skip_tree_branches);
    r_dsgraph_render_graph_dynamic(_priority);
}

namespace
{
template <class T>
void render_item(u32 context_id, const T& item)
{
    auto& dsgraph = RImplementation.get_context(context_id);

    dxRender_Visual* V = item.second.pVisual;
    VERIFY(V && V->shader._get());

    dsgraph.cmd_list.set_Element(item.second.se);

    dsgraph.cmd_list.set_xform_world(item.second.Matrix);
    RImplementation.apply_object(dsgraph.cmd_list, item.second.pObject, dsgraph.phase == CRender::PHASE_NORMAL);
    dsgraph.cmd_list.apply_lmaterial();

    // Change culling mode if HUD meshes were flipped
    // if (cullMode != CULL_NONE)
    //{
    //     cmd_list.set_CullMode(cullMode == CULL_CW ? CULL_CCW : CULL_CW);
    // }

    // item.first is the sort key (squared distance), the item keeps its SSA
    const float lod = calcLOD(item.second.ssa);
    dsgraph.cmd_list.lod.set_lod(lod); // !!!
    V->Render(dsgraph.cmd_list, lod, dsgraph.phase != CRender::PHASE_NORMAL);
}

template <class T>
ICF void sort_front_to_back_render_and_clean(u32 context_id, T& vec)
{
    vec.traverse_left_right(context_id, render_item);
    vec.clear();
}

template <class T>
ICF void sort_back_to_front_render_and_clean(u32 context_id, T& vec)
{
    vec.traverse_right_left(context_id, render_item);
    vec.clear();
}

void render_large_map(const u32 context_id, mapSortedLarge_T& map)
{
    auto& dsgraph = RImplementation.get_context(context_id);

    ID3DState* state{};
    STextureList* textures{};

    for (const auto& it : map)
    {
        if (it.second.items->empty())
            continue;

        // cmd_list.set_Pass(it->first);

        dsgraph.cmd_list.set_VS(it.first->vs);
        dsgraph.cmd_list.set_GS(it.first->gs);
        dsgraph.cmd_list.set_PS(it.first->ps);
        dsgraph.cmd_list.set_HS(it.first->hs);
        dsgraph.cmd_list.set_DS(it.first->ds);

        dsgraph.cmd_list.set_Constants(it.first->constants);
        if (it.first->state._get()->state != state)
        {
            dsgraph.cmd_list.set_States(state = it.first->state._get()->state);
        }
        if (it.first->T._get() != textures)
        {
            dsgraph.cmd_list.set_Textures(textures = it.first->T._get());
            dsgraph.cmd_list.apply_lmaterial();
        }

        const mapMatrixItems& items = it.second;
        for (auto& item : *items.items)
        {
            dsgraph.cmd_list.set_xform_world(item.Matrix);
            RImplementation.apply_object(dsgraph.cmd_list, item.pObject, dsgraph.phase == CRender::PHASE_NORMAL);
            dsgraph.cmd_list.apply_lmaterial();

            const float lod = calcLOD(item.ssa);
            dsgraph.cmd_list.lod.set_lod(lod);
            item.pVisual->Render(dsgraph.cmd_list, lod, dsgraph.phase != CRender::PHASE_NORMAL);
        }
        items.items->clear();
    }
    map.clear();
}
} // namespace

//////////////////////////////////////////////////////////////////////////
// HUD render
void R_dsgraph_structure::r_dsgraph_render_hud()
{
    if (!mapHUD.empty())
    {
        ZoneScoped;

        PIX_EVENT_CTX(cmd_list, dsgraph_render_hud);

        CHUDTransformHelper initializer(cmd_list, true, true);

        RImplementation.rmNear(cmd_list);

        sort_front_to_back_render_and_clean(context_id, mapHUD);

        RImplementation.rmNormal(cmd_list);
    }
}

void R_dsgraph_structure::r_dsgraph_render_hud_scope_depth()
{
    if (!mapScopeHUD.empty())
    {
        ZoneScoped;

        PIX_EVENT_CTX(cmd_list, dsgraph_render_hud_scope_depth);

        CHUDTransformHelper initializer(cmd_list, true, true);

        RImplementation.rmNormal(cmd_list);

        sort_front_to_back_render_and_clean(context_id, mapScopeHUD);
    }
}

void R_dsgraph_structure::r_dsgraph_render_hud_ui()
{
    ZoneScoped;

    PIX_EVENT_CTX(cmd_list, dsgraph_render_hud_ui);

    CHUDTransformHelper initializer(cmd_list,true, true);

    RImplementation.rmNear(cmd_list);
    g_hud->RenderActiveItemUI();
    RImplementation.rmNormal(cmd_list);
}

// 3D models in UI (CUIModels::render): the tile's G-buffer (0) and forward (1) passes, then its strict sorted elements
void R_dsgraph_structure::r_dsgraph_render_ui(const u32 _priority)
{
    PIX_EVENT_CTX(cmd_list, r_dsgraph_render_ui);

    if (!mapUI[_priority].empty())
    {
        sort_front_to_back_render_and_clean(context_id, mapUI[_priority]);
    }
}

void R_dsgraph_structure::r_dsgraph_render_ui_sorted_emissive()
{
    PIX_EVENT_CTX(cmd_list, r_dsgraph_render_ui_sorted_emissive);

    if (!mapUISorted.empty())
    {
        sort_back_to_front_render_and_clean(context_id, mapUISorted);
    }
}

//////////////////////////////////////////////////////////////////////////
// strict-sorted render
void R_dsgraph_structure::r_dsgraph_render_sorted()
{
    ZoneScoped;

    if (!mapSorted.empty())
    {
        PIX_EVENT_CTX(cmd_list, dsgraph_render_sorted);

        sort_back_to_front_render_and_clean(context_id, mapSorted);
    }

    if (!mapHUDSorted.empty())
    {
        PIX_EVENT_CTX(cmd_list, dsgraph_render_hud_sorted);

        CHUDTransformHelper initializer(cmd_list,true, true);

        RImplementation.rmNear(cmd_list);

        sort_back_to_front_render_and_clean(context_id, mapHUDSorted);

        RImplementation.rmNormal(cmd_list);
    }
}

//////////////////////////////////////////////////////////////////////////
// strict-sorted render
void R_dsgraph_structure::r_dsgraph_render_scope_sorted(const bool upscaled)
{
    ZoneScoped;

    PIX_EVENT_CTX(cmd_list, dsgraph_render_scope_sorted);

    CHUDTransformHelper initializer(cmd_list, true, true);

    RImplementation.rmNear(cmd_list);

    sort_back_to_front_render_and_clean(context_id, upscaled ? mapScopeHUDSorted2 : mapScopeHUDSorted);

    RImplementation.rmNormal(cmd_list);
}

//////////////////////////////////////////////////////////////////////////
// strict-sorted render
void R_dsgraph_structure::r_dsgraph_render_emissive(bool clear)
{
    ZoneScoped;

    if (!mapEmissive.empty())
    {
        PIX_EVENT_CTX(cmd_list, dsgraph_render_emissive);

        // sort_front_to_back_render_and_clean(context_id, mapEmissive);
        mapEmissive.traverse_left_right(context_id, render_item);
        if (clear)
            mapEmissive.clear();
    }

    if (!mapHUDEmissive.empty())
    {
        PIX_EVENT_CTX(cmd_list, dsgraph_render_hud_emissive);

        CHUDTransformHelper initializer(cmd_list, true, true);

        RImplementation.rmNear(cmd_list);

        //sort_front_to_back_render_and_clean(context_id, mapHUDEmissive);
        mapHUDEmissive.traverse_left_right(context_id, render_item);
        if (clear)
            mapHUDEmissive.clear();

        RImplementation.rmNormal(cmd_list);
    }
}

//////////////////////////////////////////////////////////////////////////
// strict-sorted render
void R_dsgraph_structure::r_dsgraph_render_wmarks()
{
    if (!mapWmark.empty())
    {
        ZoneScoped;

        PIX_EVENT_CTX(cmd_list, dsgraph_render_wmarks);

        // Sorted (back to front)
        sort_front_to_back_render_and_clean(context_id, mapWmark);
    }
}

//////////////////////////////////////////////////////////////////////////
// strict-sorted render
void R_dsgraph_structure::r_dsgraph_render_distort()
{
    ZoneScoped;

    PIX_EVENT_CTX(cmd_list, dsgraph_render_distort);

    // Sorted (back to front)
    render_large_map(context_id, mapDistort);
}
