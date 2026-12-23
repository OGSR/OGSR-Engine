// GPU grass (grass_gpu.h): deffer_grass.vs for the blades of a list of the cull, one instance each (the input assembler reads it)
#define SSFX_WIND_ISGRASS

#include "common.h"
#include "check_screenspace.h"

#include "grass_vs_common.h"
#include "grass_gpu.h"

cbuffer grass_gpu_draw
{
    float4 gg_draw; // flags (1: no waving, 2: cards, the far blades as one quad facing the camera), 1 / the near distance (0: no widening), the model's largest
                    // scale (with r__detail_scale), -
    float4 gg_draw_eye; // the camera of the cull, -
    float4 gg_light; // shadow of a light: its position, squared range (w <= 0: no light)
}

struct v_grass_gpu
{
    float4 pos : POSITION; // the vertex of the model or of its card: (float,float,float,1)
    float4 misc : NORMAL; // (u,v,-,1)
    float3 b_pos : COLOR0; // the instance (GG_INSTANCE): the ground point
    uint2 b_data : COLOR1; // hemi, yaw, scale (of gg_draw.z); the ground normal
};

// The shadow maps (deffer_grass_gpu_depth.vs) need where the blade is only
#ifdef GG_DEPTH
struct v2p_grass_gpu
{
    float2 tcdh : TEXCOORD0;
    float4 hpos : SV_Position;
};
#else
#define v2p_grass_gpu v2p_grass
#endif

v2p_grass_gpu main(v_grass_gpu v)
{
    float scale = gg_draw.z * float(v.b_data.x >> 18) * (1.0 / 16383.0);

    // Out of the light's range: a point, nothing drawn
    const float3 to_light = v.b_pos - gg_light.xyz;
    if (gg_light.w > 0 && dot(to_light, to_light) > gg_light.w)
        scale = 0;

    // The frame of CDetailManager::cache_Decompress: up = the ground normal when aligned (ssfx_terrain_grass_align), a random yaw around it;
    // a card faces the camera, in the shadow map of a light the light
    const uint flags = (uint)gg_draw.x;
    const float3 n = gg_unpack_normal(v.b_data.y);
    const float3 J = grass_align ? n : float3(0, 1, 0);
    const float3 to_eye = gg_draw_eye.xyz - v.b_pos;
    float3 X, Z;
    if (flags & 2)
    {
        const float3 to_viewer = gg_light.w > 0 ? gg_light.xyz - v.b_pos : to_eye;
        Z = normalize(to_viewer - J * dot(to_viewer, J));
        X = cross(J, Z);
    }
    else
    {
        const float3 T0 = abs(J.x) >= abs(J.y) ? float3(-J.z, 0, J.x) * rsqrt(J.x * J.x + J.z * J.z) : float3(0, J.z, -J.y) * rsqrt(J.y * J.y + J.z * J.z);
        const float3 B0 = cross(T0, J);
        float s, c;
        sincos(float((v.b_data.x >> 8) & 1023) * (6.28318530 / 1024.0), s, c);
        X = c * T0 - s * B0;
        Z = s * T0 + c * B0;
    }
    // Beyond the near distance a blade stands for (d / near)^2 cells: wider as d / near (GG_WIDEN), the cover does not fade with the thinning
    const float d = length(to_eye);
    const float widen = clamp(d * gg_draw.y, 1.0, GG_WIDEN);
    const float3 I = X * (scale * widen);
    const float3 K = Z * (scale * widen);
    const float3 Js = J * scale;

    const float3x4 m_xform = float3x4(
        float4(I.x, Js.x, K.x, v.b_pos.x),
        float4(I.y, Js.y, K.y, v.b_pos.y),
        float4(I.z, Js.z, K.z, v.b_pos.z));

    const v2p_grass g = grass_vs(m_xform, v.pos, v.misc, float(v.b_data.x & 255) * (1.0 / 255.0), 1.0, !(flags & 1), n);

#ifdef GG_DEPTH
    v2p_grass_gpu O;
    O.tcdh = g.tcdh;
    O.hpos = g.hpos;
    return O;
#else
    return g;
#endif
}
