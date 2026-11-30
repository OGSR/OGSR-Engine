// SkeletonX.cpp: implementation of the CSkeletonX class.
//
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"

#include "../../xr_3da/Render.h"
#include "SkeletonX.h"
#include "SkeletonCustom.h"
#include "../../xr_3da/fmesh.h"
#include "../../xrCDB/cl_intersect.h"

//////////////////////////////////////////////////////////////////////
// Body Part
//////////////////////////////////////////////////////////////////////
void CSkeletonX::AfterLoad(CKinematics* parent, u16 child_idx)
{
    SetParent(parent);
    ChildIDX = child_idx;
}
void CSkeletonX::_Copy(CSkeletonX* B)
{
    Parent = nullptr;
    ChildIDX = B->ChildIDX;
    Vertices1W = B->Vertices1W;
    Vertices2W = B->Vertices2W;
    Vertices3W = B->Vertices3W;
    Vertices4W = B->Vertices4W;
    BonesUsed = B->BonesUsed;

    // caution - overlapped (union)
    cache_DiscardID = B->cache_DiscardID;
    cache_vCount = B->cache_vCount;
    cache_vOffset = B->cache_vOffset;
    RenderMode = B->RenderMode;
    RMS_boneid = B->RMS_boneid;
    RMS_bonecount = B->RMS_bonecount;

    m_Indices = B->m_Indices;
}

//////////////////////////////////////////////////////////////////////
void CSkeletonX::_Render(CBackend& cmd_list, ref_geom& hGeom, u32 vCount, u32 iOffset, u32 pCount)
{
    if (!visible)
        return;

    Parent->StoreVisualMatrix(cmd_list.xforms.m_w);
    cmd_list.set_xform_world_old(Parent->mOldWorldMartrix);

    cmd_list.stat.r.s_dynamic.add(vCount);
    switch (RenderMode)
    {
    case RM_SKINNING_SOFT: {
        ASSERT_FMT(RenderMode != RM_SKINNING_SOFT, "cannot use soft render!");
    }break;
    case RM_SINGLE: {
        Fmatrix W;
        W.mul_43(cmd_list.xforms.m_w, Parent->LL_GetTransform_R(u16(RMS_boneid)));
        Fmatrix O;
        O.mul_43(cmd_list.xforms.m_w_old, Parent->LL_GetTransform_R_old(u16(RMS_boneid)));
        cmd_list.set_xform_world(W);
        cmd_list.set_xform_world_old(O);
        cmd_list.set_Geometry(hGeom);
        cmd_list.Render(D3DPT_TRIANGLELIST, 0, 0, vCount, iOffset, pCount);
        cmd_list.stat.r.s_dynamic_inst.add(vCount);
    }
    break;
    case RM_SKINNING_1B:
    case RM_SKINNING_2B:
    case RM_SKINNING_3B:
    case RM_SKINNING_4B: {
        // transfer matrices
        static const shared_str s_bones_array_const{"sbones_array"}, s_bones_array_const_old{"sbones_array_old"};

        // The vertices only index BonesUsed: the shader reads the arrays no further than the highest of them, so only that prefix is uploaded
        // (cbuffers sbones / sbones_old in skin.h, see agent/render_REVIEW_cbuffers.md)
        u16 max_bone_id{};
        for (u32 mid = 0; mid < BonesUsed.size(); mid++)
            max_bone_id = std::max(max_bone_id, BonesUsed[mid]);
        const u32 used_size = (max_bone_id + 1u) * 3u * sizeof(Fvector4);

        Fvector4* c_bones_array = static_cast<Fvector4*>(cmd_list.get_ConstantDirectPrefix(s_bones_array_const, used_size));
        // nullptr in passes without motion vectors (shadow maps, distortion, glass...): their shaders don't declare the previous frame bones
        Fvector4* c_bones_array_old = static_cast<Fvector4*>(cmd_list.get_ConstantDirectPrefix(s_bones_array_const_old, used_size));

        if (!c_bones_array) [[unlikely]]
        {
            static bool logged{}; // чтоб не спамить в лог по сто раз за кадр.
            if (!logged)
            {
                logged = true;
                Msg("!![%s] Can't get/create bone array for model [%s] with [%u] used bones. Most likely, an incorrect shader is assigned there.", __FUNCTION__,
                    this->Parent->dbg_name.c_str(), BonesUsed.size());
            }
            return;
        }

        for (u32 mid = 0; mid < BonesUsed.size(); mid++)
        {
            u16 bone_id = BonesUsed[mid];
            int i = bone_id * 3;

            const auto& bone = Parent->LL_GetBoneInstance(bone_id);

            const Fmatrix& m = bone.mRenderTransform;

            c_bones_array[i + 0].set(m._11, m._21, m._31, m._41);
            c_bones_array[i + 1].set(m._12, m._22, m._32, m._42);
            c_bones_array[i + 2].set(m._13, m._23, m._33, m._43);

            if (c_bones_array_old)
            {
                const Fmatrix& m_old = bone.mRenderTransform_old;

                c_bones_array_old[i + 0].set(m_old._11, m_old._21, m_old._31, m_old._41);
                c_bones_array_old[i + 1].set(m_old._12, m_old._22, m_old._32, m_old._42);
                c_bones_array_old[i + 2].set(m_old._13, m_old._23, m_old._33, m_old._43);
            }
        }

        // render
        cmd_list.set_Geometry(hGeom);
        cmd_list.Render(D3DPT_TRIANGLELIST, 0, 0, vCount, iOffset, pCount);
        if (RM_SKINNING_1B == RenderMode)
            cmd_list.stat.r.s_dynamic_1B.add(vCount);
        else if (RM_SKINNING_2B == RenderMode)
            cmd_list.stat.r.s_dynamic_2B.add(vCount);
        else if (RM_SKINNING_3B == RenderMode)
            cmd_list.stat.r.s_dynamic_3B.add(vCount);
        else if (RM_SKINNING_4B == RenderMode)
            cmd_list.stat.r.s_dynamic_4B.add(vCount);
    }
    break;
    }

    cmd_list.set_xform_world_old(Fidentity);
}

