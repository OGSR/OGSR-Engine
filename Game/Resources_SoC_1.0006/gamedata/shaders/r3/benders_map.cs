// Bend map (agent/render_PLAN_bend_map.md 2.3): a top-down map of the grass / bush push around the camera, filled once per frame from the bender list
// (CRenderTarget::phase_benders_map). Each texel sums the SSS 15.4 bender formula (its per-vertex loop was in deffer_grass.vs and screenspace_benders.h until B5) at its centre and the
// bender's height, without the per-shader scales (grass 2.0 / 0.6, branches 2.25 / 0.67) and the per-vertex height limit, which the VS apply.
//   s_benders (RGBA16F): offset x, z (texel - bender) x bend x strength x direction limit (smooth across the bender centre, so bilinear filtering
//   is exact; a normalized direction flips there), down, weight (sum of the bends)
//   s_benders_aux (RGBA16F): bender height (relative to bm_origin.z) x bend, height range (2 m for default-radius benders, else the radius) x bend,
//   sum of bend x strength x direction limit (with the offset it gives the distance: the VS applies the loop's 3D normalize, B4), summed: divided by the (filtered) weight where read, so bilinear filtering blends them by weight (screenspace_benders_map.h)

// B6 (render_PLAN_bend_map.md 6.7): up to 64 benders (GRASS_SHADER_DATA_COUNT, one per thread of a group), culled per 8 x 8 tile: each thread
// tests one bender against the tile, the hits go into a 64-bit mask, and the texels sum only those, in bender order (the same result as all)
#define BM_MAX 64

cbuffer benders_map_cs
{
    float4 bm_pos[BM_MAX]; // x, y, z, radius (<= 0: the default radius)
    float4 bm_dir[BM_MAX]; // x, y, z direction (y < -1: no direction limit), w strength
    float4 bm_setup; // default radius, horizontal / vertical strength of default-radius benders, count
    float4 bm_origin; // x, z of the map corner, height the reference heights are relative to, texel size
}

RWTexture2D<float4> bm_map : register(u0);
RWTexture2D<float4> bm_aux : register(u1);

groupshared uint tile_mask[2];

float bender_radius(const float4 b_pos) { return b_pos.w <= 0 ? bm_setup.x : b_pos.w; }

[numthreads(8, 8, 1)]
void main(uint2 texel : SV_DispatchThreadID, uint2 group : SV_GroupID, uint gi : SV_GroupIndex)
{
    if (gi < 2)
        tile_mask[gi] = 0;
    GroupMemoryBarrierWithGroupSync();

    // The tile's texel centres; a bender reaches the tile when its circle reaches that rectangle
    const int count = min((int)bm_setup.w, BM_MAX);
    if ((int)gi < count)
    {
        const float2 lo = bm_origin.xy + (float2(group * 8) + 0.5f) * bm_origin.w;
        const float2 hi = lo + 7.0f * bm_origin.w;
        const float2 c = bm_pos[gi].xz;
        const float r = bender_radius(bm_pos[gi]) + 0.001f; // bend > 0 below this distance (main loop)
        const float2 q = clamp(c, lo, hi) - c;
        if (dot(q, q) < r * r)
            InterlockedOr(tile_mask[gi >> 5], 1u << (gi & 31));
    }
    GroupMemoryBarrierWithGroupSync();

    const float2 p = bm_origin.xy + (float2(texel) + 0.5f) * bm_origin.w;

    float2 push = 0;
    float down = 0, weight = 0, ref_y = 0, range = 0, k_sum = 0;

    [unroll]
    for (uint w = 0; w < 2; w++)
    {
    uint mask = tile_mask[w];
    [loop]
    while (mask)
    {
        const uint b = w * 32 + firstbitlow(mask);
        mask &= mask - 1;

        const float4 b_pos = bm_pos[b];
        const float4 b_dir = bm_dir[b];

        const bool non_dynamic = b_pos.w <= 0;
        const float radius = bender_radius(b_pos);
        const float2 str = b_dir.ww * (non_dynamic ? bm_setup.yz : 1.0f);

        const float2 d = p - b_pos.xz;
        const float dist = length(d);
        const float bend = 1.0f - saturate(dist / (radius + 0.001f));
        if (bend <= 0)
            continue;

        // At the bender's height the 3D normalize of the loop is a 2D one
        const float2 n = dist > 0.0001f ? d / dist : 0;
        const float dir_limit = b_dir.y >= -1 ? saturate(dot(float3(n.x, 0, n.y) * bend, b_dir.xyz) * 5.0f) : 1.0f;

        const float k = bend * str.x * dir_limit;
        push += d * k;
        k_sum += k;
        down += bend * str.y * dir_limit;

        weight += bend;
        ref_y += (b_pos.y - bm_origin.z) * bend;
        range += (non_dynamic ? 2.0f : radius) * bend;
    }
    }

    bm_map[texel] = float4(push, down, weight);
    bm_aux[texel] = float4(ref_y, range, k_sum, 0);
}
