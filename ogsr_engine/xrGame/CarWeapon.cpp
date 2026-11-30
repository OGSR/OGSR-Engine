#include "stdafx.h"
#include "CarWeapon.h"
#include "../xrPhysics/PhysicsShell.h"
#include "PhysicsShellHolder.h"
// #include "../Include/xrRender/Kinematics.h"
#include "../Include/xrRender/Kinematics.h"
#include "object_broker.h"
#include "ai_sounds.h"
#include "WeaponAmmo.h"
#include "xr_level_controller.h"
#include "game_object_space.h"
#include "actor_flags.h"
#include "holder_custom.h"
#include "Actor.h"

void CCarWeapon::BoneCallbackX(CBoneInstance* B)
{
    CCarWeapon* P = static_cast<CCarWeapon*>(B->callback_param());
    Fmatrix rX;
    rX.rotateX(P->m_cur_x_rot);
    B->mTransform.mulB_43(rX);
}

void CCarWeapon::BoneCallbackY(CBoneInstance* B)
{
    CCarWeapon* P = static_cast<CCarWeapon*>(B->callback_param());
    Fmatrix rY;
    rY.rotateY(P->m_cur_y_rot);
    B->mTransform.mulB_43(rY);
}

CCarWeapon::CCarWeapon(CPhysicsShellHolder* obj)
{
    m_bActive = false;
    m_bAutoFire = false;
    m_object = obj;
    m_Ammo = xr_new<CCartridge>();

    IKinematics* K = smart_cast<IKinematics*>(m_object->Visual());
    CInifile* pUserData = K->LL_UserData();

    m_rotate_x_bone = K->LL_BoneID(pUserData->r_string("mounted_weapon_definition", "rotate_x_bone"));
    m_rotate_y_bone = K->LL_BoneID(pUserData->r_string("mounted_weapon_definition", "rotate_y_bone"));
    m_fire_bone = K->LL_BoneID(pUserData->r_string("mounted_weapon_definition", "fire_bone"));

    // weapon 0: wpn_section / fire_bone, weapon N: wpn_section_N / fire_bone_N (the main fire bone without it)
    for (u32 i = 0;; ++i)
    {
        string64 sect_key, bone_key, unl_key;
        if (i == 0)
        {
            xr_strcpy(sect_key, "wpn_section");
            xr_strcpy(bone_key, "fire_bone");
            xr_strcpy(unl_key, "unlimited_ammo");
        }
        else
        {
            xr_sprintf(sect_key, "wpn_section_%u", i);
            xr_sprintf(bone_key, "fire_bone_%u", i);
            xr_sprintf(unl_key, "unlimited_ammo_%u", i);
        }
        if (!pUserData->line_exist("mounted_weapon_definition", sect_key))
            break;
        SChannel& ch = m_channels.emplace_back();
        ch.section = pUserData->r_string("mounted_weapon_definition", sect_key);
        ch.fire_bone = pUserData->line_exist("mounted_weapon_definition", bone_key) ? K->LL_BoneID(pUserData->r_string("mounted_weapon_definition", bone_key)) : m_fire_bone;
        if (ch.fire_bone == BI_NONE)
            ch.fire_bone = m_fire_bone;
        ch.unlimited_ammo = !!READ_IF_EXISTS(pUserData, r_bool, "mounted_weapon_definition", unl_key, false);
        if (!pSettings->section_exist(ch.section))
        {
            Msg("! turret [%s]: no weapon section [%s], skipped", m_object->cName().c_str(), ch.section.c_str());
            m_channels.pop_back();
        }
    }
    R_ASSERT3(!m_channels.empty(), "turret has no weapon section", m_object->cName().c_str());
    m_min_gun_speed = pUserData->r_float("mounted_weapon_definition", "min_gun_speed");
    m_max_gun_speed = pUserData->r_float("mounted_weapon_definition", "max_gun_speed");
    CBoneData& bdX = K->LL_GetData(m_rotate_x_bone); // VERIFY(bdX.IK_data.type==jtJoint);
    m_lim_x_rot.set(bdX.IK_data.limits[0].limit.x, bdX.IK_data.limits[0].limit.y);
    CBoneData& bdY = K->LL_GetData(m_rotate_y_bone); // VERIFY(bdY.IK_data.type==jtJoint);
    m_lim_y_rot.set(bdY.IK_data.limits[1].limit.x, bdY.IK_data.limits[1].limit.y);

    xr_vector<Fmatrix> matrices;
    K->LL_GetBindTransform(matrices);
    m_i_bind_x_xform.invert(matrices[m_rotate_x_bone]);
    m_i_bind_y_xform.invert(matrices[m_rotate_y_bone]);
    m_bind_x_rot = matrices[m_rotate_x_bone].k.getP();
    m_bind_y_rot = matrices[m_rotate_y_bone].k.getH();
    m_bind_x.set(matrices[m_rotate_x_bone].c);
    m_bind_y.set(matrices[m_rotate_y_bone].c);

    m_cur_x_rot = m_bind_x_rot;
    m_cur_y_rot = m_bind_y_rot;
    // set by UpdateBarrelDir, which runs only while active; script CanHit() / FireDirDiff() read them before
    m_tgt_x_rot = m_bind_x_rot;
    m_tgt_y_rot = m_bind_y_rot;
    m_allow_fire = false;
    m_destEnemyDir.setHP(m_bind_y_rot, m_bind_x_rot);
    m_object->XFORM().transform_dir(m_destEnemyDir);

    inheritedShooting::Light_Create();
    LoadChannel(0);
    SetBoneCallbacks();
    m_object->processing_activate();

    m_weapon_h = matrices[m_rotate_y_bone].c.y;
    m_fire_norm.set(0, 1, 0);
    m_fire_dir.set(0, 0, 1);
    m_fire_pos.set(0, 0, 0);
}

