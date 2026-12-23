#ifndef GRASS_GPU_H
#define GRASS_GPU_H

// GPU grass (r__grass_gpu 1, DetailManager_GPU.cpp): the blades of an 8 x 8 m cluster are generated once into a pool on the GPU
// (grass_gpu_gen.cs), every frame grass_gpu_cull.cs picks the visible ones into a list per detail model, deffer_grass_gpu.vs draws them.
//
// A cluster is a grid of 128 x 128 cells of 6.25 cm. Cell ranks run in bit-reversed Morton order, so the first N ranks cover the
// cluster evenly for any N: the density is the fraction of the ranks drawn, and it falls smoothly with the distance.

#define GG_PAGE 64 // blades per pool page, also the compute group size
#define GG_RANK_BITS 14
#define GG_RANKS 16384 // cells (ranks) per cluster
#define GG_CLUSTER 8.0 // m
#define GG_CELL (GG_CLUSTER / 128.0)
#define GG_TYPE_NONE 63 // no blade in the cell
#define GG_TILE 16 // pixels per side of a tile of the occlusion depth (grass_gpu_tiles.cs)
#define GG_WIDEN 4.0 // beyond the near distance a blade stands for (d / near)^2 cells: wider as d / near, up to this

// 20 bytes, DetailGPU::Blade
struct gg_blade
{
    float3 pos; // the ground point
    uint a; // detail model [0, 6), hemi [6, 14), scale random [14, 22), yaw [22, 32)
    uint b; // ground normal, octahedral around +y, 16:16
};

uint gg_hash(uint x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

float gg_rand(inout uint seed)
{
    seed = gg_hash(seed);
    return float(seed >> 8) * (1.0 / 16777216.0);
}

uint gg_pack_normal(float3 n)
{
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    const float2 e = n.y >= 0.0 ? n.xz : (1.0 - abs(n.zx)) * (n.xz >= 0.0 ? 1.0 : -1.0);
    const uint2 q = (uint2)round(saturate(e * 0.5 + 0.5) * 65535.0);
    return q.x | (q.y << 16);
}

float3 gg_unpack_normal(const uint p)
{
    const float2 e = float2(p & 0xFFFF, p >> 16) * (2.0 / 65535.0) - 1.0;
    float3 n = float3(e.x, 1.0 - abs(e.x) - abs(e.y), e.y);
    const float t = saturate(-n.y);
    n.xz += n.xz >= 0.0 ? -t : t;
    return normalize(n);
}

uint gg_blade_type(const gg_blade b) { return b.a & 63; }
float gg_blade_scale(const gg_blade b) { return float((b.a >> 14) & 255) / 255.0; }

// r__grass_gpu_fill: the level's density d of a grass model times g = 1 + 4 fill (the engine's constant), up to 1: a slot of the usual
// 0.2 is full at fill 1, the falloff the level paints towards a road or a building stays a falloff. The still models (DO_NO_WAVING:
// leaves, litter, stones; the bits of `still`, 16 per value) stay as the level made them
float gg_fill(const float d, const float g, const float4 still, const uint type) { return ((uint)still[type >> 4] >> (type & 15)) & 1 ? d : saturate(d * g); }

// A visible blade in a list (grass_gpu_cull.cs), an instance of deffer_grass_gpu.vs (DetailGPU::instance_size): the ground point; hemi
// [0, 8), yaw [8, 18), scale [18, 32) (the random scale times the size near the density threshold, a fraction of the model's largest); the
// ground normal
#define GG_INSTANCE 20 // bytes

// The page record of the cull: first rank [0, 14), the lists it goes to (DetailGPU::page_view, page_shadow)
#define GG_PAGE_RANK 0x3FFF
#define GG_PAGE_VIEW 0x80000000u
#define GG_PAGE_SHADOW 0x40000000u

#endif
