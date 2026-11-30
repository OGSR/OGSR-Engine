#include "stdafx.h"

#include "cameralook.h"
#include "../xr_3da/CameraManager.h"
#include "xr_level_controller.h"
#include "Actor.h"
#include "CustomRocket.h"
#include "inventory_item.h"
#include "holder_custom.h"
#include "Level.h"
#include "../xr_3da/GameMtlLib.h"

CCameraLook::CCameraLook(CObject* p, u32 flags) : CCameraBase(p, flags) {}

void CCameraLook::Load(LPCSTR section)
{
    inherited::Load(section);
    style = csLookAt;
    lim_zoom = pSettings->r_fvector2(section, "lim_zoom");
    dist = m_zoom_target = (lim_zoom[0] + lim_zoom[1]) * 0.5f;
    prev_d = 0;
    m_zoom_step = READ_IF_EXISTS(pSettings, r_float, section, "zoom_step", 0.4f);
    m_zoom_speed = READ_IF_EXISTS(pSettings, r_float, section, "zoom_speed", 6.f);
}

// frame rate independent ease towards the wanted distance, no jumps on a wheel notch
void CCameraLook::UpdateZoom() { dist += (m_zoom_target - dist) * (1.f - std::exp(-m_zoom_speed * Device.fTimeDelta)); }

void CCameraLook::ZoomWheel(int direction) { Move(direction > 0 ? kCAM_ZOOM_IN : kCAM_ZOOM_OUT, m_zoom_step); }

CCameraLook::~CCameraLook() {}

void CCameraLook::Update(Fvector& point, Fvector& /**noise_dangle/**/)
{
    vPosition.set(point);
    Fmatrix mR;
    mR.setHPB(-yaw, -pitch, -roll);

    vDirection.set(mR.k);
    vNormal.set(mR.j);

    if (m_Flags.is(flRelativeLink))
    {
        parent->XFORM().transform_dir(vDirection);
        parent->XFORM().transform_dir(vNormal);
    }
    UpdateZoom();
    UpdateDistance(point);
}

// what a third person camera collides with: not the actor or the car he drives, flying rockets, loot lying around, and not passable or
// actor-obstacle level geometry (bushes, fences the actor can't pass but the eye sees through);
static BOOL CameraPick_Callback(collide::rq_result& result, LPVOID params)
{
    if (result.O)
    {
        if (const CCustomRocket* rocket = smart_cast<CCustomRocket*>(result.O); rocket && !rocket->Useful())
            return TRUE;
        if (const CInventoryItem* item = smart_cast<CInventoryItem*>(result.O); item && !result.O->H_Parent())
            return TRUE;
        if (CActor* actor = smart_cast<CActor*>(Level().CurrentEntity()))
        {
            if (result.O == actor)
                return TRUE;
            if (actor->Holder() && result.O == dynamic_cast<CObject*>(actor->Holder()))
                return TRUE;
        }
    }
    else
    {
        const CDB::TRI* T = Level().ObjectSpace.GetStaticTris() + result.element;
        const SGameMtl* mtl = GMLib.GetMaterialByIdx(T->material);
        if (mtl && (mtl->Flags.is(SGameMtl::flPassable) || mtl->Flags.is(SGameMtl::flActorObstacle)))
            return TRUE;
    }

    *static_cast<collide::rq_result*>(params) = result;
    return FALSE;
}

// the nearest hit along the ray, range when nothing
static float CameraPick(const Fvector& pos, const Fvector& dir, float range, const CObject* ignore)
{
    collide::rq_result R;
    R.set(nullptr, range, -1);
    collide::rq_results RQR;
    const collide::ray_defs RD(pos, dir, range, CDB::OPT_FULL_TEST, collide::rqtBoth);
    Level().ObjectSpace.RayQuery(RQR, RD, CameraPick_Callback, &R, nullptr, ignore);
    return R.range;
}

