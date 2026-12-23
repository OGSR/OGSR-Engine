#include "stdafx.h"

#include "DetailManager.h"
#include "DetailManager_GPU.h"
#include "dxRenderDeviceRender.h"
#include "r_sun_cascades.h"

#include <bit>

extern float ps_current_detail_scale;

namespace
{
// The vertices of a model or of the cards (stream 0) and the blade from the list (stream 1, per instance: grass_gpu.h GG_INSTANCE); the
// class of the instance stream and its integer words are set on the declaration (CreateCards): D3D9 declarations have neither
constexpr D3DVERTEXELEMENT9 decl_gpu[]{
    {0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
    {0, 12, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_NORMAL, 0},
    {1, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
    {1, 12, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 1},
    D3DDECL_END(),
};
constexpr u32 vertex_size = sizeof(DetailVertData); // the card vertex too
constexpr u32 pool_pages_start = 8192; // 0.5 M blades, 10 MB; then sized by FitPool, up to DetailGPU::max_pool_pages
constexpr float shrink_width = 0.3f; // fraction of the density threshold over which a blade shrinks to 0
constexpr u32 pool_reserve = 4 * DetailGPU::cluster_pages; // free pages; with fewer the clusters keep only what they need
constexpr float radius_fade = 0.2f; // fraction of the radius over which the density goes to 0
// Fraction of the half size of the cascade over which the density of the sun shadows goes to 0: as the engine fades the last cascade
// (accum_sun_cascade2.ps, smoothstep over a tenth of its map on each side)
constexpr float shadow_fade = 0.2f;
constexpr u32 fit_frames = 16; // FitPool: the radius gathered over this many frames
constexpr float far_check = 200.f; // m: blocks out of sight farther than this are checked for missing ranks every 16th frame
constexpr float gen_ahead = 16.f; // m: a cluster gets the ranks it needs this much closer, fewer appends when the camera runs
constexpr float ground_budget = 0.006f; // s per background task of the ground (the CDB queries)
constexpr float sway_margin = 1.5f; // the bounding sphere of a blade grown for the wind and the benders: no flicker at the screen edges

ID3D11Buffer* create_buffer(const u32 size, const u32 bind, const D3D11_USAGE usage, const u32 misc, const u32 stride, LPCSTR name, const void* data = nullptr)
{
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = size;
    desc.Usage = usage;
    desc.BindFlags = bind;
    desc.CPUAccessFlags = usage == D3D11_USAGE_DYNAMIC ? D3D11_CPU_ACCESS_WRITE : 0;
    desc.MiscFlags = misc;
    desc.StructureByteStride = stride;

    const D3D11_SUBRESOURCE_DATA init{data};
    ID3D11Buffer* buffer{};
    if (FAILED(HW.pDevice->CreateBuffer(&desc, data ? &init : nullptr, &buffer)))
    {
        Msg("! [%s] can't create the buffer [%s] of [%u] bytes", __FUNCTION__, name, size);
        return nullptr;
    }
    return buffer;
}

ID3D11ShaderResourceView* create_srv(ID3D11Buffer* buffer, const u32 elements)
{
    D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
    desc.Format = DXGI_FORMAT_UNKNOWN;
    desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    desc.Buffer.FirstElement = 0;
    desc.Buffer.NumElements = elements;

    ID3D11ShaderResourceView* srv{};
    if (!buffer || FAILED(HW.pDevice->CreateShaderResourceView(buffer, &desc, &srv)))
        return nullptr;
    return srv;
}

ID3D11UnorderedAccessView* create_uav(ID3D11Buffer* buffer, const u32 elements, const bool raw)
{
    D3D11_UNORDERED_ACCESS_VIEW_DESC desc{};
    desc.Format = raw ? DXGI_FORMAT_R32_TYPELESS : DXGI_FORMAT_UNKNOWN;
    desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    desc.Buffer.FirstElement = 0;
    desc.Buffer.NumElements = elements;
    desc.Buffer.Flags = raw ? D3D11_BUFFER_UAV_FLAG_RAW : 0;

    ID3D11UnorderedAccessView* uav{};
    if (!buffer || FAILED(HW.pDevice->CreateUnorderedAccessView(buffer, &desc, &uav)))
        return nullptr;
    return uav;
}

// A structured buffer and its views in place of the old ones (no UAV when uav is null; the old buffer kept in *old when given): all of them
// or none
bool replace_structured(const u32 elements, const u32 stride, const D3D11_USAGE usage, LPCSTR name, ID3D11Buffer*& buffer, ID3D11ShaderResourceView*& srv,
                        ID3D11UnorderedAccessView** uav, ID3D11Buffer** old = nullptr)
{
    ID3D11Buffer* b = create_buffer(elements * stride, D3D11_BIND_SHADER_RESOURCE | (uav ? D3D11_BIND_UNORDERED_ACCESS : 0), usage,
                                    D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, stride, name);
    ID3D11ShaderResourceView* s = create_srv(b, elements);
    ID3D11UnorderedAccessView* u = uav && s ? create_uav(b, elements, false) : nullptr;
    if (!s || (uav && !u))
    {
        _RELEASE(s);
        _RELEASE(b);
        return false;
    }

    _RELEASE(srv);
    srv = s;
    if (uav)
    {
        if (*uav)
            (*uav)->Release();
        *uav = u;
    }
    if (old)
        *old = buffer;
    else
        _RELEASE(buffer);
    buffer = b;
    return true;
}

float distance_to_box(const Fvector& P, const Fbox& B)
{
    const float dx = std::max({B.min.x - P.x, 0.f, P.x - B.max.x});
    const float dy = std::max({B.min.y - P.y, 0.f, P.y - B.max.y});
    const float dz = std::max({B.min.z - P.z, 0.f, P.z - B.max.z});
    return _sqrt(dx * dx + dy * dy + dz * dz);
}

// The farthest point of a box, squared
float distance_to_far_sqr(const Fvector& P, const Fbox& B)
{
    const float dx = std::max(P.x - B.min.x, B.max.x - P.x), dy = std::max(P.y - B.min.y, B.max.y - P.y), dz = std::max(P.z - B.min.z, B.max.z - P.z);
    return dx * dx + dy * dy + dz * dz;
}

// The reach of a blade of the largest scale from its axis
float blade_radius(const CDetail& object)
{
    const Fsphere& S = object.bv_sphere;
    return (S.R + _sqrt(_sqr(S.P.x) + _sqr(S.P.z))) * sway_margin;
}

// Pages of a cluster for a fraction of its ranks
u32 pages_of(const float fraction) { return std::min(DetailGPU::cluster_pages, u32(std::ceil(fraction * DetailGPU::cluster_pages))); }

bool slot_empty(const DetailSlot& S)
{
    return S.id0 == DetailSlot::ID_Empty && S.id1 == DetailSlot::ID_Empty && S.id2 == DetailSlot::ID_Empty && S.id3 == DetailSlot::ID_Empty;
}

// The chance of each model of a slot to be the one of a cell, as grass_gpu_gen.cs picks it: one threshold for all, one of the models above it
// evenly. The mean of 2 x 2 points (Gauss), within 2% of the integral over the slot
void slot_chances(const DetailSlot& S, const float (&gain)[dm_obj_in_slot], float (&chance)[dm_obj_in_slot])
{
    constexpr float points[]{0.2113249f, 0.7886751f};
    for (const float z : points)
    {
        for (const float x : points)
        {
            std::pair<float, u32> d[dm_obj_in_slot]; // density, model
            for (u32 i = 0; i < dm_obj_in_slot; ++i)
            {
                const DetailPalette& p = S.palette[i];
                const float a = float(p.a0) + (float(p.a1) - float(p.a0)) * x, b = float(p.a2) + (float(p.a3) - float(p.a2)) * x;
                d[i] = {std::min((a + (b - a) * z) / 15.f * gain[i], 1.f), i};
            }
            std::sort(std::begin(d), std::end(d));
            // Between two densities the threshold is below the models from i on
            float sum{}, below{};
            for (u32 i = 0; i < dm_obj_in_slot; ++i)
            {
                sum += (d[i].first - below) / float(dm_obj_in_slot - i);
                below = d[i].first;
                chance[d[i].second] += sum * 0.25f;
            }
        }
    }
}

// A slot of grass next to an empty one: 4 sides first, then the corners
constexpr int hole_dx[8]{1, -1, 0, 0, 1, -1, 1, -1}, hole_dz[8]{0, 0, 1, -1, 1, 1, -1, -1};
constexpr u32 hole_min_neighbours = 5; // of 8 with grass: a hole in a field, not the edge of a road or of a building

bool shader_exists(LPCSTR file)
{
    string_path name;
    strconcat(sizeof(name), name, RImplementation.getShaderPath(), file);
    return FS.exist(fsgame::game_shaders, name);
}
} // namespace

DetailGPU::DetailGPU(CDetailManager& dm)
    : m_dm(dm)
{
    if (!shader_exists("grass_gpu_gen.cs") || !shader_exists("grass_gpu_cull.cs") || !shader_exists("grass_gpu_tiles.cs") ||
        !shader_exists("deffer_grass_gpu.vs"))
    {
        Msg("! [%s] the shaders of the GPU grass are missing: the CPU grass", __FUNCTION__);
        return;
    }
    if (m_dm.objects.size() > max_types)
    {
        Msg("! [%s] [%u] detail models, at most [%u] on the GPU: the CPU grass", __FUNCTION__, m_dm.objects.size(), max_types);
        return;
    }
    for (const auto& object : m_dm.objects)
    {
        if (!object.shader_gpu || !object.shader_gpu->E[depth_element])
        {
            Msg("! [%s] a detail model has no GPU shader: the CPU grass", __FUNCTION__);
            return;
        }
    }

    m_lists = list_groups * u32(m_dm.objects.size());
    if (!CreateResources() || !CreateCards() || !EnsureList(65536) || !EnsurePages(4096))
    {
        Msg("! [%s] the GPU resources failed: the CPU grass", __FUNCTION__);
        return;
    }

    m_cs_gen = DEV->_CreateCS("grass_gpu_gen");
    m_cs_cull = DEV->_CreateCS("grass_gpu_cull");
    m_cs_tiles = DEV->_CreateCS("grass_gpu_tiles");

    for (u32 t = 0; t < m_dm.objects.size(); ++t)
        if (m_dm.objects[t].m_Flags.is(DO_NO_WAVING))
            m_still[t >> 4] += float(1u << (t & 15));

    m_gen_fill = ps_r__grass_gpu_fill;
    m_gen_slope = ps_ssfx_terrain_grass_slope;
    FillHoles();
    LoadClusters();
    m_ok = true;

    Msg("* [%s] GPU grass: [%u] x [%u] clusters, pool [%u] blades", __FUNCTION__, m_cx, m_cz, m_pool_pages * page_blades);
}

DetailGPU::~DetailGPU()
{
    if (m_ground_task.valid())
        m_ground_task.wait();

    _RELEASE(m_pool_srv);
    _RELEASE(m_pool_uav);
    _RELEASE(m_pool);
    _RELEASE(m_pool_old);
    _RELEASE(m_list_uav);
    _RELEASE(m_list);
    _RELEASE(m_args_uav);
    _RELEASE(m_args);
    _RELEASE(m_tiles_srv);
    _RELEASE(m_tiles_uav);
    _RELEASE(m_tiles);
    _RELEASE(m_card_vb);
    _RELEASE(m_card_ib);
    _RELEASE(m_pages_srv);
    _RELEASE(m_pages);
    _RELEASE(m_slots_in_srv);
    _RELEASE(m_slots_in);
    _RELEASE(m_tris_in_srv);
    _RELEASE(m_tris_in);
}

bool DetailGPU::CreateResources()
{
    if (!GrowPool(pool_pages_start))
        return false;

    // The indirect args with no instances (Cull: the first instance of each list, then the instance counts): the index count of each model;
    // a card is a quad, its 4 vertices from 4 * model
    const u32 types = u32(m_dm.objects.size());
    for (u32 t = 0; t < types; ++t)
    {
        for (u32 g = 0; g < list_groups; ++g)
            m_args_cpu[(g * types + t) * 5] = m_dm.objects[t].number_indices;
        m_args_cpu[(card_lists * types + t) * 5] = 6;
        m_args_cpu[(card_lists * types + t) * 5 + 3] = 4 * t;
    }
    constexpr u32 args_misc = D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS | D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
    m_args = create_buffer(m_lists * args_stride, D3D11_BIND_UNORDERED_ACCESS, D3D11_USAGE_DEFAULT, args_misc, 0, "grass args");
    m_args_uav = create_uav(m_args, m_lists * args_stride / sizeof(u32), true);

    const u32 slots_in = max_gen_jobs * cluster_side * cluster_side;
    m_slots_in = create_buffer(slots_in * sizeof(SlotIn), D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DYNAMIC, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, sizeof(SlotIn), "grass slots");
    m_slots_in_srv = create_srv(m_slots_in, slots_in);
    m_tris_in = create_buffer(max_gen_tris * sizeof(TriIn), D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DYNAMIC, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, sizeof(TriIn), "grass tris");
    m_tris_in_srv = create_srv(m_tris_in, max_gen_tris);

    return m_args_uav && m_slots_in_srv && m_tris_in_srv;
}

bool DetailGPU::CreateCards()
{
    struct Vertex // decl_gpu, stream 0
    {
        float x, y, z, u, v, unused;
    };
    Vertex vertices[max_types * 4]{};
    for (u32 t = 0; t < m_dm.objects.size(); ++t)
    {
        const CDetail& object = m_dm.objects[t];
        const Fbox& bb = object.bv_bb;
        float u0 = 1.f, u1 = 0.f, v0 = 1.f, v1 = 0.f, v_top{}, y_top = -flt_max;
        for (u32 v = 0; v < object.number_vertices; ++v)
        {
            const auto& vertex = object.vertices[v];
            u0 = std::min(u0, vertex.u);
            u1 = std::max(u1, vertex.u);
            v0 = std::min(v0, vertex.v);
            v1 = std::max(v1, vertex.v);
            if (vertex.P.y > y_top)
            {
                y_top = vertex.P.y;
                v_top = vertex.v;
            }
        }
        // The top of the texture where the model is the highest
        const bool flip = v_top - v0 > v1 - v_top;
        const float vt = flip ? v1 : v0, vb = flip ? v0 : v1;
        const float w = 0.5f * std::max(bb.max.x - bb.min.x, bb.max.z - bb.min.z);
        // A card is upright: it stands for a model with a face closer to vertical than to horizontal, not for the flat ground cover
        for (u32 i = 0; i < object.number_indices; i += 3)
        {
            Fvector n;
            n.mknormal_non_normalized(object.vertices[object.indices[i]].P, object.vertices[object.indices[i + 1]].P, object.vertices[object.indices[i + 2]].P);
            if (_sqr(n.y) < _sqr(n.x) + _sqr(n.z))
                m_upright |= u64(1) << t;
        }
        Vertex* q = vertices + t * 4;
        q[0] = {-w, bb.max.y, 0.f, u0, vt};
        q[1] = {w, bb.max.y, 0.f, u1, vt};
        q[2] = {-w, bb.min.y, 0.f, u0, vb};
        q[3] = {w, bb.min.y, 0.f, u1, vb};
    }
    constexpr u16 indices[6]{0, 1, 2, 2, 1, 3};

    m_card_vb = create_buffer(sizeof vertices, D3D11_BIND_VERTEX_BUFFER, D3D11_USAGE_IMMUTABLE, 0, 0, "grass card vertices", vertices);
    m_card_ib = create_buffer(sizeof indices, D3D11_BIND_INDEX_BUFFER, D3D11_USAGE_IMMUTABLE, 0, 0, "grass card indices", indices);
    if (!m_card_vb || !m_card_ib)
        return false;

    m_decl = DEV->_CreateDecl(decl_gpu);
    for (const u32 e : {2u, 3u})
    {
        D3D11_INPUT_ELEMENT_DESC& d = m_decl->dx10_dcl_code[e];
        d.InputSlotClass = D3D11_INPUT_PER_INSTANCE_DATA;
        d.InstanceDataStepRate = 1;
    }
    m_decl->dx10_dcl_code[3].Format = DXGI_FORMAT_R32G32_UINT;
    return true;
}

// The pool grows (from the worker thread, before any pass of the frame records a draw): the new pages are free, the old pool is copied
// into the new one by Prepare before anything else reads or writes it
bool DetailGPU::GrowPool(const u32 pages)
{
    VERIFY(!m_pool_old && pages > m_pool_pages && pages <= max_pool_pages);
    if (!replace_structured(pages * page_blades, sizeof(Blade), D3D11_USAGE_DEFAULT, "grass pool", m_pool, m_pool_srv, &m_pool_uav, &m_pool_old))
        return false;

    // Taken from the back: the lowest new page first
    m_free_pages.reserve(pages);
    for (u32 p = pages; p > m_pool_pages; --p)
        m_free_pages.push_back(u16(p - 1));
    m_pool_pages = pages;
    return true;
}

// The visible list: grows (from the worker thread, before any pass of the frame records a draw)
bool DetailGPU::EnsureList(const u32 size)
{
    if (size <= m_list_capacity)
        return true;
    const u32 capacity = std::max(size * 2, 1u << 20); // grown rarely: a new buffer in a frame is a hitch
    // Written by the cull, read by the input assembler: a raw buffer (D3D11 binds no structured one as vertices)
    ID3D11Buffer* list = create_buffer(capacity * instance_size, D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_UNORDERED_ACCESS, D3D11_USAGE_DEFAULT,
                                       D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS, 0, "grass list");
    ID3D11UnorderedAccessView* uav = create_uav(list, capacity * instance_size / sizeof(u32), true);
    if (!uav)
    {
        _RELEASE(list);
        return false;
    }
    _RELEASE(m_list_uav);
    _RELEASE(m_list);
    m_list = list;
    m_list_uav = uav;
    m_list_capacity = capacity;
    return true;
}

bool DetailGPU::EnsurePages(const u32 pairs)
{
    if (pairs <= m_pages_capacity)
        return true;
    const u32 capacity = std::max(pairs * 2, 65536u);
    if (!replace_structured(capacity, 2 * sizeof(u32), D3D11_USAGE_DYNAMIC, "grass pages", m_pages, m_pages_srv, nullptr))
        return false;
    m_pages_capacity = capacity;
    return true;
}

// The level's grass; with r__grass_gpu_fill no single-slot holes (an empty 2 x 2 m slot amid grass): the grass of a neighbour, its height
// range covering the neighbours' (the ground of the hole is found by the generation's ray between them)
void DetailGPU::FillHoles()
{
    const DetailHeader& H = m_dm.dtH;
    const DetailSlot* level = m_dm.dtSlots;
    m_slots.assign(level, level + size_t(H.size_x) * H.size_z);
    if (m_gen_fill == 0.f)
        return;

    u32 filled{};
    for (u32 z = 1; z + 1 < H.size_z; ++z)
    {
        for (u32 x = 1; x + 1 < H.size_x; ++x)
        {
            if (!slot_empty(level[z * H.size_x + x]))
                continue;

            u32 neighbours{};
            const DetailSlot* from{};
            float y_lo = flt_max, y_hi = -flt_max;
            for (u32 n = 0; n < 8; ++n)
            {
                const DetailSlot* N = &level[(z + hole_dz[n]) * H.size_x + (x + hole_dx[n])];
                DetailSlot S = *N; // its getters are not const
                if (slot_empty(S))
                    continue;
                ++neighbours;
                if (!from)
                    from = N;
                y_lo = std::min(y_lo, S.r_ybase());
                y_hi = std::max(y_hi, S.r_ybase() + S.r_yheight());
            }
            if (neighbours < hole_min_neighbours)
                continue;

            DetailSlot& D = m_slots[z * H.size_x + x];
            D = *from;
            D.y_base = u32(std::clamp(std::floor((y_lo + 200.f) / 0.2f), 0.f, 4095.f));
            D.y_height = u32(std::clamp(std::ceil((y_hi - D.r_ybase()) / 0.1f), 0.f, 255.f));
            ++filled;
        }
    }
    Msg("* [%s] grass: [%u] holes of one slot filled", __FUNCTION__, filled);
}

void DetailGPU::LoadClusters()
{
    const DetailHeader& H = m_dm.dtH;
    m_cx = (H.size_x + cluster_side - 1) / cluster_side;
    m_cz = (H.size_z + cluster_side - 1) / cluster_side;
    m_clusters.assign(m_cx * m_cz, {});

    m_bx = (m_cx + block_side - 1) / block_side;
    m_bz = (m_cz + block_side - 1) / block_side;
    m_blocks.assign(m_bx * m_bz, {});
    m_shares.clear();
    for (Block& B : m_blocks)
        B.vis.clear();

    for (u32 cz = 0; cz < m_cz; ++cz)
    {
        for (u32 cx = 0; cx < m_cx; ++cx)
        {
            Cluster& C = m_clusters[cz * m_cx + cx];
            C.box.invalidate();
            float shares[max_types]{};

            for (u32 z = 0; z < cluster_side; ++z)
            {
                for (u32 x = 0; x < cluster_side; ++x)
                {
                    const u32 db_x = cx * cluster_side + x, db_z = cz * cluster_side + z;
                    if (db_x >= H.size_x || db_z >= H.size_z)
                        continue;

                    DetailSlot& S = m_slots[db_z * H.size_x + db_x];
                    if (slot_empty(S))
                        continue;

                    float gain[dm_obj_in_slot]{}, chance[dm_obj_in_slot]{};
                    for (u32 i = 0; i < dm_obj_in_slot; ++i)
                    {
                        const u32 id = S.r_id(i);
                        if (id != DetailSlot::ID_Empty && id < m_dm.objects.size())
                        {
                            C.types |= u64(1) << id;
                            gain[i] = m_dm.objects[id].m_Flags.is(DO_NO_WAVING) ? 1.f : FillGain();
                        }
                    }
                    slot_chances(S, gain, chance);
                    for (u32 i = 0; i < dm_obj_in_slot; ++i)
                        shares[S.r_id(i)] += chance[i] / float(cluster_side * cluster_side);

                    const float sx = float(int(db_x) - H.offs_x) * DETAIL_SLOT_SIZE, sz = float(int(db_z) - H.offs_z) * DETAIL_SLOT_SIZE;
                    C.box.modify(Fvector{sx, S.r_ybase(), sz});
                    C.box.modify(Fvector{sx + DETAIL_SLOT_SIZE, S.r_ybase() + S.r_yheight(), sz + DETAIL_SLOT_SIZE});
                }
            }

            if (C.types)
            {
                // Blades stand up from the ground: up to the tallest model above the slot top
                float top{};
                C.share_first = m_shares.size();
                for (u64 m = C.types; m; m &= m - 1)
                {
                    const u32 t = std::countr_zero(m);
                    m_shares.push_back(shares[t]);
                    const CDetail& object = m_dm.objects[t];
                    top = std::max(top, object.bv_bb.max.y * object.m_fMaxScale * 2.f);
                }
                C.box.max.y += top;
                C.box.grow(EPS_L);

                Block& B = m_blocks[(cz / block_side) * m_bx + cx / block_side];
                B.vis.box.merge(C.box);
                B.grass = true;
            }
        }
    }

    for (Block& B : m_blocks)
        if (B.grass)
            B.vis.box.getsphere(B.vis.sphere.P, B.vis.sphere.R);
}

void DetailGPU::BlockRange(const float R, int& x0, int& x1, int& z0, int& z1) const
{
    const DetailHeader& H = m_dm.dtH;
    const auto block_of = [](const float w, const int offs, const u32 count) {
        return std::clamp(iFloor((w / DETAIL_SLOT_SIZE + float(offs)) / float(cluster_side * block_side)), 0, int(count) - 1);
    };
    x0 = block_of(m_eye.x - R, H.offs_x, m_bx);
    x1 = block_of(m_eye.x + R, H.offs_x, m_bx);
    z0 = block_of(m_eye.z - R, H.offs_z, m_bz);
    z1 = block_of(m_eye.z + R, H.offs_z, m_bz);
}

// The curve of grass_gpu_cull.cs
float DetailGPU::Threshold(const float dist, const float d0) const
{
    const float fade = std::min((m_radius - dist) * m_fade_inv, 1.f);
    if (fade <= 0.f)
        return 0.f;
    return m_near_fraction * fade * (dist <= d0 ? 1.f : _sqr(d0 / dist));
}

// The pages of all the clusters with grass in the radius (as they are generated: gen_ahead closer) against the pool: the farthest near
// distance that leaves a tenth of it free.
void DetailGPU::FitPool(const float R)
{
    ZoneScoped;

    // Every frame the block rows of its phase; the scale when all the phases are gathered
    if (m_fit_phase == 0)
        m_fit_d.clear();
    int x0, x1, z0, z1;
    BlockRange(R, x0, x1, z0, z1);
    for (int bz = z0; bz <= z1; ++bz)
    {
        if (u32(bz) % fit_frames != m_fit_phase)
            continue;
        for (int bx = x0; bx <= x1; ++bx)
        {
            const Block& B = m_blocks[u32(bz) * m_bx + u32(bx)];
            if (!B.grass || distance_to_box(m_eye, B.vis.box) >= R)
                continue;
            const u32 cx_end = std::min(u32(bx + 1) * block_side, m_cx), cz_end = std::min(u32(bz + 1) * block_side, m_cz);
            for (u32 cz = u32(bz) * block_side; cz < cz_end; ++cz)
            {
                for (u32 cx = u32(bx) * block_side; cx < cx_end; ++cx)
                {
                    const Cluster& C = m_clusters[cz * m_cx + cx];
                    if (!C.types)
                        continue;
                    const float d = distance_to_box(m_eye, C.box);
                    if (d < R)
                        m_fit_d.push_back(m_shadows && ShadowFade(C.box) > 0.f ? 0.f : std::max(d - gen_ahead, 0.f)); // the sun shadows: all the ranks
                }
            }
        }
    }

    if (++m_fit_phase < fit_frames)
        return;
    m_fit_phase = 0;

    const auto pages_at = [&](const float d0) {
        u64 n{};
        for (const float d : m_fit_d)
            n += pages_of(Threshold(d, d0));
        return n;
    };

    const u64 budget = u64(m_pool_limit) * 9 / 10;
    u64 need = pages_at(R);
    if (need <= budget)
        m_near_target = R;
    else
    {
        float lo = 0.f, hi = R;
        for (int i = 0; i < 10; ++i)
        {
            const float d0 = 0.5f * (lo + hi);
            (pages_at(d0) <= budget ? lo : hi) = d0;
        }
        // Nearer at once (the pool), farther only by 2% (no churn as the camera moves)
        if (lo < m_near_target || lo > m_near_target * 1.02f)
            m_near_target = lo;
        need = budget;
    }

    // The pool sized for the radius now, not when the camera runs into the grass: a buffer of tens of MB made then is a hitch
    const u32 want = u32(std::min<u64>(m_pool_limit, need + need / 8 + pool_reserve));
    if (want > m_pool_pages && !m_pool_old)
    {
        ZoneScopedN("DetailGPU::GrowPool");
        if (!GrowPool(want))
        {
            Msg("! [%s] the grass pool can't grow to [%u] blades", __FUNCTION__, want * page_blades);
            m_pool_limit = m_pool_pages;
        }
    }
}

u32 DetailGPU::PagesNeeded(const float dist) const { return pages_of(Threshold(dist, m_near)); }

u32 DetailGPU::PagesAhead(const float dist) const { return PagesNeeded(std::max(dist - gen_ahead, 0.f)); }

// The blades in the sun shadows: the last cascade with grass (render_sun::render_cascade) of this frame, read by the Calc and the Cull
// of the next
void DetailGPU::SunCascades(const sun::cascade* cascades)
{
    m_shadows = cascades && ps_r2_ls_flags.test(R2FLAG_SUN_DETAILS);
    if (!m_shadows)
        return;

    const Fmatrix& M = cascades[u32(ps_ssfx_grass_shadows.x)].cull_xform;
    constexpr float k = 1.f / shadow_fade;
    m_shadow_box[0].set(M._11 * k, M._21 * k, M._31 * k, M._41 * k);
    m_shadow_box[1].set(M._12 * k, M._22 * k, M._32 * k, M._42 * k);
}

// The box nearest to the cascade centre (the Chebyshev distance in its x, y), as grass_gpu_cull.cs: > 0 in the cascade, at most 1
float DetailGPU::ShadowFade(const Fbox& box) const
{
    Fvector c, h;
    box.get_CD(c, h);
    float edge{};
    for (const Fvector4& r : m_shadow_box)
        edge = std::max(edge, std::abs(r.x * c.x + r.y * c.y + r.z * c.z + r.w) - std::abs(r.x * h.x) - std::abs(r.y * h.y) - std::abs(r.z * h.z));
    return std::clamp(1.f / shadow_fade - edge, 0.f, 1.f);
}

u32 DetailGPU::ShadowPages(const Fbox& box, const float dist) const
{
    return m_shadows ? pages_of(std::min(Threshold(dist, flt_max) * ShadowFade(box) / (1.f - shrink_width), m_near_fraction)) : 0;
}

void DetailGPU::FreePages(Resident& r, const u32 keep)
{
    while (r.pages_n > keep)
        m_free_pages.push_back(r.pages[--r.pages_n]);
}

void DetailGPU::RemoveResident(const u32 index)
{
    m_clusters[m_residents[index].cluster].resident = u32(-1);
    if (index != m_residents.size() - 1)
    {
        m_residents[index] = m_residents.back();
        m_clusters[m_residents[index].cluster].resident = index;
    }
    m_residents.pop_back();
}

void DetailGPU::FreeAll()
{
    for (Resident& r : m_residents)
    {
        FreePages(r, 0);
        m_clusters[r.cluster].resident = u32(-1);
    }
    m_residents.clear();
}

// Free the far clusters, trim the ones over their need by a half (against back and forth; exactly when the pool is short)
void DetailGPU::TrimResidents(const float R)
{
    // The pool nearly full: no slack, the pages go to the clusters short of them
    const bool pressed = m_free_pages.size() < pool_reserve;
    // A round once the needs changed (the camera moved by a quarter of a cluster, the density), at once when pressed;
    // a part of the residents per frame: all of them in 8 frames, 4 when pressed
    if (m_trim_cursor >= m_residents.size())
    {
        const Fvector key{m_near, m_near_fraction, m_radius};
        if (!pressed && m_trim_key == key && m_eye.distance_to_sqr(m_trim_eye) < _sqr(cluster_size / 4))
            return;
        m_trim_cursor = 0;
        m_trim_eye = m_eye;
        m_trim_key = key;
    }
    u32 count = u32(m_residents.size()) / (pressed ? 4 : 8) + 1;
    while (count-- && m_trim_cursor < m_residents.size())
    {
        const u32 i = m_trim_cursor;
        Resident& r = m_residents[i];
        const float d = distance_to_box(m_eye, m_clusters[r.cluster].box);
        const u32 need = d > R * 1.1f ? 0 : std::max(PagesAhead(d), ShadowPages(m_clusters[r.cluster].box, d));
        if (r.pages_n > (pressed ? need : need + need / 2 + 1) || need == 0)
            FreePages(r, need);
        if (!r.pages_n)
        {
            RemoveResident(i); // the last one moved here: the next
            continue;
        }
        ++m_trim_cursor;
    }
}

// Background task: the slots and the ground triangles of the requested clusters (nearest first), in a time budget
void DetailGPU::PrepareGround()
{
    ZoneScoped;

    CTimerBase timer;
    timer.Start();

    for (const u32 cluster_id : m_ground_request)
    {
        if (!m_ground_done.empty() && timer.GetElapsed_sec() > ground_budget)
            break;
        if (!BuildGround(cluster_id))
            break;
    }
}

bool DetailGPU::BuildGround(const u32 cluster_id)
{
    const DetailHeader& H = m_dm.dtH;
    const u32 cx = cluster_id % m_cx, cz = cluster_id / m_cx;
    const float ox = float(int(cx * cluster_side) - H.offs_x) * DETAIL_SLOT_SIZE, oz = float(int(cz * cluster_side) - H.offs_z) * DETAIL_SLOT_SIZE;
    constexpr u32 slots_n = cluster_side * cluster_side;

    Ground g{};
    g.cluster = cluster_id;
    Fbox boxes[slots_n];
    for (u32 z = 0; z < cluster_side; ++z)
    {
        for (u32 x = 0; x < cluster_side; ++x)
        {
            SlotIn& in = g.slots[z * cluster_side + x];
            const u32 db_x = cx * cluster_side + x, db_z = cz * cluster_side + z;
            if (db_x < H.size_x && db_z < H.size_z)
                in.raw = m_slots[db_z * H.size_x + db_x];
            else
                for (u32 i = 0; i < dm_obj_in_slot; ++i)
                    in.raw.w_id(i, DetailSlot::ID_Empty);

            Fbox& box = boxes[z * cluster_side + x];
            box.min.set(ox + x * DETAIL_SLOT_SIZE, in.raw.r_ybase(), oz + z * DETAIL_SLOT_SIZE);
            box.max.set(box.min.x + DETAIL_SLOT_SIZE, in.raw.r_ybase() + in.raw.r_yheight(), box.min.z + DETAIL_SLOT_SIZE);
            box.grow(EPS_L);
        }
    }

    // The ground: one query of the cluster box, each triangle to the slots its bounds reach (cache_Decompress queries each slot box;
    // a few more triangles change nothing, the ray test is exact). Only the ones of the ground (m_ground_mtl) a ray down can hit.
    for (auto& list : m_slot_tris)
        list.clear();

    CDB::MODEL* model = g_pGameLevel->ObjectSpace.GetStaticModel();
    const CDB::TRI* tris = g_pGameLevel->ObjectSpace.GetStaticTris();
    const Fvector* verts = g_pGameLevel->ObjectSpace.GetStaticVerts();

    Fvector bC, bD;
    m_clusters[cluster_id].box.get_CD(bC, bD);
    m_xrc.box_query(CDB::OPT_FULL_TEST, model, bC, bD);

    u32 total{};
    for (u32 i = 0, n = m_xrc.r_count(); i < n; ++i)
    {
        const CDB::TRI& T = tris[m_xrc.r_begin()[i].id];
        if (!m_dm.m_ground_mtl[T.material])
            continue;

        const TriIn tri{{verts[T.verts[0]], verts[T.verts[1]], verts[T.verts[2]]}};
        Fvector e1, e2, n_up;
        e1.sub(tri.v[1], tri.v[0]);
        e2.sub(tri.v[2], tri.v[0]);
        n_up.crossproduct(e1, e2);
        if (n_up.y <= 0.f)
            continue;

        Fbox tb;
        tb.invalidate();
        for (const Fvector& v : tri.v)
            tb.modify(v);

        const auto slot_of = [](const float w, const float o) { return std::clamp(iFloor((w - o) / DETAIL_SLOT_SIZE), 0, int(cluster_side) - 1); };
        const int x0 = slot_of(tb.min.x, ox), x1 = slot_of(tb.max.x, ox), z0 = slot_of(tb.min.z, oz), z1 = slot_of(tb.max.z, oz);
        for (int z = z0; z <= z1; ++z)
        {
            for (int x = x0; x <= x1; ++x)
            {
                const u32 s = u32(z) * cluster_side + u32(x);
                if (slot_empty(g.slots[s].raw) || !tb.intersect(boxes[s]) || m_slot_tris[s].size() == max_slot_tris)
                    continue;
                m_slot_tris[s].push_back(tri);
                ++total;
            }
        }
    }

    // All the ground of a task fits the generation of one frame
    if (m_ground_tris.size() + total > max_gen_tris)
        return false;

    g.tri_first = m_ground_tris.size();
    for (u32 s = 0; s < slots_n; ++s)
    {
        g.slots[s].tri_first = m_ground_tris.size() - g.tri_first; // relative to the cluster's first triangle
        g.slots[s].tri_count = m_slot_tris[s].size();
        m_ground_tris.insert(m_ground_tris.end(), m_slot_tris[s].begin(), m_slot_tris[s].end());
    }
    g.tri_count = total;
    m_ground_done.push_back(g);
    return true;
}

// A generation job of the ranks [r.pages_n, pages_to) of a cluster with its ground ready
bool DetailGPU::AddJob(const Ground& g, Resident& r, const u32 pages_to)
{
    if (m_free_pages.empty())
    {
        if (!m_pool_full_logged)
        {
            m_pool_full_logged = true;
            Msg("! [%s] the grass pool is full ([%u] blades)", __FUNCTION__, m_pool_pages * page_blades);
        }
        return false;
    }
    VERIFY(m_jobs.size() < max_gen_jobs && m_gen_tris.size() + g.tri_count <= max_gen_tris); // a task's ground: at most these

    Job& job = m_jobs.emplace_back();
    job.cluster = g.cluster;
    job.rank_first = r.pages_n * page_blades;
    job.pages_n = 0;
    job.slot_first = m_gen_slots.size();

    const u32 tri_base = m_gen_tris.size();
    for (const SlotIn& slot : g.slots)
    {
        SlotIn& in = m_gen_slots.emplace_back(slot);
        in.tri_first += tri_base;
    }
    m_gen_tris.insert(m_gen_tris.end(), m_ground_tris.begin() + g.tri_first, m_ground_tris.begin() + g.tri_first + g.tri_count);

    while (r.pages_n < pages_to && !m_free_pages.empty())
    {
        const u16 page = m_free_pages.back();
        m_free_pages.pop_back();
        r.pages[r.pages_n++] = page;
        job.pages[job.pages_n++] = page;
    }

    return true;
}

void DetailGPU::Calc()
{
    ZoneScoped;

    m_vis_pages.clear();

    // The last jobs not dispatched (Render skipped the frame): kept, their pages already count as generated
    const bool can_generate = m_jobs_done;
    if (can_generate)
    {
        m_jobs.clear();
        m_gen_slots.clear();
        m_gen_tris.clear();
    }

    m_eye = Device.vCameraPosition;

    CFrustum view;
    view.CreateFromMatrix(Device.mFullTransform, FRUSTUM_P_LRTB + FRUSTUM_P_FAR);
    m_planes_n = std::min(u32(view.p_count), u32(std::size(m_planes)));
    for (u32 i = 0; i < m_planes_n; ++i)
        m_planes[i].set(view.planes[i].n.x, view.planes[i].n.y, view.planes[i].n.z, view.planes[i].d);

    const float R = float(ps_r__detail_radius);
    // The positions of CDetailManager::cache_Decompress: (size + 1)^2 per slot, its edges shared with the neighbours
    m_near_fraction = std::min(1.f, _sqr(float(iCeil(DETAIL_SLOT_SIZE / ps_current_detail_density) + 1)) * _sqr(cluster_side) / float(cluster_ranks));
    m_radius = R;
    m_fade_inv = 1.f / (radius_fade * R);

    // The card distance of a model: its typical blade card_pixels tall on the screen; the flat ones (CreateCards) have no cards
    const float pixels_per_m = Device.mProject._22 * 0.5f * float(Device.dwHeight) / card_pixels;
    float reach{};
    for (u32 t = 0; t < m_dm.objects.size(); ++t)
    {
        const CDetail& object = m_dm.objects[t];
        const float scale = (object.m_fMinScale * 0.5f + object.m_fMaxScale * 0.9f) * 0.5f * ps_current_detail_scale;
        m_card_d2[t] = (m_upright >> t) & 1 ? _sqr((object.bv_bb.max.y - object.bv_bb.min.y) * scale * pixels_per_m) : flt_max;
        reach = std::max(reach, blade_radius(object) * object.m_fMaxScale * 0.9f * ps_current_detail_scale);
    }
    // The clusters in the view: a blade reaches past the edge of its cluster
    for (int i = 0; i < view.p_count; ++i)
        view.planes[i].d -= reach;

    FitPool(R);
    // Eased: the threshold moves slowly, the blades shrink and grow instead of popping; the first fit at once
    m_near = m_near > 0.f ? m_near + (m_near_target - m_near) * 0.1f : m_near_target;
    if (std::abs(m_near_target - m_near) < 0.005f * m_near_target)
        m_near = m_near_target;
    TracyPlot("grass near", m_near);

    {
        ZoneScopedN("DetailGPU::Calc trim");
        TrimResidents(R);
    }

    // Clusters in the radius, block by block: the ones to cull for the view (frustum, HOM of the block; nearest first) and for the sun
    // shadows (in the cascade), the ones short of ranks (to generate, seen or not: no pop-in when the camera turns; out of sight checked
    // every 4th frame, far blocks every 16th)
    m_visible.clear();
    m_wanted.clear();
    {
        ZoneScopedN("DetailGPU::Calc clusters");
        int x0, x1, z0, z1;
        BlockRange(R, x0, x1, z0, z1);
        for (int bz = z0; bz <= z1; ++bz)
        {
            for (int bx = x0; bx <= x1; ++bx)
            {
                Block& B = m_blocks[u32(bz) * m_bx + u32(bx)];
                if (!B.grass)
                    continue;
                const float db = distance_to_box(m_eye, B.vis.box);
                if (db >= R)
                    continue;

                u32 block_mask = view.getMask();
                const bool in_view = view.testAABB(&B.vis.box.min.x, block_mask) != fcvNone && RImplementation.HOM.visible(B.vis);
                const bool in_shadow = m_shadows && ShadowFade(B.vis.box) > 0.f;
                // Out of sight: every 4th frame, far blocks every 16th (their need changes slowly), spread over the frames
                const u32 period_mask = db < far_check ? 3 : 15;
                if (!in_view && !in_shadow && ((u32(bx + bz * 5) + Device.dwFrame) & period_mask) != 0)
                    continue;

                const u32 cx_end = std::min(u32(bx + 1) * block_side, m_cx), cz_end = std::min(u32(bz + 1) * block_side, m_cz);
                for (u32 cz = u32(bz) * block_side; cz < cz_end; ++cz)
                {
                    for (u32 cx = u32(bx) * block_side; cx < cx_end; ++cx)
                    {
                        const u32 id = cz * m_cx + cx;
                        const Cluster& C = m_clusters[id];
                        if (!C.types)
                            continue;

                        const float d = distance_to_box(m_eye, C.box);
                        if (d >= R)
                            continue;

                        const u32 need = PagesNeeded(d), shadow = in_shadow ? ShadowPages(C.box, d) : 0;
                        if (std::max(need, shadow) > (C.resident == u32(-1) ? 0 : m_residents[C.resident].pages_n))
                            m_wanted.emplace_back(d, id);

                        u32 mask = block_mask;
                        const u32 seen = in_view && view.testAABB(&C.box.min.x, mask) != fcvNone ? need : 0;
                        if (seen || shadow)
                            m_visible.push_back({d, id, seen, shadow});
                    }
                }
            }
        }

        // Nearest first, to 2 m (finer order does not matter): a counting sort
        constexpr float bucket = 2.f;
        m_bucket_first.assign(u32(R / bucket) + 2, 0);
        for (const Visible& v : m_visible)
            ++m_bucket_first[u32(v.d / bucket) + 1];
        for (u32 i = 1; i < m_bucket_first.size(); ++i)
            m_bucket_first[i] += m_bucket_first[i - 1];
        m_sorted.resize(m_visible.size());
        for (const Visible& v : m_visible)
            m_sorted[m_bucket_first[u32(v.d / bucket)]++] = v;
        m_visible.swap(m_sorted);
    }

    // Generation of the missing ranks, nearest first: the ground of the clusters is prepared by a background task (the CDB queries, any
    // number per frame), its result becomes the jobs of the next Calc; each cluster gets the ranks it needs gen_ahead closer
    const bool ground_idle = !m_ground_task.valid() || m_ground_task.wait_for(std::chrono::seconds(0)) == std::future_status::ready;

    if (can_generate && ground_idle)
    {
        ZoneScopedN("DetailGPU::Calc generate");
        if (m_ground_task.valid())
            m_ground_task.get();

        // New generation settings: all the grass again (no job and no ground of the old ones in flight)
        if (m_gen_fill != ps_r__grass_gpu_fill || m_gen_slope != ps_ssfx_terrain_grass_slope)
        {
            FreeAll();
            m_ground_done.clear();
            m_wanted.clear();
            m_gen_fill = ps_r__grass_gpu_fill;
            m_gen_slope = ps_ssfx_terrain_grass_slope;
            FillHoles();
            LoadClusters();
        }

        for (const Ground& g : m_ground_done)
        {
            Cluster& C = m_clusters[g.cluster];
            const float d = distance_to_box(m_eye, C.box);
            const u32 need = d < R ? std::max(PagesAhead(d), ShadowPages(C.box, d)) : 0;
            if (need <= (C.resident == u32(-1) ? 0 : m_residents[C.resident].pages_n))
                continue;

            if (C.resident == u32(-1))
            {
                C.resident = m_residents.size();
                Resident& added = m_residents.emplace_back();
                added.cluster = g.cluster;
                added.pages_n = 0;
            }
            Resident& r = m_residents[C.resident];
            if (!AddJob(g, r, need))
                break; // the rest is asked again
        }
        m_ground_done.clear();
        m_ground_tris.clear();

        // The next request: the nearest clusters still short of ranks
        m_ground_request.clear();
        const u32 count = std::min(max_gen_jobs, u32(m_wanted.size()));
        std::partial_sort(m_wanted.begin(), m_wanted.begin() + count, m_wanted.end());
        for (u32 i = 0; i < count; ++i)
        {
            const auto [d, id] = m_wanted[i];
            const Cluster& C = m_clusters[id];
            if (std::max(PagesNeeded(d), ShadowPages(C.box, d)) > (C.resident == u32(-1) ? 0 : m_residents[C.resident].pages_n))
                m_ground_request.push_back(id);
        }
        if (!m_ground_request.empty())
            m_ground_task = TTAPI->submit([this] { PrepareGround(); });
    }
    m_jobs_done = m_jobs.empty();

    // The pages to cull, the list sizes per detail model
    const u32 types = u32(m_dm.objects.size());
    float blades[max_lists]{}; // expected
    for (const Visible& v : m_visible)
    {
        const Cluster& C = m_clusters[v.cluster];
        if (C.resident == u32(-1))
            continue;

        // The pages of each list
        const Resident& r = m_residents[C.resident];
        const u32 view_pages = std::min(r.pages_n, v.view), shadow_pages = std::min(r.pages_n, v.shadow);
        const u32 pages = std::max(view_pages, shadow_pages);
        for (u32 p = 0; p < pages; ++p)
        {
            m_vis_pages.push_back(r.pages[p]);
            m_vis_pages.push_back(p * page_blades | (p < view_pages ? page_view : 0) | (p < shadow_pages ? page_shadow : 0));
        }

        // The nearest point of the cluster and its farthest against the card distance
        const float d2_far = distance_to_far_sqr(m_eye, C.box);
        const float* share = &m_shares[C.share_first];
        for (u64 m = C.types; m; m &= m - 1)
        {
            const u32 t = std::countr_zero(m);
            const float n = *share++ * float(page_blades);
            if (_sqr(v.d) <= m_card_d2[t])
                blades[t] += n * float(view_pages);
            if (d2_far > m_card_d2[t])
                blades[card_lists * types + t] += n * float(view_pages);
            blades[shadow_lists * types + t] += n * float(shadow_pages);
        }
    }

    // Room for the chance: 5 standard deviations of a count of random blades, the 2% of slot_chances, some for the lists of a few
    u32 base{};
    for (u32 l = 0; l < m_lists; ++l)
    {
        m_type_count[l] = blades[l] > 0.f ? u32(blades[l] * 1.02f + 5.f * _sqrt(blades[l])) + 16 : 0;
        m_type_base[l] = base;
        base += m_type_count[l];
    }

    bool buffers_ok;
    {
        ZoneScopedN("DetailGPU::Calc buffers");
        buffers_ok = EnsureList(base) && EnsurePages(m_vis_pages.size() / 2);
    }
    if (!buffers_ok)
    {
        // Out of video memory: nothing this frame
        m_vis_pages.clear();
        std::fill_n(m_type_count, m_lists, 0);
    }
}

void DetailGPU::Prepare(CBackend& cmd_list)
{
    ZoneScoped;
    PIX_EVENT_CTX(cmd_list, DetailGPU_Prepare);
    GPU_ZONE_STR(cmd_list, gpu_zone_grass_prepare, "GRASS_PREPARE");

    auto* context = HW.get_context(cmd_list.context_id);

    // The pool grew: its blades into the new one, before the jobs write the new pages
    if (m_pool_old)
    {
        context->CopySubresourceRegion(m_pool, 0, 0, 0, 0, m_pool_old, 0, nullptr);
        _RELEASE(m_pool_old);
    }

    if (!m_jobs_done)
    {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(context->Map(m_slots_in, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
        {
            std::memcpy(mapped.pData, m_gen_slots.data(), m_gen_slots.size() * sizeof(SlotIn));
            context->Unmap(m_slots_in, 0);
        }
        if (!m_gen_tris.empty() && SUCCEEDED(context->Map(m_tris_in, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
        {
            std::memcpy(mapped.pData, m_gen_tris.data(), m_gen_tris.size() * sizeof(TriIn));
            context->Unmap(m_tris_in, 0);
        }

        static const shared_str c_pages{"gg_gen_pages"};
        cmd_list.set_CS(m_cs_gen);
        cmd_list.set_Constants(&m_cs_gen->constants);
        cmd_list.set_c("gg_still", m_still[0], m_still[1], m_still[2], m_still[3]);

        const DetailHeader& H = m_dm.dtH;
        for (const Job& job : m_jobs)
        {
            const u32 cx = job.cluster % m_cx, cz = job.cluster / m_cx;
            const float ox = float(int(cx * cluster_side) - H.offs_x) * DETAIL_SLOT_SIZE, oz = float(int(cz * cluster_side) - H.offs_z) * DETAIL_SLOT_SIZE;

            // Only the pages of the job: the groups past them do not exist
            float pages[cluster_pages];
            for (u32 p = 0; p < job.pages_n; ++p)
                pages[p] = float(job.pages[p]);

            cmd_list.set_c("gg_gen_origin", ox, oz, float(cx), float(cz));
            cmd_list.set_c("gg_gen_job", float(job.slot_first), float(job.rank_first), m_gen_slope, FillGain());
            cmd_list.set_ConstantDirect(c_pages, pages, job.pages_n * sizeof(float));
            // Dispatch unbinds them
            cmd_list.set_CS_SRV(0, m_slots_in_srv);
            cmd_list.set_CS_SRV(1, m_tris_in_srv);
            cmd_list.set_CS_UAV(0, m_pool_uav);
            cmd_list.Dispatch(job.pages_n, 1, 1);
        }
        m_jobs_done = true;
    }
}

void DetailGPU::Cull(CBackend& cmd_list, ID3D11ShaderResourceView* depth, const u32 width, const u32 height)
{
    ZoneScoped;
    PIX_EVENT_CTX(cmd_list, DetailGPU_Cull);
    GPU_ZONE_STR(cmd_list, gpu_zone_grass_cull, "GRASS_CULL");

    auto* context = HW.get_context(cmd_list.context_id);

    // No pages: every list count 0, the args not read
    const u32 pages_n = m_vis_pages.size() / 2;
    if (!pages_n)
        return;
    for (u32 l = 0; l < m_lists; ++l)
        m_args_cpu[l * 5 + 4] = m_type_base[l]; // StartInstanceLocation: the first instance of the list
    context->UpdateSubresource(m_args, 0, nullptr, m_args_cpu, 0, 0);

    const u32 tiles_w = (width + tile_size - 1) / tile_size, tiles_h = (height + tile_size - 1) / tile_size;
    if (tiles_w != m_tiles_w || tiles_h != m_tiles_h)
    {
        _RELEASE(m_tiles_srv);
        _RELEASE(m_tiles_uav);
        _RELEASE(m_tiles);
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = tiles_w;
        desc.Height = tiles_h;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R32_FLOAT;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        if (SUCCEEDED(HW.pDevice->CreateTexture2D(&desc, nullptr, &m_tiles)))
        {
            HW.pDevice->CreateShaderResourceView(m_tiles, nullptr, &m_tiles_srv);
            HW.pDevice->CreateUnorderedAccessView(m_tiles, nullptr, &m_tiles_uav);
        }
        m_tiles_w = tiles_w;
        m_tiles_h = tiles_h;
    }
    if (!m_tiles_srv || !m_tiles_uav)
        return;

    {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context->Map(m_pages, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
            return;
        std::memcpy(mapped.pData, m_vis_pages.data(), m_vis_pages.size() * sizeof(u32));
        context->Unmap(m_pages, 0);
    }

    Fvector4 types[max_types]{}, cabin[4]{};
    u32 lists[max_lists][4]{};
    for (u32 t = 0; t < m_dm.objects.size(); ++t)
    {
        const CDetail& object = m_dm.objects[t];
        types[t].set(object.bv_sphere.P.y, blade_radius(object), object.m_fMinScale * 0.5f * ps_current_detail_scale,
                     object.m_fMaxScale * 0.9f * ps_current_detail_scale);
    }
    for (u32 l = 0; l < m_lists; ++l)
    {
        lists[l][0] = m_type_base[l];
        lists[l][1] = m_type_count[l];
    }
    if (vehicle_cabin.active)
    {
        const Fmatrix& M = vehicle_cabin.world_to_box;
        cabin[0].set(M._11, M._21, M._31, M._41);
        cabin[1].set(M._12, M._22, M._32, M._42);
        cabin[2].set(M._13, M._23, M._33, M._43);
        cabin[3].set(vehicle_cabin.half.x, vehicle_cabin.half.y, vehicle_cabin.half.z, 1.f);
    }

    // The farthest depth per tile: the depth target unbound to be read (phase_scene_begin binds it again)
    cmd_list.set_ZB(nullptr);
    cmd_list.set_CS(m_cs_tiles);
    cmd_list.set_Constants(&m_cs_tiles->constants);
    cmd_list.set_CS_SRV(0, depth);
    cmd_list.set_CS_UAV(0, m_tiles_uav);
    cmd_list.Dispatch(tiles_w, tiles_h, 1);

    static const shared_str c_planes{"gg_planes"}, c_shadow_box{"gg_shadow_box"}, c_types{"gg_types"}, c_lists{"gg_lists"}, c_cards{"gg_cards"},
        c_cabin{"gg_cabin"};
    cmd_list.set_CS(m_cs_cull);
    cmd_list.set_Constants(&m_cs_cull->constants);
    cmd_list.set_c("gg_eye", m_eye.x, m_eye.y, m_eye.z, float(m_dm.objects.size()));
    cmd_list.set_ConstantDirect(c_planes, m_planes, sizeof m_planes);
    cmd_list.set_c("gg_thin", m_near_fraction, m_near_fraction * _sqr(m_near), m_radius, m_fade_inv);
    cmd_list.set_c("gg_cull_misc", float(m_planes_n), 1.f / shrink_width, 1.f / std::max(m_near, 1.f), 0.f);
    const Fmatrix& P = Device.mProject;
    cmd_list.set_c("gg_vp", Device.mFullTransform);
    cmd_list.set_c("gg_occ", float(width) / tile_size, float(height) / tile_size, float(tiles_w - 1), float(tiles_h - 1));
    cmd_list.set_c("gg_occ_depth", P._11 * 0.5f * float(width) / tile_size, P._22 * 0.5f * float(height) / tile_size, P._33, P._43);
    cmd_list.set_c("gg_shadow", 1.f / shadow_fade, m_near_fraction / (1.f - shrink_width), 0.f, 0.f);
    cmd_list.set_ConstantDirect(c_shadow_box, m_shadow_box, sizeof m_shadow_box);
    cmd_list.set_ConstantDirect(c_types, types, sizeof types);
    cmd_list.set_ConstantDirect(c_lists, lists, m_lists * sizeof lists[0]);
    cmd_list.set_ConstantDirect(c_cards, m_card_d2, sizeof m_card_d2);
    cmd_list.set_ConstantDirect(c_cabin, cabin, sizeof cabin);
    cmd_list.set_CS_SRV(0, m_pool_srv);
    cmd_list.set_CS_SRV(1, m_pages_srv);
    cmd_list.set_CS_SRV(2, m_tiles_srv);
    cmd_list.set_CS_UAV(0, m_list_uav);
    cmd_list.set_CS_UAV(1, m_args_uav);
    cmd_list.Dispatch(pages_n, 1, 1);
}

void DetailGPU::Render(CBackend& cmd_list, const bool shadows, light* L)
{
    ZoneScoped;
    PIX_EVENT_CTX(cmd_list, DetailGPU_Render);

    // The sun shadows: their own lists (in the cascade); the view and the lights: the view lists, then the cards
    const bool sun = shadows && !L;

    Fvector4 light_sphere{};
    if (L)
        light_sphere.set(L->position.x, L->position.y, L->position.z, _sqr(L->range) * 1.05f);

    // The view: the G-buffer by the alpha test, one pass (a depth pass first costs a second pass of the geometry and of the same pixels,
    // more than the shading it spares); the shadows: the depth only
    const u32 types = u32(m_dm.objects.size());
    const u32 element = shadows ? depth_element : 0;
    const SPass* last_pass{};
    constexpr u32 strides[]{vertex_size, instance_size}, offsets[]{0, 0};
    for (u32 i = 0; i < (sun ? 1 : 2) * types; ++i)
    {
        const u32 t = i % types, group = i / types; // the view, then the cards
        const bool cards = !sun && group == card_lists;
        const u32 list = (sun ? shadow_lists : group) * types + t;
        if (!m_type_count[list])
            continue;

        CDetail& object = m_dm.objects[t];
        if (ref_pass& pass = object.shader_gpu->E[element]->passes[0]; !last_pass || !pass->equal(*last_pass))
        {
            last_pass = pass._get();
            CDetailManager::SetupCBuffer(cmd_list, pass, shadows);
            cmd_list.set_c("gg_draw_eye", m_eye.x, m_eye.y, m_eye.z, 0.f);
            cmd_list.set_c("gg_light", light_sphere);
        }

        cmd_list.set_c("gg_draw", float((object.m_Flags.is(DO_NO_WAVING) ? 1 : 0) | (cards ? 2 : 0)), sun ? 0.f : 1.f / std::max(m_near, 1.f),
                       object.m_fMaxScale * 0.9f * ps_current_detail_scale, 0.f);
        ID3DVertexBuffer* const vbs[]{cards ? m_card_vb : object.DetailVb, m_list};
        cmd_list.set_Format(&*m_decl);
        cmd_list.set_Vertices_Forced(2, vbs, strides, offsets);
        cmd_list.set_Indices(cards ? m_card_ib : object.DetailIb);
        cmd_list.RenderIndirect(m_args, list * args_stride);
    }
}
