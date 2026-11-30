#pragma once
#include "ShootingObject.h"
#include "HudSound.h"
#include "WeaponShells.h"

class CPhysicsShellHolder;
class CBoneInstance;

class CCarWeapon : public CShootingObject
{
protected:
    typedef CShootingObject inheritedShooting;

    void SetBoneCallbacks();
    virtual void FireStart();
    virtual void FireEnd();
    virtual void UpdateFire();
    virtual void OnShot();
    void UpdateBarrelDir();
    virtual const Fvector& get_CurrentFirePoint();
    virtual const Fmatrix& get_ParticlesXFORM();

    CPhysicsShellHolder* m_object;
    bool m_bActive;
    bool m_bAutoFire;
    float m_weapon_h;
    virtual bool IsHudModeNow() override { return false; };

public:
    // the bone callbacks hold this weapon: reset before it is deleted (CCar::net_Destroy)
    void ResetBoneCallbacks();
    enum
    {
        eWpnDesiredDir = 1,
        eWpnDesiredPos,
        eWpnActivate,
        eWpnFire,
        eWpnAutoFire,
        eWpnToDefaultDir,
    };
    CCarWeapon(CPhysicsShellHolder* obj);
    virtual ~CCarWeapon();
    static void BoneCallbackX(CBoneInstance* B);
    static void BoneCallbackY(CBoneInstance* B);
    void Load(LPCSTR section);
    void UpdateCL();
    void Action(u16 id, u32 flags);
    void SetParam(int id, Fvector2 val);
    void SetParam(int id, Fvector val);
    bool AllowFire();
    float FireDirDiff();
    IC bool IsActive() { return m_bActive; }
    float _height() const { return m_weapon_h; };
    const Fvector& ViewCameraPos();
    const Fvector& ViewCameraDir();
    const Fvector& ViewCameraNorm();

    void Render_internal();

    // the weapons of the turret ([mounted_weapon_definition] wpn_section / fire_bone, wpn_section_1 / fire_bone_1, ...): the active one fires
    u32 ChannelsCount() const { return m_channels.size(); }
    u32 Channel() const { return m_channel; }
    void SwitchChannel();
    // the host gives one round of one of the ammo sections (the ammo_class list) into the cartridge: a car takes it from its trunk
    std::function<bool(LPCSTR, CCartridge&)> m_take_round;
    LPCSTR AmmoSections() const { return m_ammo_sections.c_str(); }
    // fires without taking ammo: g_unlimitedammo, unlimited_ammo in the model data or a host without ammo (no trunk)
    bool UnlimitedAmmo() const;

private:
    struct SChannel
    {
        shared_str section;
        u16 fire_bone;
        bool unlimited_ammo; // unlimited_ammo[_N]: no ammo needed
    };
    xr_vector<SChannel> m_channels;
    u32 m_channel{};
    shared_str m_ammo_sections;
    void LoadChannel(u32 i);
    bool TakeRound();

    u16 m_rotate_x_bone, m_rotate_y_bone, m_fire_bone, m_camera_bone;
    float m_tgt_x_rot, m_tgt_y_rot, m_cur_x_rot, m_cur_y_rot, m_bind_x_rot, m_bind_y_rot;
    Fvector m_bind_x, m_bind_y;
    Fvector m_fire_dir, m_fire_pos, m_fire_norm;

    Fmatrix m_i_bind_x_xform, m_i_bind_y_xform, m_fire_bone_xform;
    Fvector2 m_lim_x_rot, m_lim_y_rot; // in bone space
    float m_min_gun_speed, m_max_gun_speed;
    CCartridge* m_Ammo;
    shell3d::turret m_shell3d; // 3D cases (WeaponShells.h)
    float m_barrel_speed;
    Fvector m_destEnemyDir;
    bool m_allow_fire;
    HUD_SOUND_ITEM m_sndShot;
    ref_sound m_sndEmpty; // snd_empty of the weapon section: a click per trigger press without ammo
};