// HOM.cpp: implementation of the CHOM class.
//
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "HOM.h"

#include "dxDebugRender.h"
#include "dxUIRender.h"
#include "occRasterizer.h"
#include "../../xr_3da/GameFont.h"

#include "dxRenderDeviceRender.h"

#pragma pack(push, 4)
struct HOM_poly
{
    Fvector v1, v2, v3;
    u32 flags;
};
#pragma pack(pop)

static float area(const Fvector& v0, const Fvector& v1, const Fvector& v2)
{
    const float e1 = v0.distance_to(v1);
    const float e2 = v0.distance_to(v2);
    const float e3 = v1.distance_to(v2);

    const float p = (e1 + e2 + e3) / 2.f;
    return _sqrt(p * (p - e1) * (p - e2) * (p - e3));
}

void CHOM::Load()
{
    // Find and open file
    string_path fName;
    FS.update_path(fName, fsgame::level, fsgame::level_files::level_hom);
    if (!FS.exist(fName))
    {
        Msg(" WARNING: Occlusion map '%s' not found.", fName);
        return;
    }
    Msg("* Loading HOM: %s", fName);

    IReader* fs = FS.r_open(fName);

    // Load tris and merge them
    CDB::Collector CL;

    {
        IReader* S = fs->open_chunk(1);
        while (!S->eof())
        {
            HOM_poly P;
            S->r(&P, sizeof(P));
            CL.add_face_packed_D(P.v1, P.v2, P.v3, P.flags, 0.01f);
        }
        S->close();
    }

    FS.r_close(fs);

    // Determine adjacency
    xr_vector<u32> adjacency;
    CL.calc_adjacency(adjacency);

    // Create RASTER-triangles
    m_pTris = xr_alloc<occTri>(CL.getTS());

    for (size_t it{}; it < CL.getTS(); it++)
    {
        const CDB::TRI& clT = CL.getT()[it];
        occTri& rT = m_pTris[it];
        const Fvector& v0 = CL.getV()[clT.verts[0]];
        const Fvector& v1 = CL.getV()[clT.verts[1]];
        const Fvector& v2 = CL.getV()[clT.verts[2]];
        rT.adjacent[0] = (0xffffffff == adjacency[3 * it + 0]) ? ((occTri*)(-1)) : (m_pTris + adjacency[3 * it + 0]);
        rT.adjacent[1] = (0xffffffff == adjacency[3 * it + 1]) ? ((occTri*)(-1)) : (m_pTris + adjacency[3 * it + 1]);
        rT.adjacent[2] = (0xffffffff == adjacency[3 * it + 2]) ? ((occTri*)(-1)) : (m_pTris + adjacency[3 * it + 2]);
        rT.flags = static_cast<u32>(clT.dummy);
        rT.area = area(v0, v1, v2);
        if (rT.area < EPS_L)
        {
            Msg("! Invalid HOM triangle (%f,%f,%f)-(%f,%f,%f)-(%f,%f,%f)", VPUSH(v0), VPUSH(v1), VPUSH(v2));
        }
        rT.plane.build(v0, v1, v2);
        rT.skip = 0;
        rT.center.add(v0, v1).add(v2).div(3.f);
    }

    // Create AABB-tree
    m_pModel = xr_new<CDB::MODEL>();
    m_pModel->build(CL.getV(), CL.getVS(), CL.getT(), CL.getTS());
}

void CHOM::Unload()
{
    m_current.store(nullptr, std::memory_order_release);
    m_dbg_shader.reset();
    xr_delete(m_pModel);
    xr_free(m_pTris);
}