void CCameraLook::UpdateDistance(Fvector& point)
{
    Fvector vDir;

    float covariance = VIEWPORT_NEAR * 6.f;
    vDir.invert(vDirection);
    const float hit = CameraPick(point, vDir, dist + covariance, parent) - covariance;

    // the slide inertia only moves the camera out: in at once, or it stays inside the wall for the frames the inertia takes
    float d = psCamSlideInert * prev_d + (1.f - psCamSlideInert) * hit;
    d = std::min(d, hit);
    prev_d = d;

    vPosition.mul(vDirection, -d - VIEWPORT_NEAR);
    vPosition.add(point);
}

void CCameraLook::Move(int cmd, float val, float factor)
{
    switch (cmd)
    {
    case kCAM_ZOOM_IN: m_zoom_target -= val ? val : (rot_speed.z * Device.fTimeDelta); break;
    case kCAM_ZOOM_OUT: m_zoom_target += val ? val : (rot_speed.z * Device.fTimeDelta); break;
    case kDOWN: pitch -= val ? val : (rot_speed.x * Device.fTimeDelta / factor); break;
    case kUP: pitch += val ? val : (rot_speed.x * Device.fTimeDelta / factor); break;
    case kLEFT: yaw -= val ? val : (rot_speed.y * Device.fTimeDelta / factor); break;
    case kRIGHT: yaw += val ? val : (rot_speed.y * Device.fTimeDelta / factor); break;
    }
    if (bClampYaw)
        clamp(yaw, lim_yaw[0], lim_yaw[1]);
    if (bClampPitch)
        clamp(pitch, lim_pitch[0], lim_pitch[1]);
    clamp(m_zoom_target, lim_zoom[0], lim_zoom[1]);
}

void CCameraLook::OnActivate(CCameraBase* old_cam)
{
    if (old_cam && (m_Flags.is(flRelativeLink) == old_cam->m_Flags.is(flRelativeLink)))
    {
        yaw = old_cam->yaw;
        vPosition.set(old_cam->vPosition);
    }
    if (yaw > PI_MUL_2)
        yaw -= PI_MUL_2;
    if (yaw < -PI_MUL_2)
        yaw += PI_MUL_2;
}

#include "../xr_3da/xr_input.h"
#include "visual_memory_manager.h"
#include "actor_memory.h"

int cam_dik = DIK_LSHIFT;

Fvector CCameraLook2::m_cam_offset;
void CCameraLook2::OnActivate(CCameraBase* old_cam) { CCameraLook::OnActivate(old_cam); }

void CCameraLook2::Update(Fvector& point, Fvector&)
{
    if (!m_locked_enemy)
    { // autoaim
        if (pInput->iGetAsyncKeyState(cam_dik))
        {
            const CVisualMemoryManager::VISIBLES& vVisibles = Actor()->memory().visual().objects();
            CVisualMemoryManager::VISIBLES::const_iterator v_it = vVisibles.begin();
            float _nearest_dst = flt_max;

            for (; v_it != vVisibles.end(); ++v_it)
            {
                const CObject* _object_ = (*v_it).m_object;
                if (!Actor()->memory().visual().visible_now(smart_cast<const CGameObject*>(_object_)))
                    continue;

                CObject* object_ = const_cast<CObject*>(_object_);

                CEntityAlive* EA = smart_cast<CEntityAlive*>(object_);
                if (!EA || !EA->g_Alive())
                    continue;

                float d = object_->Position().distance_to_xz(Actor()->Position());
                if (!m_locked_enemy || d < _nearest_dst)
                {
                    m_locked_enemy = object_;
                    _nearest_dst = d;
                }
            }
            //.			if(m_locked_enemy) Msg("enemy is %s", *m_locked_enemy->cNameSect() );
        }
    }
    else
    {
        if (!pInput->iGetAsyncKeyState(cam_dik))
        {
            m_locked_enemy = nullptr;
            //.			Msg				("enemy is NILL");
        }
    }

    if (m_locked_enemy)
        UpdateAutoAim();

    UpdateZoom();

    Fmatrix mR;
    mR.setHPB(-yaw, -pitch, -roll);

    vDirection.set(mR.k);
    vNormal.set(mR.j);

    // the shoulder point (offset x, y in the actor's yaw), the camera dist behind it along the view: orbits it on pitch so the actor stays framed far away too
    Fmatrix a_xform;
    a_xform.setXYZ(0, -yaw, 0);
    a_xform.translate_over(point);
    Fvector _off{m_cam_offset.x, m_cam_offset.y, 0.f};
    a_xform.transform_tiny(_off);
    _off.mad(vDirection, -dist);

    // collision (the camera went through walls): from the head towards the offset point, stopped short of the first obstacle
    Fvector dir;
    dir.sub(_off, point);
    const float len = dir.magnitude();
    if (len > EPS_L)
    {
        dir.div(len);
        const float covariance = VIEWPORT_NEAR * 6.f;
        const float hit = std::max(CameraPick(point, dir, len + covariance, parent) - covariance, 0.f);
        float d = psCamSlideInert * prev_d + (1.f - psCamSlideInert) * hit;
        d = std::min({d, hit, len});
        prev_d = d;
        _off.mad(point, dir, d);
    }
    vPosition.set(_off);
}