void CSkeletonX::_Load(const char* N, IReader* data, u32& dwVertCount)
{
    xr_vector<u16> bids;

    // Load vertices
    R_ASSERT(data->find_chunk(OGF_VERTICES));

    constexpr u16 hw_bones_cnt = 254;

    u16 sw_bones_cnt = 0;

    u32 dwVertType, it/*, size, crc*/;
    dwVertType = data->r_u32();
    dwVertCount = data->r_u32();

    RenderMode = RM_SKINNING_SOFT;
    Render->shader_option_skinning(-1);

    switch (dwVertType)
    {
    case OGF_VERTEXFORMAT_FVF_1L: // 1-Link
    case 1: {
        //size = dwVertCount * sizeof(vertBoned1W);
        const vertBoned1W* pVO = (vertBoned1W*)data->pointer();

        for (it = 0; it < dwVertCount; ++it)
        {
            const vertBoned1W& VB = pVO[it];
            u16 mid = (u16)VB.matrix;

            if (bids.end() == std::find(bids.begin(), bids.end(), mid))
                bids.push_back(mid);

            sw_bones_cnt = _max(sw_bones_cnt, mid);
        }
        if (1 == bids.size())
        {
            // HW- single bone
            RenderMode = RM_SINGLE;
            RMS_boneid = *bids.begin();
            Render->shader_option_skinning(0);
        }
        else if (sw_bones_cnt <= hw_bones_cnt)
        {
            // HW- one weight
            RenderMode = RM_SKINNING_1B;
            RMS_bonecount = sw_bones_cnt + 1;
            Render->shader_option_skinning(1);
        }
        else
        {
            // software
            //crc = crc32(data->pointer(), size);
            Vertices1W.create(dwVertCount, (vertBoned1W*)data->pointer());
            Render->shader_option_skinning(-1);
        }
    }
    break;
    case OGF_VERTEXFORMAT_FVF_2L: // 2-Link
    case 2: {
        //size = dwVertCount * sizeof(vertBoned2W);
        const vertBoned2W* pVO = (vertBoned2W*)data->pointer();

        for (it = 0; it < dwVertCount; ++it)
        {
            const vertBoned2W& VB = pVO[it];
            sw_bones_cnt = _max(sw_bones_cnt, VB.matrix0);
            sw_bones_cnt = _max(sw_bones_cnt, VB.matrix1);

            if (bids.end() == std::find(bids.begin(), bids.end(), VB.matrix0))
                bids.push_back(VB.matrix0);

            if (bids.end() == std::find(bids.begin(), bids.end(), VB.matrix1))
                bids.push_back(VB.matrix1);
        }
        //.			R_ASSERT(sw_bones_cnt<=hw_bones_cnt);
        if (sw_bones_cnt <= hw_bones_cnt)
        {
            // HW- two weights
            RenderMode = RM_SKINNING_2B;
            RMS_bonecount = sw_bones_cnt + 1;
            Render->shader_option_skinning(2);
        }
        else
        {
            // software
            //crc = crc32(data->pointer(), size);
            Vertices2W.create(dwVertCount, (vertBoned2W*)data->pointer());
            Render->shader_option_skinning(-1);
        }
    }
    break;
    case OGF_VERTEXFORMAT_FVF_3L: // 3-Link
    case 3: {
        //size = dwVertCount * sizeof(vertBoned3W);
        const vertBoned3W* pVO = (vertBoned3W*)data->pointer();

        for (it = 0; it < dwVertCount; ++it)
        {
            const vertBoned3W& VB = pVO[it];
            for (unsigned short i : VB.m)
            {
                sw_bones_cnt = _max(sw_bones_cnt, i);

                if (bids.end() == std::find(bids.begin(), bids.end(), i))
                    bids.push_back(i);
            }
        }
        //.			R_ASSERT(sw_bones_cnt<=hw_bones_cnt);
        if ((sw_bones_cnt <= hw_bones_cnt))
        {
            RenderMode = RM_SKINNING_3B;
            RMS_bonecount = sw_bones_cnt + 1;
            Render->shader_option_skinning(3);
        }
        else
        {
            //crc = crc32(data->pointer(), size);
            Vertices3W.create(dwVertCount, (vertBoned3W*)data->pointer());
            Render->shader_option_skinning(-1);
        }
    }
    break;
    case OGF_VERTEXFORMAT_FVF_4L: // 4-Link
    case 4: {
        //size = dwVertCount * sizeof(vertBoned4W);
        const vertBoned4W* pVO = (vertBoned4W*)data->pointer();

        for (it = 0; it < dwVertCount; ++it)
        {
            const vertBoned4W& VB = pVO[it];

            for (unsigned short i : VB.m)
            {
                sw_bones_cnt = _max(sw_bones_cnt, i);

                if (bids.end() == std::find(bids.begin(), bids.end(), i))
                    bids.push_back(i);
            }
        }
        //.			R_ASSERT(sw_bones_cnt<=hw_bones_cnt);
        if (sw_bones_cnt <= hw_bones_cnt)
        {
            RenderMode = RM_SKINNING_4B;
            RMS_bonecount = sw_bones_cnt + 1;
            Render->shader_option_skinning(4);
        }
        else
        {
            //crc = crc32(data->pointer(), size);
            Vertices4W.create(dwVertCount, (vertBoned4W*)data->pointer());
            Render->shader_option_skinning(-1);
        }
    }
    break;
    default: FATAL("Invalid vertex type in skinned model '%s'", N); break;
    }
    if (bids.size() > 1)
    {
        //crc = crc32(&*bids.begin(), bids.size() * sizeof(u16));
        BonesUsed.create(bids.size(), &*bids.begin());
    }
}

