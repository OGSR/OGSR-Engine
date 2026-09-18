// Bend map read (agent/render_PLAN_bend_map.md 2.4): the push of all benders at a world position, from the top-down map benders_map.cs fills each
// frame around the camera, instead of the SSS 15.4 loop over the benders per vertex (removed in B5; "the loop" below). Set by the engine per pass (CRenderTarget::benders_map_constants):
// bm_cur / bm_old: x, z of the map corner, height the reference heights are relative to, 1 / map extent (0: the map holds nothing or the pass
// doesn't bend, skip)
#ifndef SCREENSPACE_BENDERS_MAP_H
#define SCREENSPACE_BENDERS_MAP_H

cbuffer benders_map_vs
{
    float4 bm_cur;
    float4 bm_old;
}

Texture2D<float4> s_benders; // offset x, z x bend x strength (benders_map.cs), down, weight
Texture2D<float4> s_benders_aux; // reference height x weight, height range x weight, sum of bend x strength
Texture2D<float4> s_benders_old;
Texture2D<float4> s_benders_aux_old;

struct bender_push
{
    float2 xz; // horizontal push, before the per-shader scale (the loop's 3D direction: less sideways above or below the benders)
    float down; // vertical push, before the per-shader scale
    float height; // 1 at the benders' height, 0 at the height range or farther (the loop's height_limit before H / 1 - tc.y)
};

bender_push bender_sample(float3 w_pos, const bool old)
{
    bender_push r = (bender_push)0;

    const float4 o = old ? bm_old : bm_cur;
    const float2 uv = (w_pos.xz - o.xy) * o.w;
    if (o.w <= 0 || any(uv != saturate(uv)))
        return r;

    const float4 m = old ? s_benders_old.SampleLevel(smp_rtlinear, uv, 0) : s_benders.SampleLevel(smp_rtlinear, uv, 0);
    if (m.w <= 0.0001f)
        return r;

    // The aux map is weighted: the filtered sums divided by the filtered weight give the height of the benders near this point
    const float3 a = (old ? s_benders_aux_old.SampleLevel(smp_rtlinear, uv, 0) : s_benders_aux.SampleLevel(smp_rtlinear, uv, 0)).xyz;
    const float ref_y = a.x / m.w, range = a.y / m.w;

    // The loop pushes along normalize(vertex - bender) in 3D, times bend x strength: the offset (vertex - bender) x bend x strength over the 3D
    // distance. The horizontal distance is |offset| / sum of bend x strength (exact for one bender)
    const float dy = w_pos.y - (o.z + ref_y);
    const float dist = abs(a.z) > 0.0001f ? length(m.xy) / abs(a.z) : 0;
    r.xz = m.xy * rsqrt(dist * dist + dy * dy + 0.0001f);
    r.down = m.z;
    r.height = 1.0f - saturate(abs(dy) / max(range, 0.001f));
    return r;
}

#endif