void CHOM::Render_DB(CFrustum& base, Fmatrix& xform_01)
{
    ZoneScoped;

    // Update projection matrices on every frame to ensure valid HOM culling
    constexpr float view_dim = occ_dim_0;
    constexpr Fmatrix m_viewport{view_dim / 2.f, 0.0f, 0.0f, 0.0f, 0.0f, -view_dim / 2.f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, view_dim / 2.f + 0 + 0, view_dim / 2.f + 0 + 0, 0.0f, 1.0f};
    constexpr Fmatrix m_viewport_01{1.f / 2.f, 0.0f, 0.0f, 0.0f, 0.0f, -1.f / 2.f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.f / 2.f + 0 + 0, 1.f / 2.f + 0 + 0, 0.0f, 1.0f};

    m_xform.mul(m_viewport, Device.mFullTransform);
    xform_01.mul(m_viewport_01, Device.mFullTransform);

    // Query DB
    xrc.frustum_query(0, m_pModel, base);
    if (0 == xrc.r_count())
        return;

    // Prepare
    CDB::RESULT* it = xrc.r_begin();
    CDB::RESULT* end = std::remove_if(it, xrc.r_end(), [&](const CDB::RESULT& _1) {
        const occTri& T = m_pTris[_1.id];
        return T.skip > Device.dwFrame;
    });

    const Fvector& COP = Device.vCameraPosition;
    std::sort(it, end, [&](const CDB::RESULT& _1, const CDB::RESULT& _2) {
        const occTri& t0 = m_pTris[_1.id];
        const occTri& t1 = m_pTris[_2.id];
        return COP.distance_to_sqr(t0.center) < COP.distance_to_sqr(t1.center);
    });

    // Build frustum with near plane only
    CFrustum clip;
    clip.CreateFromMatrix(Device.mFullTransform, FRUSTUM_P_NEAR);
    sPoly src, dst;
    u32 _frame = Device.dwFrame;

    FrustumTriangleCount = xrc.r_count();
    VisibleTriangleCount = 0;

    // Perfrom selection, sorting, culling
    for (; it != end; it++)
    {
        // Control skipping
        occTri& T = m_pTris[it->id];
        u32 next = _frame + ::Random.randI(3, 10);

        // Test for good occluder - should be improved :)
        if (!(T.flags || (T.plane.classify(COP) > 0)))
        {
            T.skip = next;
            continue;
        }

        // Access to triangle vertices
        CDB::TRI& t = m_pModel->get_tris()[it->id];
        const Fvector* v = m_pModel->get_verts();
        src.clear();
        dst.clear();
        src.push_back(v[t.verts[0]]);
        src.push_back(v[t.verts[1]]);
        src.push_back(v[t.verts[2]]);
        sPoly* P = clip.ClipPoly(src, dst);
        if (nullptr == P)
        {
            T.skip = next;
            continue;
        }

        // XForm and Rasterize.
        // A triangle that wrote no pixels is not skipped: most occluders are smaller than a cell and only get pixels through the edge connectors
        // of i_scan, which need an adjacent triangle in the neighbouring pixel. Skipping one starves its neighbours, they get skipped too and
        // come back on random frames: the buffer flickered with a still camera and covered ~20% less
        VisibleTriangleCount++;
        int limit = int(P->size()) - 1;
        for (int v = 1; v < limit; v++)
        {
            m_xform.transform(T.raster[0], (*P)[0]);
            m_xform.transform(T.raster[1], (*P)[v + 0]);
            m_xform.transform(T.raster[2], (*P)[v + 1]);
            Raster.rasterize(&T);
        }
    }
}

void CHOM::DispatchRender()
{
    // Objects culled since the previous build (all tasks)
    [[maybe_unused]] auto CulledLastFrame = CulledOutCount.exchange(0, std::memory_order_relaxed);
    TracyPlot("hom_culled", s64(CulledLastFrame));

    VisibleTriangleCount = 0;
    FrustumTriangleCount = 0;

    if (!Allowed())
        return;

    if (g_pGameLevel && !IsMainMenuActive())
    {
        ZoneScoped;

        CFrustum ViewBase;
        ViewBase.CreateFromMatrix(Device.mFullTransform, FRUSTUM_P_LRTB + FRUSTUM_P_FAR);

        // Build into the slot that is not published, then publish it: tests running meanwhile keep the previous frame's camera and depth
        const result* current = m_current.load(std::memory_order_acquire);
        result& back = current == &m_results[0] ? m_results[1] : m_results[0];

        Raster.clear();
        Render_DB(ViewBase, back.xform_01);
        Raster.propagade(back.depth);

        m_current.store(&back, std::memory_order_release);
    }
}