CCarWeapon::~CCarWeapon()
{
    delete_data(m_Ammo);
    m_sndEmpty.destroy();
    HUD_SOUND_ITEM::DestroySound(m_sndShot);
    //.	m_object->processing_deactivate		();
}

void CCarWeapon::Load(LPCSTR section)
{
    inheritedShooting::Load(section);
    HUD_SOUND_ITEM::DestroySound(m_sndShot);
    HUD_SOUND_ITEM::LoadSound(section, "snd_shoot", m_sndShot, SOUND_TYPE_WEAPON_SHOOTING);
    string_path empty;
    _GetItem(READ_IF_EXISTS(pSettings, r_string, section, "snd_empty", "weapons\\gen_empty"), 0, empty);
    m_sndEmpty.destroy();
    m_sndEmpty.create(empty, st_Effect, SOUND_TYPE_WEAPON_EMPTY_CLICKING);
    // a hand weapon section lists several ammo types: any of them feeds it, the first one until a round is taken
    m_ammo_sections = pSettings->r_string(section, "ammo_class");
    string128 first;
    m_Ammo->Load(_GetItem(m_ammo_sections.c_str(), 0, first), 0);
    m_shell3d.load(section);
}

void CCarWeapon::LoadChannel(u32 i)
{
    m_channel = i;
    m_fire_bone = m_channels[i].fire_bone;
    Load(m_channels[i].section.c_str());
}

void CCarWeapon::SwitchChannel()
{
    if (m_channels.size() < 2)
        return;
    FireEnd();
    LoadChannel((m_channel + 1) % m_channels.size());
}

bool CCarWeapon::UnlimitedAmmo() const { return m_channels[m_channel].unlimited_ammo || psActorFlags.test(AF_UNLIMITEDAMMO) || !m_take_round; }

bool CCarWeapon::TakeRound()
{
    if (UnlimitedAmmo())
        return true;
    return m_take_round(m_ammo_sections.c_str(), *m_Ammo);
}

