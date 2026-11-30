#pragma once
#include "WeaponMagazined.h"
#include "RocketLauncher.h"

class CWeaponFakeGrenade;

class CWeaponMagazinedWGrenade : public CWeaponMagazined, public CRocketLauncher
{
    typedef CWeaponMagazined inherited;

public:
    CWeaponMagazinedWGrenade(ESoundTypes eSoundType = SOUND_TYPE_WEAPON_SUBMACHINEGUN);
    virtual ~CWeaponMagazinedWGrenade();

    virtual void Load(LPCSTR section);

    virtual BOOL net_Spawn(CSE_Abstract* DC);
    virtual void net_Destroy();
    virtual void net_Export(NET_Packet& P);
    virtual void net_Import(NET_Packet& P);

    virtual void OnH_B_Independent(bool just_before_destroy);

    virtual void save(NET_Packet& output_packet);
    virtual void load(IReader& input_packet);

    virtual bool Attach(PIItem pIItem, bool b_send_event);
    virtual bool Detach(const char* item_section_name, bool b_spawn_item);
    virtual void InitAddons();
    virtual bool UseScopeTexture();
    virtual float CurrentZoomFactor();
    virtual void FireEnd();
    void LaunchGrenade();

    virtual void OnStateSwitch(u32 S, u32 oldState);

    virtual void state_Fire(float dt);
    virtual void OnShot();
    virtual void OnEvent(NET_Packet& P, u16 type);
    virtual void ReloadMagazine();

    virtual bool Action(u16 cmd, u32 flags);

    virtual void UpdateSounds();

    // переключение в режим подствольника
    virtual bool SwitchMode();
    void PerformSwitchGL();
    void OnAnimationEnd(u32 state);
    virtual void OnMagazineEmpty();
    virtual bool GetBriefInfo(II_BriefInfo& info);

    virtual float Weight() const;
    virtual bool IsNecessaryItem(const shared_str& item_sect);

    // виртуальные функции для проигрывания анимации HUD
    virtual void PlayAnimModeSwitch();

    bool IsGrenadeMode() const override { return m_bGrenadeMode; }

private:
    virtual void net_Spawn_install_upgrades(Upgrades_type saved_upgrades);
    virtual bool install_upgrade_impl(LPCSTR section, bool test);
    virtual bool install_upgrade_ammo_class(LPCSTR section, bool test);

    int GetAmmoCount2(u8 ammo2_type) const;

public:
    // дополнительные параметры патронов
    // для подствольника
    //-	CWeaponAmmo*			m_pAmmo2;
    xr_vector<shared_str> m_ammoTypes2;
    u8 m_ammoType2;

    int iMagazineSize2;
    xr_vector<CCartridge> m_magazine2;

    bool m_bGrenadeMode;

    CCartridge m_DefaultCartridge2;
    u8 iAmmoElapsed2{};

    virtual void UpdateGrenadeVisibility(bool visibility);
    int GetAmmoElapsed2() const override { return iAmmoElapsed2; }
};