bool CSkeletonX::has_visible_bones()
{
    if (RM_SINGLE == RenderMode)
        return Parent->LL_GetBoneVisible((u16)RMS_boneid);

    for (u32 it = 0; it < BonesUsed.size(); it++)
        if (Parent->LL_GetBoneVisible(BonesUsed[it]))
            return true;

    return false;
}

void get_pos_bones(const vertBoned1W& v, Fvector& p, CKinematics* Parent)
{
    const Fmatrix& xform = Parent->LL_GetBoneInstance((u16)v.matrix).mRenderTransform;
    xform.transform_tiny(p, v.P);
}

void get_pos_bones(const vertBoned2W& vert, Fvector& p, CKinematics* Parent)
{
    Fvector P0, P1;

    const Fmatrix& xform0 = Parent->LL_GetBoneInstance(vert.matrix0).mRenderTransform;
    const Fmatrix& xform1 = Parent->LL_GetBoneInstance(vert.matrix1).mRenderTransform;
    xform0.transform_tiny(P0, vert.P);
    xform1.transform_tiny(P1, vert.P);
    p.lerp(P0, P1, vert.w);
}

void get_pos_bones(const vertBoned3W& vert, Fvector& p, CKinematics* Parent)
{
    const Fmatrix& M0 = Parent->LL_GetBoneInstance(vert.m[0]).mRenderTransform;
    const Fmatrix& M1 = Parent->LL_GetBoneInstance(vert.m[1]).mRenderTransform;
    const Fmatrix& M2 = Parent->LL_GetBoneInstance(vert.m[2]).mRenderTransform;

    Fvector P0, P1, P2;
    M0.transform_tiny(P0, vert.P);
    P0.mul(vert.w[0]);
    M1.transform_tiny(P1, vert.P);
    P1.mul(vert.w[1]);
    M2.transform_tiny(P2, vert.P);
    P2.mul(1.0f - vert.w[0] - vert.w[1]);

    p = P0;
    p.add(P1);
    p.add(P2);
}
void get_pos_bones(const vertBoned4W& vert, Fvector& p, CKinematics* Parent)
{
    const Fmatrix& M0 = Parent->LL_GetBoneInstance(vert.m[0]).mRenderTransform;
    const Fmatrix& M1 = Parent->LL_GetBoneInstance(vert.m[1]).mRenderTransform;
    const Fmatrix& M2 = Parent->LL_GetBoneInstance(vert.m[2]).mRenderTransform;
    const Fmatrix& M3 = Parent->LL_GetBoneInstance(vert.m[3]).mRenderTransform;

    Fvector P0, P1, P2, P3;
    M0.transform_tiny(P0, vert.P);
    P0.mul(vert.w[0]);
    M1.transform_tiny(P1, vert.P);
    P1.mul(vert.w[1]);
    M2.transform_tiny(P2, vert.P);
    P2.mul(vert.w[2]);
    M3.transform_tiny(P3, vert.P);
    P3.mul(1.0f - vert.w[0] - vert.w[1] - vert.w[2]);

    p = P0;
    p.add(P1);
    p.add(P2);
    p.add(P3);
}

