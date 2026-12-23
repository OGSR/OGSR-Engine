// GPU grass (grass_gpu.h): generates ranks [gg_gen_job.y, + GG_PAGE x pages) of one cluster into its pool pages, one group per page.
// The same rules as CDetailManager::cache_Decompress: the detail models of the slot with their palette (density at the slot corners),
// the ground from a ray down from the top of the slot (the ground triangles of the slot: not passable, not trees; given by the CPU), the slope limit.
// Every value comes from a hash of the cluster and the rank, so the same level always grows the same grass.

#include "grass_gpu.h"

cbuffer grass_gpu_gen
{
    float4 gg_gen_origin; // x, z of the cluster corner, the cluster x, z in the level grid
    float4 gg_gen_job; // first slot record of the job, first rank, slope limit (ssfx_terrain_grass_slope), fill gain (gg_fill)
    float4 gg_still; // the detail models out of the fill (gg_fill)
    float4 gg_gen_pages[64]; // the pool pages of the job (DetailGPU::cluster_pages), 4 per entry
}

struct gg_slot_in
{
    uint4 raw; // DetailSlot
    uint tri_first;
    uint tri_count;
    uint2 pad;
};

struct gg_tri
{
    float3 v0;
    float3 v1;
    float3 v2;
};

StructuredBuffer<gg_slot_in> gg_slots : register(t0); // 4 x 4 per job, row by row (z, then x)
StructuredBuffer<gg_tri> gg_tris : register(t1);
RWStructuredBuffer<gg_blade> gg_pool : register(u0);

uint gg_compact_bits(uint x)
{
    x &= 0x55555555;
    x = (x | (x >> 1)) & 0x33333333;
    x = (x | (x >> 2)) & 0x0F0F0F0F;
    x = (x | (x >> 4)) & 0x00FF00FF;
    x = (x | (x >> 8)) & 0x0000FFFF;
    return x;
}

[numthreads(GG_PAGE, 1, 1)]
void main(uint tid : SV_GroupThreadID, uint3 group : SV_GroupID)
{
    const uint page = (uint)gg_gen_pages[group.x >> 2][group.x & 3];
    const uint rank = (uint)gg_gen_job.y + group.x * GG_PAGE + tid;

    gg_blade blade;
    blade.pos = 0;
    blade.a = GG_TYPE_NONE;
    blade.b = 0;

    // The cell of the rank (bit-reversed Morton), a point in its stratum: the ranks below 2^L hold one cell each of a grid of
    // 2^(L/2) x 2^((L+1)/2) strata, so a rank of [2^(L-1), 2^L) goes anywhere in its own (no lattice at any density)
    const uint morton = reversebits(rank) >> (32 - GG_RANK_BITS);
    const uint2 cell = uint2(gg_compact_bits(morton), gg_compact_bits(morton >> 1));
    const uint level = firstbithigh(rank) + 1; // 0 for rank 0
    const uint2 stratum = uint2(128 >> (level >> 1), 128 >> ((level + 1) >> 1));

    uint seed = gg_hash(rank ^ gg_hash((uint)gg_gen_origin.z ^ gg_hash((uint)gg_gen_origin.w + 0x9E3779B9u)));
    const float2 local = (float2(cell & ~(stratum - 1)) + float2(gg_rand(seed), gg_rand(seed)) * float2(stratum)) * GG_CELL;

    const uint2 sl = min((uint2)(local * 0.5), 3);
    const gg_slot_in s = gg_slots[(uint)gg_gen_job.x + sl.y * 4 + sl.x];
    const float2 f = saturate(local * 0.5 - float2(sl)); // in the slot, the palette corners a0 (min x, min z), a1 (+x), a2 (+z), a3

    // Detail model: each of the slot's 4 whose density here is above one threshold (as the one dither value of a position of
    // CDetailManager::cache_Decompress), then one of them evenly (reservoir sampling)
    const uint ids[4] = {(s.raw.x >> 20) & 63, (s.raw.x >> 26) & 63, s.raw.y & 63, (s.raw.y >> 6) & 63};
    const uint pal[4] = {s.raw.z & 0xFFFF, s.raw.z >> 16, s.raw.w & 0xFFFF, s.raw.w >> 16};

    uint type = GG_TYPE_NONE;
    float chosen = 0;
    const float r_density = gg_rand(seed);

    [unroll]
    for (uint i = 0; i < 4; ++i)
    {
        const float4 a = float4(pal[i] & 15, (pal[i] >> 4) & 15, (pal[i] >> 8) & 15, (pal[i] >> 12) & 15) * (1.0 / 15.0);
        const float density = gg_fill(lerp(lerp(a.x, a.y, f.x), lerp(a.z, a.w, f.x), f.y), gg_gen_job.w, gg_still, ids[i]);
        const float r_pick = gg_rand(seed);
        if (ids[i] != GG_TYPE_NONE && r_density < density)
        {
            chosen += 1.0;
            if (r_pick * chosen < 1.0)
                type = ids[i];
        }
    }

    if (type != GG_TYPE_NONE)
    {
        const float y_lo = float(s.raw.x & 0xFFF) * 0.2 - 200.0;
        const float y_hi = y_lo + float((s.raw.x >> 12) & 0xFF) * 0.1;
        const float3 C = float3(gg_gen_origin.x + local.x, y_hi + 0.0001, gg_gen_origin.y + local.y);
        const float3 D = float3(0, -1, 0);

        // The highest hit of the up-facing triangles (CDB::TestRayTri with culling)
        float y = y_lo - 5.0;
        float3 n = float3(0, 0, 0);
        for (uint t = 0; t < s.tri_count; ++t)
        {
            const gg_tri T = gg_tris[s.tri_first + t];
            const float3 e1 = T.v1 - T.v0;
            const float3 e2 = T.v2 - T.v0;
            const float3 pvec = cross(D, e2);
            const float det = dot(e1, pvec);
            if (det < 0.00001)
                continue;
            const float3 tvec = C - T.v0;
            const float u = dot(tvec, pvec);
            if (u < 0.0 || u > det)
                continue;
            const float3 qvec = cross(tvec, e1);
            const float v = dot(D, qvec);
            if (v < 0.0 || u + v > det)
                continue;
            const float range = dot(e2, qvec) / det;
            if (range >= 0.0 && C.y - range > y)
            {
                y = C.y - range;
                n = normalize(cross(e1, e2));
            }
        }

        // Slope limit, below the slot: no blade
        const float slope = gg_rand(seed);
        if (y >= y_lo - 0.0001 && n.y >= 1.0 - lerp(0.8, 1.0, slope) * gg_gen_job.z)
        {
            const uint hemi = (uint)round(clamp(float((s.raw.y >> 16) & 15) / 15.0, 0.05, 1.0) * 255.0);
            const uint scale = (uint)(gg_rand(seed) * 255.99);
            const uint yaw = (uint)(gg_rand(seed) * 1023.99);

            blade.pos = float3(C.x, y, C.z);
            blade.a = type | (hemi << 6) | (scale << 14) | (yaw << 22);
            blade.b = gg_pack_normal(n);
        }
    }

    gg_pool[page * GG_PAGE + tid] = blade;
}
