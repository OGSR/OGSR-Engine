// GPU grass (grass_gpu.h): every frame, the blades of the pages (clusters nearest first) go into the lists of their detail model, and their
// DrawIndexedInstancedIndirect instance counts. One group per page.
//   Density: a blade is drawn while its rank fraction is below the threshold at its distance: the near fraction up to D0, then
//   (D0 / d)^2, to 0 at the radius. Near its own threshold (of the curve without the near cap, so the blades within D0 keep their size)
//   a blade shrinks to 0: blades never pop.
//   Lists: the view (pages of the clusters in the frustum, the blades in it and not behind the geometry drawn so far: grass_gpu_tiles.cs;
//   beyond the card distance of their detail model in the list of its cards) and the sun shadows (pages of the clusters in the last cascade
//   with grass, seen or not): all of them, to 0 towards the cascade edges, so they never pop either.

#include "grass_gpu.h"

// DetailGPU::list_groups: the lists in groups of one per detail model: the view, its cards, the sun shadows
#define GG_LIST_GROUPS 3

cbuffer grass_gpu_cull
{
    float4 gg_eye; // camera position, detail models
    float4 gg_planes[6]; // view frustum: outside where dot(n, p) + d > r
    float4 gg_thin; // rank fraction drawn near, it times the near distance^2 (DetailGPU::Threshold), radius, 1 / fade width at the radius
    float4 gg_cull_misc; // plane count, 1 / shrink width (fraction of the threshold), 1 / the near distance, -
    float4x4 gg_vp; // the view-projection of the frame
    float4 gg_occ; // the screen in tiles (the last ones may be partial), the last tile in x, in y
    float4 gg_occ_depth; // tiles per unit of x / z, of y / z; the depth at z: .z + .w / z
    float4 gg_shadow; // 1 / the fade width of the sun shadows, their threshold: no blade shrinks before the fades, -, -
    float4 gg_shadow_box[2]; // x, y of the last cascade with grass over the fade width: dot(.xyz, p) + .w
    float4 gg_types[64]; // per detail model: bounding sphere centre height, radius (with the sway), scale at random 0, at random 1 (with r__detail_scale)
    int4 gg_lists[GG_LIST_GROUPS * 64]; // base, capacity, -, -
    float4 gg_cards[16]; // per detail model the squared distance of its cards (smaller than DetailGPU::card_pixels on the screen), 4 per entry
    float4 gg_cabin[4]; // the car the actor drives (VEHICLE_CABIN): world to box, 3 rows; half sizes, w > 0: active
}

StructuredBuffer<gg_blade> gg_pool : register(t0);
StructuredBuffer<uint2> gg_pages : register(t1); // pool page, first rank | lists

Texture2D<float> gg_tiles : register(t2); // grass_gpu_tiles.cs

RWByteAddressBuffer gg_list : register(u0); // the instances of the lists (GG_INSTANCE)
RWByteAddressBuffer gg_args : register(u1); // DrawIndexedInstancedIndirect args per list, 5 uints

// The size of a blade of rank fraction r against the threshold T (the curve without the near cap: the blades within the near distance keep
// their size): shrinking to 0 near it, 0 past it or past the near fraction
uint gg_size(const float T, const float r)
{
    return r < gg_thin.x ? (uint)round(saturate((T - r) / T * gg_cull_misc.y) * 1023.0) : 0;
}

// A blade into a list within its capacity: hemi and yaw packed, its scale times its size
void gg_put(const uint list, const uint slot, const float3 pos, const uint hemi_yaw, const uint normal, const float scale, const uint size)
{
    const uint2 l = gg_lists[list].xy;
    if (slot < l.y)
    {
        const uint at = (l.x + slot) * GG_INSTANCE;
        gg_list.Store3(at, asuint(pos));
        gg_list.Store2(at + 12, uint2(hemi_yaw | ((uint)round(scale * float(size) * (16383.0 / 1023.0)) << 18), normal));
    }
}

// Blades per list in the group, then one atomic per list to the instance count instead of one per blade
groupshared uint gs_count[GG_LIST_GROUPS * 64];
groupshared uint gs_first[GG_LIST_GROUPS * 64];

