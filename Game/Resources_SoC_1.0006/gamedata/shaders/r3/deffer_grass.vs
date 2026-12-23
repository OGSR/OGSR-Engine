#define SSFX_WIND_ISGRASS

#include "common.h"
#include "check_screenspace.h"

#include "grass_vs_common.h"

v2p_grass main(v_detail v)
{
    const float3x4 m_xform = float3x4(v.m0, v.m1, v.m2);
    const float hemi = v.consts.x;
    const float alpha = v.consts.y;
    const bool use_wave = v.consts.z == 0.f;
    const float3 data = v.tnorm.xyz; // Terrain Normal [xyz]

    return grass_vs(m_xform, v.pos, v.misc, hemi, alpha, use_wave, data);
}