namespace
{
bool posed_bone_skipped(CKinematics* K, const xr_vector<bool>* skip, const u16 bone)
{
    return !K->LL_GetBoneVisible(bone) || (skip && bone < skip->size() && (*skip)[bone]);
}

bool posed_vertex_skipped(const vertBoned1W& v, CKinematics* K, const xr_vector<bool>* skip) { return posed_bone_skipped(K, skip, static_cast<u16>(v.matrix)); }
bool posed_vertex_skipped(const vertBoned2W& v, CKinematics* K, const xr_vector<bool>* skip) { return posed_bone_skipped(K, skip, v.matrix0) || posed_bone_skipped(K, skip, v.matrix1); }
bool posed_vertex_skipped(const vertBoned3W& v, CKinematics* K, const xr_vector<bool>* skip)
{
    return std::any_of(std::begin(v.m), std::end(v.m), [&](const u16 b) { return posed_bone_skipped(K, skip, b); });
}
bool posed_vertex_skipped(const vertBoned4W& v, CKinematics* K, const xr_vector<bool>* skip)
{
    return std::any_of(std::begin(v.m), std::end(v.m), [&](const u16 b) { return posed_bone_skipped(K, skip, b); });
}

template <typename T>
void add_posed_vertices(ref_smem<T>& verts, CKinematics* K, const xr_vector<bool>* skip, Fbox& box)
{
    const size_t n = verts.size();
    for (size_t i = 0; i < n; ++i)
    {
        const T& v = verts[i];
        if (posed_vertex_skipped(v, K, skip))
            continue;
        Fvector p;
        get_pos_bones(v, p, K);
        box.modify(p);
    }
}
} // namespace

void CSkeletonX::AddPosedBox(Fbox& box, const xr_vector<bool>* skip_bones)
{
    switch (RenderMode)
    {
    case RM_SINGLE:
    case RM_SKINNING_1B: add_posed_vertices(Vertices1W, Parent, skip_bones, box); break;
    case RM_SKINNING_2B: add_posed_vertices(Vertices2W, Parent, skip_bones, box); break;
    case RM_SKINNING_3B: add_posed_vertices(Vertices3W, Parent, skip_bones, box); break;
    case RM_SKINNING_4B: add_posed_vertices(Vertices4W, Parent, skip_bones, box); break;
    default: break;
    }
}

//-----------------------------------------------------------------------------------------------------
// Wallmarks
//-----------------------------------------------------------------------------------------------------