namespace
{
ICF bool xform_b0(Fvector2& min, Fvector2& max, float& minz, const Fmatrix& X, const float _x, const float _y, const float _z)
{
    const float z = _x * X._13 + _y * X._23 + _z * X._33 + X._43;
    if (z < EPS)
        return true;
    const float iw = 1.f / (_x * X._14 + _y * X._24 + _z * X._34 + X._44);
    min.x = max.x = (_x * X._11 + _y * X._21 + _z * X._31 + X._41) * iw;
    min.y = max.y = (_x * X._12 + _y * X._22 + _z * X._32 + X._42) * iw;
    minz = 0.f + z * iw;
    return false;
}
ICF bool xform_b1(Fvector2& min, Fvector2& max, float& minz, const Fmatrix& X, const float _x, const float _y, const float _z)
{
    float t;
    const float z = _x * X._13 + _y * X._23 + _z * X._33 + X._43;
    if (z < EPS)
        return true;
    const float iw = 1.f / (_x * X._14 + _y * X._24 + _z * X._34 + X._44);
    t = (_x * X._11 + _y * X._21 + _z * X._31 + X._41) * iw;
    if (t < min.x)
        min.x = t;
    else if (t > max.x)
        max.x = t;
    t = (_x * X._12 + _y * X._22 + _z * X._32 + X._42) * iw;
    if (t < min.y)
        min.y = t;
    else if (t > max.y)
        max.y = t;
    t = 0.f + z * iw;
    if (t < minz)
        minz = t;
    return false;
}
IC bool _visible(const Fbox& B, const Fmatrix& m_xform_01, const occDepthLevel& depth)
{
    // Find min/max points of xformed-box
    Fvector2 min, max;
    float z;
    if (xform_b0(min, max, z, m_xform_01, B.min.x, B.min.y, B.min.z))
        return true;
    if (xform_b1(min, max, z, m_xform_01, B.min.x, B.min.y, B.max.z))
        return true;
    if (xform_b1(min, max, z, m_xform_01, B.max.x, B.min.y, B.max.z))
        return true;
    if (xform_b1(min, max, z, m_xform_01, B.max.x, B.min.y, B.min.z))
        return true;
    if (xform_b1(min, max, z, m_xform_01, B.min.x, B.max.y, B.min.z))
        return true;
    if (xform_b1(min, max, z, m_xform_01, B.min.x, B.max.y, B.max.z))
        return true;
    if (xform_b1(min, max, z, m_xform_01, B.max.x, B.max.y, B.max.z))
        return true;
    if (xform_b1(min, max, z, m_xform_01, B.max.x, B.max.y, B.min.z))
        return true;
    return occRasterizer::test(depth, min.x, min.y, max.x, max.y, z, ps_r__hom_conservative != 0);
}
} // namespace

bool CHOM::visible(vis_data& vis)
{
    if (!Allowed())
        return true; // disabled - everything visible

    if (!vis.box.is_valid() || !_valid(vis.box))
        return true; // invalid box

    const result* r = m_current.load(std::memory_order_acquire);
    if (!r)
        return true; // nothing built yet

    if (vis.hom_tested == Device.dwFrame)
        return vis.hom_frame > vis.hom_tested; // tested on this frame - visible if hom_frame > that current

    if (Device.dwFrame < vis.hom_frame)
        return true; // visible for cached frames

    // Now, the test time comes
    // 0. The object was hidden, and we must prove that each frame - test | frame-old, tested-new, hom_res = false;
    // 1. The object was visible, but we must to re-check it - test | frame-new, tested-???, hom_res = true;
    // 2. New object slides into view - delay test| frame-old, tested-old, hom_res = ???;

    const u32 frame_current = Device.dwFrame;

    Device.Statistic->RenderCALC_HOM.Begin();
    const bool is_visible = _visible(vis.box, r->xform_01, r->depth);
    Device.Statistic->RenderCALC_HOM.End();

    if (is_visible)
        // visible - delay next test
        vis.hom_frame = frame_current + ::Random.randI(5 * 2, 5 * 5);
    else
        // hidden - schedule to next frame
        vis.hom_frame = frame_current;

    vis.hom_tested = frame_current;

    if (!is_visible)
        CulledOutCount.fetch_add(1, std::memory_order_relaxed);

    return is_visible;
}