void CCarWeapon::UpdateCL()
{
    if (!m_bActive)
        return;
    UpdateBarrelDir();
    IKinematics* K = smart_cast<IKinematics*>(m_object->Visual());
    K->CalculateBones_Invalidate();
    K->CalculateBones(/*TRUE*/);
    UpdateFire();
}

void CCarWeapon::UpdateFire()
{
    fShotTimeCounter -= Device.fTimeDelta;

    inheritedShooting::UpdateFlameParticles();
    inheritedShooting::UpdateLight();

    if (m_bAutoFire)
    {
        if (m_allow_fire)
        {
            FireStart();
        }
        else
            FireEnd();
    };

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
}

void CCarWeapon::Render_internal() { RenderLight(); }

void CCarWeapon::SetBoneCallbacks()
{
    //	m_object->PPhysicsShell()->EnabledCallbacks(FALSE);

    CBoneInstance& biX = smart_cast<IKinematics*>(m_object->Visual())->LL_GetBoneInstance(m_rotate_x_bone);
    biX.set_callback(bctCustom, BoneCallbackX, this);
    CBoneInstance& biY = smart_cast<IKinematics*>(m_object->Visual())->LL_GetBoneInstance(m_rotate_y_bone);
    biY.set_callback(bctCustom, BoneCallbackY, this);
}

void CCarWeapon::ResetBoneCallbacks()
{
    CBoneInstance& biX = smart_cast<IKinematics*>(m_object->Visual())->LL_GetBoneInstance(m_rotate_x_bone);
    biX.reset_callback();
    CBoneInstance& biY = smart_cast<IKinematics*>(m_object->Visual())->LL_GetBoneInstance(m_rotate_y_bone);
    biY.reset_callback();

    //	m_object->PPhysicsShell()->EnabledCallbacks(TRUE);
}

void CCarWeapon::UpdateBarrelDir()
{
    IKinematics* K = smart_cast<IKinematics*>(m_object->Visual());
    m_fire_bone_xform = K->LL_GetTransform(m_fire_bone);

    m_fire_bone_xform.mulA_43(m_object->XFORM());
    m_fire_pos.set(0, 0, 0);
    m_fire_bone_xform.transform_tiny(m_fire_pos);
    m_fire_dir.set(0, 0, 1);
    m_fire_bone_xform.transform_dir(m_fire_dir);
    m_fire_norm.set(0, 1, 0);
    m_fire_bone_xform.transform_dir(m_fire_norm);

    m_allow_fire = true;
    Fmatrix XFi;
    XFi.invert(m_object->XFORM());
    Fvector dep;
    XFi.transform_dir(dep, m_destEnemyDir);
    { // x angle
        m_i_bind_x_xform.transform_dir(dep);
        dep.normalize();
        m_tgt_x_rot = angle_normalize_signed(m_bind_x_rot - dep.getP());
        clamp(m_tgt_x_rot, -m_lim_x_rot.y, -m_lim_x_rot.x);
    }
    { // y angle
        m_i_bind_y_xform.transform_dir(dep);
        dep.normalize();
        m_tgt_y_rot = angle_normalize_signed(m_bind_y_rot - dep.getH());
        clamp(m_tgt_y_rot, -m_lim_y_rot.y, -m_lim_y_rot.x);
    }

    m_cur_x_rot = angle_inertion_var(m_cur_x_rot, m_tgt_x_rot, m_min_gun_speed, m_max_gun_speed, PI, Device.fTimeDelta);
    m_cur_y_rot = angle_inertion_var(m_cur_y_rot, m_tgt_y_rot, m_min_gun_speed, m_max_gun_speed, PI, Device.fTimeDelta);
    static float dir_eps = deg2rad(5.0f);
    if (!fsimilar(m_cur_x_rot, m_tgt_x_rot, dir_eps) || !fsimilar(m_cur_y_rot, m_tgt_y_rot, dir_eps))
        m_allow_fire = FALSE;

#if (0)
    if (Device.dwFrame % 200 == 0)
    {
        Msg("m_cur_x_rot=[%f]", m_cur_x_rot);
        Msg("m_cur_y_rot=[%f]", m_cur_y_rot);
    }
#endif
}
bool CCarWeapon::AllowFire() { return m_allow_fire; }