void CCameraLook2::UpdateAutoAim()
{
    Fvector _dest_point;
    m_locked_enemy->Center(_dest_point);
    _dest_point.y += 0.2f;

    Fvector _dest_dir;
    _dest_dir.sub(_dest_point, vPosition);

    Fmatrix _m;
    _m.identity();
    _m.k.normalize_safe(_dest_dir);
    Fvector::generate_orthonormal_basis(_m.k, _m.j, _m.i);

    Fvector xyz;
    _m.getXYZi(xyz);

    yaw = angle_inertion_var(yaw, xyz.y, m_autoaim_inertion_yaw.x, m_autoaim_inertion_yaw.y, PI, Device.fTimeDelta);

    pitch = angle_inertion_var(pitch, xyz.x, m_autoaim_inertion_pitch.x, m_autoaim_inertion_pitch.y, PI, Device.fTimeDelta);
}

void CCameraLook2::Load(LPCSTR section)
{
    CCameraLook::Load(section);
    m_cam_offset = pSettings->r_fvector3(section, "offset");
    m_autoaim_inertion_yaw = pSettings->r_fvector2(section, "autoaim_speed_y");
    m_autoaim_inertion_pitch = pSettings->r_fvector2(section, "autoaim_speed_x");

    // the start distance is how far back the offset puts the camera
    dist = m_zoom_target = std::clamp(-m_cam_offset.z, lim_zoom[0], lim_zoom[1]);
}

void CCameraFixedLook::Load(LPCSTR section)
{
    CCameraLook::Load(section);
    style = csFixed;
}

void CCameraFixedLook::OnActivate(CCameraBase* old_cam)
{
    inherited::OnActivate(old_cam);
    m_current_dir.rotationYawPitchRoll(-pitch, -yaw, -roll);

    Fmatrix rm;
    Fmatrix trm;
    Fmatrix brm;
    brm.setXYZ(-pitch, -yaw, -roll);
    trm.rotateX(PI_DIV_2);
    rm.mul(brm, trm);
    rm.getXYZ(pitch, yaw, roll);
    m_final_dir.set(rm);
    pitch = -pitch;
    yaw = -yaw;
    roll = -roll;
}

void CCameraFixedLook::Move(int cmd, float val, float factor) {}

void CCameraFixedLook::Update(Fvector& point, Fvector& noise_dangle)
{
    Fquaternion new_dir;
    new_dir.slerp(m_current_dir, m_final_dir, Device.fTimeDelta); // 1 sec
    m_current_dir.set(new_dir);

    Fmatrix rm;
    rm.rotation(m_current_dir);
    vPosition.set(point);
    vDirection.set(rm.k);
    vNormal.set(rm.j);

    UpdateDistance(point);
}

void CCameraFixedLook::Set(float Y, float P, float R)
{
    inherited::Set(Y, P, R);
    Fmatrix rm;
    rm.setXYZ(-P, -Y, -R);
    m_current_dir.set(rm);
    m_final_dir.set(m_current_dir);
}