[numthreads(GG_PAGE, 1, 1)]
void main(uint tid : SV_GroupThreadID, uint3 group : SV_GroupID)
{
    const uint types = (uint)gg_eye.w, lists = GG_LIST_GROUPS * types;
    for (uint k = tid; k < lists; k += GG_PAGE)
        gs_count[k] = 0;
    GroupMemoryBarrierWithGroupSync();

    const uint2 page = gg_pages[group.x];
    const uint index = page.x * GG_PAGE + tid;
    const gg_blade b = gg_pool[index];
    const uint type = gg_blade_type(b);
    const float3 to = b.pos - gg_eye.xyz;
    const float d2 = dot(to, to), d = sqrt(d2);

    // The thresholds at the distance: (near / d)^2 to 0 at the radius; the shadows also to 0 at the cascade edges
    uint size_q = 0, size_shadow = 0;
    if (type != GG_TYPE_NONE)
    {
        const float r = (float((page.y & GG_PAGE_RANK) + tid) + 0.5) * (1.0 / GG_RANKS);
        const float fade = saturate((gg_thin.z - d) * gg_thin.w);
        size_q = gg_size(gg_thin.y * fade / max(d2, 0.0001), r);
        if (page.y & GG_PAGE_SHADOW)
        {
            const float4 P = float4(b.pos, 1);
            const float edge = max(abs(dot(gg_shadow_box[0], P)), abs(dot(gg_shadow_box[1], P)));
            size_shadow = gg_size(gg_shadow.y * fade * saturate(gg_shadow.x - edge), r);
        }
    }

    if (gg_cabin[3].w > 0)
    {
        const float4 P = float4(b.pos, 1);
        const float3 L = float3(dot(gg_cabin[0], P), dot(gg_cabin[1], P), dot(gg_cabin[2], P));
        if (all(abs(L) <= gg_cabin[3].xyz))
            size_q = size_shadow = 0;
    }

    // The random scale of the blade
    const float4 tp = gg_types[type];
    const float scale_rnd = lerp(tp.z, tp.w, gg_blade_scale(b));

    bool view = size_q > 0 && (page.y & GG_PAGE_VIEW); // a blade shrunk to nothing is not drawn
    if (view)
    {
        const float scale = scale_rnd * (float(size_q) * (1.0 / 1023.0));
        const float3 c = b.pos + float3(0, tp.x * scale, 0);
        const float radius = tp.y * scale * clamp(d * gg_cull_misc.z, 1.0, GG_WIDEN); // as wide as the VS draws it

        const uint planes = (uint)gg_cull_misc.x;
        for (uint i = 0; i < planes; ++i)
            view = view && dot(gg_planes[i].xyz, c) + gg_planes[i].w <= radius;

        // Hidden: the nearest point of the blade behind the farthest depth of every tile it covers (a blade over more than 4 x 4 tiles is
        // near: not tested)
        const float4 clip = mul(gg_vp, float4(c, 1));
        const float z = clip.w - radius;
        if (view && z > 0)
        {
            const float2 t = (clip.xy / clip.w * float2(0.5, -0.5) + 0.5) * gg_occ.xy;
            // The reach of the sphere on the screen: r sqrt(1 + (x / z)^2) towards the sides, not r (wide screens, a large FOV)
            const float2 side = t - 0.5 * gg_occ.xy;
            const float2 e = radius * sqrt(gg_occ_depth.xy * gg_occ_depth.xy + side * side) / z;
            const int2 lo = max(int2(t - e), 0), hi = min(int2(t + e), int2(gg_occ.zw));
            if (all(hi - lo < 4))
            {
                float far = 0;
                for (int y = lo.y; y <= hi.y; ++y)
                    for (int x = lo.x; x <= hi.x; ++x)
                        far = max(far, gg_tiles[int2(x, y)]);
                view = gg_occ_depth.z + gg_occ_depth.w / z <= far;
            }
        }
    }

    const bool shadow = size_shadow > 0;

    const uint view_list = (d2 > gg_cards[type >> 2][type & 3] ? types : 0) + type;
    const uint shadow_list = 2 * types + type;

    uint local_view = 0, local_shadow = 0;
    if (view)
        InterlockedAdd(gs_count[view_list], 1, local_view);
    if (shadow)
        InterlockedAdd(gs_count[shadow_list], 1, local_shadow);
    GroupMemoryBarrierWithGroupSync();

    for (uint l = tid; l < lists; l += GG_PAGE)
        if (gs_count[l])
            gg_args.InterlockedAdd(l * 20 + 4, gs_count[l], gs_first[l]);
    GroupMemoryBarrierWithGroupSync();

    const uint hemi_yaw = ((b.a >> 6) & 255) | ((b.a >> 22) << 8);
    const float scale_frac = scale_rnd / max(tp.w, 1e-6);
    if (view)
        gg_put(view_list, gs_first[view_list] + local_view, b.pos, hemi_yaw, b.b, scale_frac, size_q);
    if (shadow)
        gg_put(shadow_list, gs_first[shadow_list] + local_shadow, b.pos, hemi_yaw, b.b, scale_frac, size_shadow);
}
