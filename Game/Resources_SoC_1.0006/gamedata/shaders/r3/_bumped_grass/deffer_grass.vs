#define SSFX_WIND_ISGRASS

#include "common.h"
#include "check_screenspace.h"

cbuffer dynamic_inter_grass
{
    uniform float m_taa_jitter_disable;
    uniform int grass_align;
}

#ifdef SSFX_WIND
#include "screenspace_wind.h"
#endif

#include "screenspace_benders.h"

v2p_bumped main(v_detail v)
{
    v2p_bumped O;

    const float3x4 m_xform = float3x4(v.m0, v.m1, v.m2);
    const float hemi = v.consts.x;
    const float alpha = v.consts.y;
    const bool use_wave = v.consts.z == 0.f;
    const float3 data = v.tnorm.xyz; // Terrain Normal [xyz]

    // Transform pos to world coords
    float3 P = mul(m_xform, v.pos);
    float H = P.y - m_xform._24; // height of vertex

    // Force grass to go up
    P.xz = P.xz - 0.5f * data.xz * H * grass_align;

    float4 pos = float4(P.xyz, 1);
    float4 w_pos_previous = pos;
    if (use_wave)
    {
#ifdef SSFX_WIND
        wind_setup wset = ssfx_wind_setup();
        float3 wind_result = ssfx_wind_grass(P.xyz, H, wset);
        pos = float4(P.xyz + wind_result.xyz, 1);

        wind_setup wset_old = ssfx_wind_setup(true);
        float3 wind_result_old = ssfx_wind_grass(P.xyz, H, wset_old, true);
        w_pos_previous = float4(P.xyz + wind_result_old.xyz, 1);
#endif

    // INTERACTIVE GRASS - SSS Update 15.4
    // https://www.moddb.com/mods/stalker-anomaly/addons/screen-space-shaders/
#ifdef SSFX_INTER_GRASS
        // The bend map (render_PLAN_bend_map.md B3, the per-vertex loop gone in B5): the push of all benders at once, limited by the blade height
        const bender_push bp = bender_sample(pos.xyz, false);
        pos.xz += bp.xz * 2.0f * bp.height * H;
        pos.y -= bp.down * 0.6f * bp.height * H;

        const bender_push bp_old = bender_sample(w_pos_previous.xyz, true);
        w_pos_previous.xz += bp_old.xz * 2.0f * bp_old.height * H;
        w_pos_previous.y -= bp_old.down * 0.6f * bp_old.height * H;
#endif
    }

    // FLORA FIXES & IMPROVEMENTS - SSS Update 22
    // https://www.moddb.com/mods/stalker-anomaly/addons/screen-space-shaders/

    // Use terrain normal [ c0.xyz ]
    float3 N = mul((float3x3)m_WV, data.xyz);

    float3x3 xform = 0;

    // Normal
    xform[0].z = N.x;
    xform[1].z = N.y;
    xform[2].z = N.z;

    // Alpha here
    xform[0].x = alpha;

    // Feed this transform to pixel shader
    O.M1 = xform[0];
    O.M2 = xform[1];
    O.M3 = xform[2];

    // Eye-space pos/normal

    // Simp: clamp перенес в двиг, потому тут закомментировано!
    /// hemi = clamp(hemi, 0.05f, 1.0f); // Some spots are bugged ( Full black ), better if we limit the value till a better solution. // Option -> v_hemi(N);

    float3 Pe = mul(m_V, pos);
    O.tcdh = v.misc.xyyy;
    O.hpos = mul(m_VP, pos);

    /////////////
    O.hpos_old = mul(m_VP_old, w_pos_previous);
    O.hpos_curr = O.hpos;
    if (!m_taa_jitter_disable)
    { // Disable for shadows generation
        O.hpos.xy = get_taa_jitter(O.hpos);
    }
    /////////////

    O.position = float4(Pe, hemi);

    return O;
}