BOOL CSkeletonX::_PickBoneSoft1W(IKinematics::pick_result& r, float dist, const Fvector& S, const Fvector& D, u16* indices, CBoneData::FacesVec& faces) const
{
    return pick_bone<vertBoned1W>(Vertices1W, Parent, r, dist, S, D, indices, faces);
}

BOOL CSkeletonX::_PickBoneSoft2W(IKinematics::pick_result& r, float dist, const Fvector& S, const Fvector& D, u16* indices, CBoneData::FacesVec& faces)
{
    return pick_bone<vertBoned2W>(Vertices2W, Parent, r, dist, S, D, indices, faces);
}

BOOL CSkeletonX::_PickBoneSoft3W(IKinematics::pick_result& r, float dist, const Fvector& S, const Fvector& D, u16* indices, CBoneData::FacesVec& faces)
{
    return pick_bone<vertBoned3W>(Vertices3W, Parent, r, dist, S, D, indices, faces);
}

BOOL CSkeletonX::_PickBoneSoft4W(IKinematics::pick_result& r, float dist, const Fvector& S, const Fvector& D, u16* indices, CBoneData::FacesVec& faces)
{
    return pick_bone<vertBoned4W>(Vertices4W, Parent, r, dist, S, D, indices, faces);
}

// Fill Vertices
void CSkeletonX::_FillVerticesSoft1W(const Fmatrix& view, CSkeletonWallmark& wm, const Fvector& normal, float size, u16* indices, CBoneData::FacesVec& faces)
{
    VERIFY(*Vertices1W);
    for (const unsigned short& face : faces)
    {
        Fvector p[3];
        const u32 idx = face * 3;
        CSkeletonWallmark::WMFace F;
        for (u32 k = 0; k < 3; k++)
        {
            vertBoned1W& vert = Vertices1W[indices[idx + k]];
            F.bone_id[k][0] = (u16)vert.matrix;
            F.bone_id[k][1] = F.bone_id[k][0];
            F.bone_id[k][2] = F.bone_id[k][0];
            F.bone_id[k][3] = F.bone_id[k][0];
            F.weight[k][0] = 0.f;
            F.weight[k][1] = 0.f;
            F.weight[k][2] = 0.f;
            const Fmatrix& xform = Parent->LL_GetBoneInstance(F.bone_id[k][0]).mRenderTransform;
            F.vert[k].set(vert.P);
            xform.transform_tiny(p[k], F.vert[k]);
        }
        Fvector test_normal;
        test_normal.mknormal(p[0], p[1], p[2]);
        const float cosa = test_normal.dotproduct(normal);
        if (cosa < EPS)
            continue;
        if (CDB::TestSphereTri(wm.ContactPoint(), size, p))
        {
            Fvector UV;
            for (u32 k = 0; k < 3; k++)
            {
                Fvector2& uv = F.uv[k];
                view.transform_tiny(UV, p[k]);
                uv.x = (1 + UV.x) * .5f;
                uv.y = (1 - UV.y) * .5f;
            }
            wm.m_Faces.push_back(F);
        }
    }
}

void CSkeletonX::_FillVerticesSoft2W(const Fmatrix& view, CSkeletonWallmark& wm, const Fvector& normal, float size, u16* indices, CBoneData::FacesVec& faces)
{
    VERIFY(*Vertices2W);
    for (const unsigned short& face : faces)
    {
        Fvector p[3];
        const u32 idx = face * 3;
        CSkeletonWallmark::WMFace F;
        for (u32 k = 0; k < 3; k++)
        {
            Fvector P0, P1;
            vertBoned2W& vert = Vertices2W[indices[idx + k]];
            F.bone_id[k][0] = vert.matrix0;
            F.bone_id[k][1] = vert.matrix1;
            F.bone_id[k][2] = F.bone_id[k][1];
            F.bone_id[k][3] = F.bone_id[k][1];
            F.weight[k][0] = vert.w;
            F.weight[k][1] = 0.f;
            F.weight[k][2] = 0.f;
            Fmatrix& xform0 = Parent->LL_GetBoneInstance(F.bone_id[k][0]).mRenderTransform;
            Fmatrix& xform1 = Parent->LL_GetBoneInstance(F.bone_id[k][1]).mRenderTransform;
            F.vert[k].set(vert.P);
            xform0.transform_tiny(P0, F.vert[k]);
            xform1.transform_tiny(P1, F.vert[k]);
            p[k].lerp(P0, P1, F.weight[k][0]);
        }
        Fvector test_normal;
        test_normal.mknormal(p[0], p[1], p[2]);
        const float cosa = test_normal.dotproduct(normal);
        if (cosa < EPS)
            continue;
        if (CDB::TestSphereTri(wm.ContactPoint(), size, p))
        {
            Fvector UV;
            for (u32 k = 0; k < 3; k++)
            {
                Fvector2& uv = F.uv[k];
                view.transform_tiny(UV, p[k]);
                uv.x = (1 + UV.x) * .5f;
                uv.y = (1 - UV.y) * .5f;
            }
            wm.m_Faces.push_back(F);
        }
    }
}

