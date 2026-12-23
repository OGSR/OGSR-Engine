#ifndef GRASS_VS_COMMON_H
#define GRASS_VS_COMMON_H

// The grass VS after the instance data is known: wind, the bend map, motion vectors. Shared by deffer_grass.vs (per-instance
// streams from the CPU) and deffer_grass_gpu.vs (the blade pool of the GPU grass, r__grass_gpu)

cbuffer dynamic_inter_grass
{
    uniform float m_taa_jitter_disable;
    uniform int grass_align;
}

#ifdef SSFX_WIND
#include "screenspace_wind.h"
#endif

#include "screenspace_benders.h"

struct v2p_grass
{
    float2 tcdh : TEXCOORD0; // Texture coordinates
    float4 position : TEXCOORD1; // position + hemi
    float4 N : TEXCOORD2; // Eye-space normal(for lighting)
    float4 hpos_curr : TEXCOORD8;
    float4 hpos_old : TEXCOORD9;
    float4 hpos : SV_Position;
};

// m_xform: model to world (scale included), vpos: model-space vertex (w = 1), misc: u, v, height fraction,
// data: the terrain normal
v2p_grass grass_vs(const float3x4 m_xform, const float4 vpos, const float4 misc, const float hemi, const float alpha, const bool use_wave, const float3 data)
{
    v2p_grass O;

    // Transform pos to world coords
    float3 P = mul(m_xform, vpos);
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

        // The previous frame is for the motion vectors only: not in the shadow maps (m_taa_jitter_disable)
        if (!m_taa_jitter_disable)
        {
            wind_setup wset_old = ssfx_wind_setup(true);
            float3 wind_result_old = ssfx_wind_grass(P.xyz, H, wset_old, true);
            w_pos_previous = float4(P.xyz + wind_result_old.xyz, 1);
        }
#endif

    // INTERACTIVE GRASS - SSS Update 15.4
    // https://www.moddb.com/mods/stalker-anomaly/addons/screen-space-shaders/
#ifdef SSFX_INTER_GRASS
        // The bend map (render_PLAN_bend_map.md B3, the per-vertex loop gone in B5): the push of all benders at once, limited by the blade height
        const bender_push bp = bender_sample(pos.xyz, false);
        pos.xz += bp.xz * 2.0f * bp.height * H;
        pos.y -= bp.down * 0.6f * bp.height * H;

        if (!m_taa_jitter_disable)
        {
            const bender_push bp_old = bender_sample(w_pos_previous.xyz, true);
            w_pos_previous.xz += bp_old.xz * 2.0f * bp_old.height * H;
            w_pos_previous.y -= bp_old.down * 0.6f * bp_old.height * H;
        }
#endif
    }

    // Use terrain normal [ c0.xyz ]
    float3 N = mul((float3x3)m_WV, data.xyz);

    O.N = float4(N, alpha);

    // Eye-space pos/normal

    // Simp: clamp перенес в двиг, потому тут закомментировано!
    /// hemi = clamp(hemi, 0.05f, 1.0f); // Some spots are bugged ( Full black ), better if we limit the value till a better solution. // Option -> v_hemi(N);

    float3 Pe = mul(m_V, pos);
    O.tcdh = misc.xyyy;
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

#endif