bool CHOM::visible(sPoly& P) const // special case for traverse_sector
{
    if (!Allowed())
        return true;

    const result* r = m_current.load(std::memory_order_acquire);
    if (!r)
        return true;

    const Fmatrix& m_xform_01 = r->xform_01;

    // Find min/max points of xformed-box
    Fvector2 min, max;
    float z;

    if (xform_b0(min, max, z, m_xform_01, P.front().x, P.front().y, P.front().z))
        return true;
    for (u32 it = 1; it < P.size(); it++)
        if (xform_b1(min, max, z, m_xform_01, P[it].x, P[it].y, P[it].z))
            return true;
    return occRasterizer::test(r->depth, min.x, min.y, max.x, max.y, z, ps_r__hom_conservative != 0);
}

void CHOM::dbg_render()
{
    if (!psDeviceFlags.is(rsHomDraw) || !Allowed())
        return;

    if (const result* r = m_current.load(std::memory_order_acquire))
        dbg_draw_depth(*r);
}

// rs_dbg_hom_draw: the occlusion depth over the screen, one translucent cell per sample, red (near occluder) to green (100 m and farther).
// Cells without an occluder stay clear: anything there is never culled
void CHOM::dbg_draw_depth(const result& r)
{
    const occD clear_depth = occRasterizer::df_2_s32(1.f);

    u32 count = 0;
    for (const auto& row : r.depth)
        for (const occD d : row)
            if (d < clear_depth)
                ++count;
    if (!count)
        return;

    if (!m_dbg_shader)
    {
        m_dbg_shader = std::make_unique<dxUIShader>();
        m_dbg_shader->create("hud\\default", "ui\\ui_console");
    }

    // A sample sits on whole viewport coordinates (0..64 across the screen): draw the cell centered on it
    const float cell_w = static_cast<float>(Device.dwWidth) / occ_dim_0;
    const float cell_h = static_cast<float>(Device.dwHeight) / occ_dim_0;
    constexpr float far_dist = 100.f;

    UIRenderImpl.SetShader(*m_dbg_shader);
    UIRenderImpl.StartPrimitive(count * 6, IUIRender::ptTriList, IUIRender::pttTL);
    for (int y = 0; y < occ_dim_0; ++y)
    {
        for (int x = 0; x < occ_dim_0; ++x)
        {
            const occD d = r.depth[y][x];
            if (d >= clear_depth)
                continue;

            // NDC depth -> view distance
            const float ndc = static_cast<float>(d) / occQ_s32;
            const float dist = Device.mProject._43 / (ndc - Device.mProject._33);
            const float t = std::clamp(dist / far_dist, 0.f, 1.f);
            const u32 color = color_rgba(static_cast<u32>(255.f * (1.f - t)), static_cast<u32>(255.f * t), 0, 96);

            const float x0 = (static_cast<float>(x) - .5f) * cell_w, x1 = x0 + cell_w;
            const float y0 = (static_cast<float>(y) - .5f) * cell_h, y1 = y0 + cell_h;
            UIRenderImpl.PushPoint(x0, y1, 0.f, color, 0.f, 1.f);
            UIRenderImpl.PushPoint(x0, y0, 0.f, color, 0.f, 0.f);
            UIRenderImpl.PushPoint(x1, y1, 0.f, color, 1.f, 1.f);
            UIRenderImpl.PushPoint(x1, y1, 0.f, color, 1.f, 1.f);
            UIRenderImpl.PushPoint(x0, y0, 0.f, color, 0.f, 0.f);
            UIRenderImpl.PushPoint(x1, y0, 0.f, color, 1.f, 0.f);
        }
    }
    UIRenderImpl.FlushPrimitive();
}

void CHOM::stats()
{
    if (m_pModel)
    {
        CGameFont& F = *Device.Statistic->Font();
        F.OutNext("***** HOM *****");
        F.OutNext("   visible:  %2d", VisibleTriangleCount);
        F.OutNext("   frustum:  %2d", FrustumTriangleCount);
        F.OutNext("     total:  %2d", m_pModel->get_tris_count());
        F.OutNext("culled cnt:  %2d", CulledOutCount.load(std::memory_order_relaxed));
    }
}