void CSkeletonX::_FillVerticesSoft3W(const Fmatrix& view, CSkeletonWallmark& wm, const Fvector& normal, float size, u16* indices, CBoneData::FacesVec& faces)
{
    VERIFY(*Vertices3W);
    for (const unsigned short& face : faces)
    {
        Fvector p[3];
        const u32 idx = face * 3;
        CSkeletonWallmark::WMFace F;

        for (u32 k = 0; k < 3; k++)
        {
            const vertBoned3W& vert = Vertices3W[indices[idx + k]];
            F.bone_id[k][0] = vert.m[0];
            F.bone_id[k][1] = vert.m[1];
            F.bone_id[k][2] = vert.m[2];
            F.bone_id[k][3] = F.bone_id[k][2];
            F.weight[k][0] = vert.w[0];
            F.weight[k][1] = vert.w[1];
            F.weight[k][2] = 0.f;
            vert.get_pos(F.vert[k]);
            get_pos_bones(vert, p[k], Parent);
        }
        Fvector test_normal;
        test_normal.mknormal(p[0], p[1], p[2]);
        const float cosa = test_normal.dotproduct(normal);
        if (cosa < EPS)
            continue;

        if (CDB::TestSphereTri(wm.ContactPoint(), size, p))
        {
            Fvector UV;
            for (u32 k = 0; k < 3; k++)
            {
                Fvector2& uv = F.uv[k];
                view.transform_tiny(UV, p[k]);
                uv.x = (1 + UV.x) * .5f;
                uv.y = (1 - UV.y) * .5f;
            }
            wm.m_Faces.push_back(F);
        }
    }
}

void CSkeletonX::_FillVerticesSoft4W(const Fmatrix& view, CSkeletonWallmark& wm, const Fvector& normal, float size, u16* indices, CBoneData::FacesVec& faces)
{
    VERIFY(*Vertices4W);
    for (const unsigned short& face : faces)
    {
        Fvector p[3];
        const u32 idx = face * 3;
        CSkeletonWallmark::WMFace F;

        for (u32 k = 0; k < 3; k++)
        {
            const vertBoned4W& vert = Vertices4W[indices[idx + k]];
            F.bone_id[k][0] = vert.m[0];
            F.bone_id[k][1] = vert.m[1];
            F.bone_id[k][2] = vert.m[2];
            F.bone_id[k][3] = vert.m[3];
            F.weight[k][0] = vert.w[0];
            F.weight[k][1] = vert.w[1];
            F.weight[k][2] = vert.w[2];
            vert.get_pos(F.vert[k]);
            get_pos_bones(vert, p[k], Parent);
        }
        Fvector test_normal;
        test_normal.mknormal(p[0], p[1], p[2]);
        const float cosa = test_normal.dotproduct(normal);
        if (cosa < EPS)
            continue;

        if (CDB::TestSphereTri(wm.ContactPoint(), size, p))
        {
            Fvector UV;
            for (u32 k = 0; k < 3; k++)
            {
                Fvector2& uv = F.uv[k];
                view.transform_tiny(UV, p[k]);
                uv.x = (1 + UV.x) * .5f;
                uv.y = (1 - UV.y) * .5f;
            }
            wm.m_Faces.push_back(F);
        }
    }
}

void CSkeletonX::_DuplicateIndices(const char* N, IReader* data)
{
    //	We will have trouble with container since don't know were to take readable indices
    VERIFY(!data->find_chunk(OGF_ICONTAINER));
    //	Index buffer replica since we can't read from index buffer in DX10
    // ref_smem<u16>			Indices;
    R_ASSERT(data->find_chunk(OGF_INDICES));
    const u32 iCount = data->r_u32();

    //u32 size = iCount * 2;
    //u32 crc = crc32(data->pointer(), size);
    m_Indices.create(iCount, (u16*)data->pointer());
}