float CCarWeapon::FireDirDiff()
{
    Fvector d1, d2;
    d1.set(m_cur_x_rot, m_cur_y_rot, 0).normalize_safe();
    d2.set(m_tgt_x_rot, m_tgt_y_rot, 0).normalize_safe();
    return rad2deg(acos(std::clamp(d1.dotproduct(d2), -1.f, 1.f))); // rounding gave NaN from acos
}

const Fvector& CCarWeapon::get_CurrentFirePoint() { return m_fire_pos; }

const Fmatrix& CCarWeapon::get_ParticlesXFORM() { return m_fire_bone_xform; }

void CCarWeapon::FireStart() { inheritedShooting::FireStart(); }

void CCarWeapon::FireEnd()
{
    inheritedShooting::FireEnd();
    StopFlameParticles();
}

void CCarWeapon::OnShot()
{
    if (!TakeRound())
    {
        FireEnd(); // out of ammo: one click per trigger press
        m_sndEmpty.play_at_pos(m_object, m_fire_pos);
        return;
    }

    CHolderCustom* holder = smart_cast<CHolderCustom*>(m_object);
    FireBullet(m_fire_pos, m_fire_dir, fireDispersionBase, *m_Ammo, holder->Engaged() ? 0 : m_object->ID(), m_object->ID(), SendHitAllowed(m_object));

    StartShotParticles();

    if (m_bLightShotEnabled)
        Light_Start();

    StartFlameParticles();
    StartSmokeParticles(m_fire_pos, {});

    // a 3D case from the barrel pivot (WeaponShells.h); this gun never had shell particles
    Fmatrix pivot = smart_cast<IKinematics*>(m_object->Visual())->LL_GetTransform(m_rotate_x_bone);
    pivot.mulA_43(m_object->XFORM());
    Fvector owner_vel;
    m_object->PHGetLinearVell(owner_vel);
    m_shell3d.launch(holder && Actor() && Actor()->Holder() == holder, *m_Ammo, m_fire_bone_xform, pivot.c, owner_vel);

    HUD_SOUND_ITEM::PlaySound(m_sndShot, m_fire_pos, m_object, false);
}

void CCarWeapon::Action(u16 id, u32 flags)
{
    switch (id)
    {
    case eWpnFire: {
        if (flags == 1)
            FireStart();
        else
            FireEnd();
    }
    break;
    case eWpnActivate: {
        if (flags == 1)
            m_bActive = true;
        else
        {
            m_bActive = false;
            FireEnd();
        }
    }
    break;

    case eWpnAutoFire: {
        if (flags == 1)
            m_bAutoFire = true;
        else
            m_bAutoFire = false;
    }
    break;
    case eWpnToDefaultDir: {
        SetParam(eWpnDesiredDir, Fvector2().set(m_bind_y_rot, m_bind_x_rot));
    }
    break;
    }
}

void CCarWeapon::SetParam(int id, Fvector2 val)
{
    switch (id)
    {
    case eWpnDesiredDir: m_destEnemyDir.setHP(val.x, val.y); break;
    }
}

void CCarWeapon::SetParam(int id, Fvector val)
{
    switch (id)
    {
    case eWpnDesiredPos: m_destEnemyDir.sub(val, m_fire_pos).normalize_safe(); break;
    }
}
const Fvector& CCarWeapon::ViewCameraPos() { return m_fire_pos; }

const Fvector& CCarWeapon::ViewCameraDir() { return m_fire_dir; }

const Fvector& CCarWeapon::ViewCameraNorm() { return m_fire_norm; }
