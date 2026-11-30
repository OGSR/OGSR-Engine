#include "stdafx.h"
#include "WeaponStatMgun.h"
#include "Level.h"
#include "entity_alive.h"
#include "HudSound.h"
#include "Actor.h"
#include "ActorEffector.h"
#include "EffectorShot.h"
#include "Weapon.h"
#include "../Include/xrRender/Kinematics.h"

const Fvector& CWeaponStatMgun::get_CurrentFirePoint() { return m_fire_pos; }

const Fmatrix& CWeaponStatMgun::get_ParticlesXFORM() { return m_fire_bone_xform; }

void CWeaponStatMgun::FireStart()
{
    m_dAngle.set(0.0f, 0.0f);
    inheritedShooting::FireStart();
}

void CWeaponStatMgun::FireEnd()
{
    m_dAngle.set(0.0f, 0.0f);
    inheritedShooting::FireEnd();
    StopFlameParticles();
    RemoveShotEffector();
}

void CWeaponStatMgun::UpdateFire()
{
    fShotTimeCounter -= Device.fTimeDelta;

    inheritedShooting::UpdateFlameParticles();
    inheritedShooting::UpdateLight();

    if (!IsWorking())
    {
        clamp(fShotTimeCounter, 0.0f, flt_max);
        return;
    }

    if (fShotTimeCounter <= 0)
    {
        OnShot();
        fShotTimeCounter += fOneShotTime;
    }
    else
    {
        angle_lerp(m_dAngle.x, 0.f, 5.f, Device.fTimeDelta);
        angle_lerp(m_dAngle.y, 0.f, 5.f, Device.fTimeDelta);
    }
}

void CWeaponStatMgun::OnShot()
{
    VERIFY(Owner());

    FireBullet(m_fire_pos, m_fire_dir, fireDispersionBase, *m_Ammo, Owner()->ID(), ID(), SendHitAllowed(Owner()));

    StartShotParticles();

    if (m_bLightShotEnabled)
        Light_Start();

    StartFlameParticles();
    StartSmokeParticles(m_fire_pos, {});

    // a 3D case from the barrel pivot (WeaponShells.h), else the particles
    Fmatrix pivot = smart_cast<IKinematics*>(Visual())->LL_GetTransform(m_rotate_x_bone);
    pivot.mulA_43(XFORM());
    Fvector owner_vel;
    PHGetLinearVell(owner_vel);
    if (!m_shell3d.launch(!!OwnerActor(), *m_Ammo, m_fire_bone_xform, pivot.c, owner_vel))
        OnShellDrop(m_fire_pos, {});

    bool b_hud_mode = (Level().CurrentEntity() == smart_cast<CObject*>(Owner()));
    m_sounds.PlaySound("sndShot", m_fire_pos, Owner(), b_hud_mode);

    AddShotEffector();
    m_dAngle.set(::Random.randF(-fireDispersionBase, fireDispersionBase), ::Random.randF(-fireDispersionBase, fireDispersionBase));
}

void CWeaponStatMgun::AddShotEffector()
{
    if (OwnerActor())
    {
        CCameraShotEffector* S = smart_cast<CCameraShotEffector*>(OwnerActor()->Cameras().GetCamEffector(eCEShot));
        CameraRecoil camera_recoil;
        //( camMaxAngle,camRelaxSpeed, 0.25f, 0.01f, 0.7f )
        camera_recoil.MaxAngleVert = camMaxAngle;
        camera_recoil.RelaxSpeed = camRelaxSpeed;
        camera_recoil.MaxAngleHorz = 0.25f;
        camera_recoil.StepAngleHorz = ::Random.randF(-1.0f, 1.0f) * 0.01f;
        camera_recoil.DispersionFrac = 0.7f;

        if (!S)
            S = (CCameraShotEffector*)OwnerActor()->Cameras().AddCamEffector(xr_new<CCameraShotEffector>(camera_recoil));
        R_ASSERT(S);
        S->Initialize(camera_recoil);
        S->Shot2(0.01f);
    }
}

void CWeaponStatMgun::RemoveShotEffector()
{
    if (OwnerActor())
        OwnerActor()->Cameras().RemoveCamEffector(eCEShot);
}