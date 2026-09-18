/**
 * @ Version: SCREEN SPACE SHADERS - UPDATE 19
 * @ Description: Trees - Shadows
 * @ Modified time: 2023-12-16 13:42
 * @ Author: https://www.moddb.com/members/ascii1457
 * @ Mod: https://www.moddb.com/mods/stalker-anomaly/addons/screen-space-shaders
 */

#include "common.h"
#include "check_screenspace.h"

#ifdef SSFX_WIND
#include "screenspace_wind.h"
#endif

//#include "screenspace_benders.h"

#ifdef USE_AREF
v2p_shadow_direct_aref main(v_tree I)
#else
v2p_shadow_direct main(v_tree I)
#endif
{
    float3x4 m_xform = float3x4(I.m0, I.m1, I.m2);
    float4 consts = I.consts;

#ifdef USE_AREF
    v2p_shadow_direct_aref O;
    float2 tc = (I.tc * consts).xy;
    O.tc0 = tc;
#else
    v2p_shadow_direct O;
#endif

    // Transform to world coords
    float3 pos = mul(m_xform, I.P);
    float H = pos.y - m_xform._24; // height of vertex (scaled, rotated, etc.)
    float3 wind_result = 0;

#if defined(SSFX_WIND) && !defined(DISABLE_WIND)
#ifdef USE_AREF
    wind_result = ssfx_wind_tree_branches(m_xform, pos, H, tree_flex_v(tc.y, H, I.ext.x), ssfx_wind_setup());
#else
    wind_result.xz = ssfx_wind_tree_trunk(m_xform, pos, H, ssfx_wind_setup()).xy;
#endif
#endif

    float4 f_pos = float4(pos.xyz + wind_result.xyz, 1);
/* //В движке отключено для теней
#if defined(USE_AREF) && defined(SSFX_INTER_BRANCHES)
    // branches / bushes: the same bending by actors as their G-buffer VS (deffer_tree_branch_*), so the shadow follows the drawn branch
    f_pos = tree_benders(f_pos, pos.y, tree_flex_v(tc.y, H, I.ext.x), false);
#endif
*/
    O.hpos = mul(m_VP, f_pos);

#ifndef USE_HWSMAP
    O.depth = O.hpos.z;
#endif
    return O;
}
