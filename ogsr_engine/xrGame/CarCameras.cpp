#include "stdafx.h"

#ifdef DEBUG

#include "PHDebug.h"
#include "../xrPhysics/IPHWorld.h"
#endif
#include "alife_space.h"
#include "Hit.h"
#include "PHDestroyable.h"
#include "Car.h"
#include "Actor.h"
#include "cameralook.h"
#include "CameraFirstEye.h"
#include "Level.h"
#include "../xr_3da/CameraManager.h"
#include "../Include/xrRender/Kinematics.h"
#include "CarWeapon.h"

bool CCar::HUDView() const { return active_camera->tag == ectFirst; }

// Gun stabilizer: the hull-linked cameras turn with the car, and the gun aims where the camera looks (UpdateCL). While the actor drives with
// the gun on, the camera angles are turned back by the hull's rotation since the last frame, so the view and the aim keep their world
// direction when the car pitches, rolls or turns; the mouse still moves them. The hull-relative camera limits still apply.
// Camera angles: view direction in the hull frame = setHP(-yaw, -pitch).
void CCar::StabilizeWeaponView()
{
    const bool on = OwnerActor() && m_car_weapon && m_car_weapon->IsActive() && active_camera->m_Flags.is(CCameraBase::flRelativeLink);
    if (!on)
    {
        m_wpn_stab_valid = false;
        return;
    }

    if (m_wpn_stab_valid)
    {
        Fvector dir;
        dir.setHP(-active_camera->yaw, -active_camera->pitch);
        m_wpn_stab_xform.transform_dir(dir); // world, with the hull of the last frame
        Fmatrix XFi;
        XFi.invert(XFORM());
        XFi.transform_dir(dir); // back into the hull frame of now
        float h, p;
        dir.getHP(h, p);

        float yaw = active_camera->yaw + angle_normalize_signed(-h - active_camera->yaw);
        float pitch = -p;
        if (active_camera->bClampYaw)
            clamp(yaw, active_camera->lim_yaw.x, active_camera->lim_yaw.y);
        if (active_camera->bClampPitch)
            clamp(pitch, active_camera->lim_pitch.x, active_camera->lim_pitch.y);
        active_camera->yaw = yaw;
        active_camera->pitch = pitch;
    }

    m_wpn_stab_xform.set(XFORM());
    m_wpn_stab_valid = true;
}

// behind the gun: the offset (x right, y up, z along the view) turned with the view around the turret pivot, so the camera neither
// follows the barrel's lag nor swings around the muzzle
bool CCar::GunnerCameraPos(Fvector& P)
{
    if (m_gunner_cam_bone == BI_NONE || !m_car_weapon || !m_car_weapon->IsActive())
        return false;

    Fmatrix bone;
    bone.mul_43(XFORM(), PKinematics(Visual())->LL_GetTransform(m_gunner_pivot_bone));

    Fvector k;
    k.setHP(-active_camera->yaw, -active_camera->pitch);
    XFORM().transform_dir(k);
    Fvector i, j;
    i.crossproduct(XFORM().j, k).normalize_safe();
    j.crossproduct(k, i);

    P.set(bone.c);
    P.mad(i, m_gunner_cam_offset.x);
    P.mad(j, m_gunner_cam_offset.y);
    P.mad(k, m_gunner_cam_offset.z);
    return true;
}

// the chase camera's point, and its yaw turned by as much as the eased heading turned: camera yaw = -heading looks along the car
void CCar::ChaseCameraPos(Fvector& P)
{
    const float heading = -XFORM().k.getH();
    Fvector pos;
    XFORM().transform_tiny(pos, m_camera_position_lookat);

    if (!m_chase_valid)
    {
        m_chase_yaw = heading;
        m_chase_height = pos.y;
        m_chase_valid = true;
    }

    const float dt = Device.fTimeDelta;
    const float turn = angle_difference_signed(heading, m_chase_yaw) * (1.f - std::exp(-m_chase_yaw_speed * dt));
    m_chase_yaw = angle_normalize_signed(m_chase_yaw + turn);
    active_camera->yaw += turn;

    m_chase_height += (pos.y - m_chase_height) * (1.f - std::exp(-m_chase_height_speed * dt));

    // the offset turned by the heading only: the car's pitch and roll don't swing it
    Fmatrix M;
    M.setHPB(-m_chase_yaw, 0.f, 0.f);
    M.transform_dir(P, m_camera_position_lookat);
    P.add(Position());
    P.y = m_chase_height;
}

void CCar::cam_Update(float dt, float fov)
{
    VERIFY(!physics_world()->Processing());
    Fvector P, Da;
    Da.set(0, 0, 0);
    // bool							owner = !!Owner();

    StabilizeWeaponView();

    switch (active_camera->tag)
    {
    case ectFirst:
        if (!GunnerCameraPos(P))
            XFORM().transform_tiny(P, m_camera_position_firsteye);
        break;
    case ectChase: ChaseCameraPos(P); break;
    case ectFree: XFORM().transform_tiny(P, m_camera_position_free); break;
    }

    switch (active_camera->tag)
    {
    case ectFirst:
        // rotate head
        if (OwnerActor())
            OwnerActor()->Orientation().yaw = -active_camera->yaw;
        if (OwnerActor())
            OwnerActor()->Orientation().pitch = -active_camera->pitch;
        break;
    case ectChase: break;
    case ectFree: break;
    }
    active_camera->f_fov = fov;
    active_camera->Update(P, Da);
    Level().Cameras().UpdateFromCamera(active_camera);
}

void CCar::OnCameraChange(int type)
{
    if (Owner())
    {
        if (type == ectFirst)
        {
            Owner()->setVisible(FALSE);
        }
        else if (active_camera->tag == ectFirst)
        {
            Owner()->setVisible(TRUE);
        }
    }

    if (!active_camera || active_camera->tag != type)
    {
        active_camera = camera[type];
        if (ectChase == type)
        {
            // behind the car, looking along it
            m_chase_valid = false;
            active_camera->yaw = -XFORM().k.getH();
        }
        else if (ectFree == type)
        {
            Fvector xyz;
            XFORM().getXYZi(xyz);
            active_camera->yaw = xyz.y;
        }
    }
}
