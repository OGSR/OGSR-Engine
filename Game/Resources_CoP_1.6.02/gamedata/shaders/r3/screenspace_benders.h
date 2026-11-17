/**
 * @ Version: SCREEN SPACE SHADERS - UPDATE 15.4
 * @ Description: Interactive bushes: actors and explosions (benders) push tree branches / bushes aside
 * @ Author: https://www.moddb.com/members/ascii1457
 * @ Mod: https://www.moddb.com/mods/stalker-anomaly/addons/screen-space-shaders
 */

// One copy for the branch G-buffer VS and the tree shadow VS, so a pushed branch casts its shadow where it is drawn
// (agent/render_PLAN_alpha_test.md A7). The push of all benders comes from the bend map (screenspace_benders_map.h, render_PLAN_bend_map.md;
// the SSS per-vertex loop was replaced in B4 / B5); r_dsgraph_render_graph_static marks both maps empty in the shadow maps of sun cascades 1-2
// and the rain map (farther than the benders reach)
#if (defined(SSFX_WIND_ISGRASS) && defined(SSFX_INTER_GRASS)) || (!defined(SSFX_WIND_ISGRASS) && defined(SSFX_INTER_BRANCHES))
#include "screenspace_benders_map.h"

// w_pos: world position after the wind; pos_y: before it; tc_y: bushes limit the displacement by the texture v instead of the height
float4 tree_benders(float4 w_pos, float pos_y, float tc_y, const bool old)
{
    const bender_push bp = bender_sample(float3(w_pos.x, pos_y, w_pos.z), old);
    const float f = bp.height * (1.0f - tc_y);
    w_pos.xz += bp.xz * 2.25f * f; // Horizontal
    w_pos.y -= bp.down * 0.67f * f; // Vertical
    return w_pos;
}
#else
float4 tree_benders(float4 w_pos, float pos_y, float tc_y, const bool old) { return w_pos; }
#endif