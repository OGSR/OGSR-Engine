#pragma once

#include "Weapon.h"
#include "HudSound.h"
#include "ai_sounds.h"
#include "WeaponShells.h"

class ENGINE_API CMotionDef;

// размер очереди считается бесконечность
// заканчиваем стрельбу, только, если кончились патроны
#define WEAPON_ININITE_QUEUE -1

class CWeaponMagazined : public CWeapon
{
private:
    typedef CWeapon inherited;

protected:
    // звук текущего выстрела
    shared_str m_sSndShotCurrent;

    // дополнительная информация о глушителе
    LPCSTR m_sSilencerFlameParticles;
    LPCSTR m_sSilencerSmokeParticles;

    HUD_SOUND_COLLECTION_LAYERED m_layered_sounds;

    ESoundTypes m_eSoundShow;
    ESoundTypes m_eSoundHide;
    ESoundTypes m_eSoundShot;
    ESoundTypes m_eSoundEmptyClick;
    ESoundTypes m_eSoundReload;
    bool m_sounds_enabled;
    // General
    // кадр момента пересчета UpdateSounds
    u32 dwUpdateSounds_Frame;

protected:
    virtual void OnMagazineEmpty();

    virtual void switch2_Idle();
    virtual void switch2_Fire();
    virtual void switch2_Empty();
    virtual void switch2_FireMode();
    virtual void switch2_Reload();
    virtual void switch2_Hiding();
    virtual void switch2_Hidden();
    virtual void switch2_Showing();

    virtual void OnShot();

    virtual void OnEmptyClick();

    virtual void OnAnimationEnd(u32 state);
    virtual void OnStateSwitch(u32 S, u32 oldState);

    virtual void UpdateSounds();

    bool TryReload();

protected:
    virtual void ReloadMagazine();
    void ApplySilencerKoeffs();
    void ResetSilencerKoeffs();

    virtual void state_Fire(float dt);
    virtual void state_MagEmpty(float dt);
    virtual void state_Misfire(float dt);

public:
    CWeaponMagazined(ESoundTypes eSoundType = SOUND_TYPE_WEAPON_SUBMACHINEGUN);
    virtual ~CWeaponMagazined();

    virtual void Load(LPCSTR section);
    void LoadSilencerKoeffs();
    virtual CWeaponMagazined* cast_weapon_magazined() { return this; }

    virtual void SetDefaults();
    virtual void FireStart();
    virtual void FireEnd();
    virtual void Reload();

    virtual void UpdateCL();
    virtual void net_Destroy();
    virtual void net_Export(NET_Packet& P);
    virtual void net_Import(NET_Packet& P);

    virtual void OnH_A_Chield();

    virtual bool Attach(PIItem pIItem, bool b_send_event);
    virtual bool Detach(const char* item_section_name, bool b_spawn_item);
    bool DetachScope(const char* item_section_name, bool b_spawn_item);
    virtual bool CanAttach(PIItem pIItem);
    virtual bool CanDetach(const char* item_section_name);

    virtual bool AttachIsBlockedByAnotherAddon(const shared_str& addon_name);

    virtual void InitAddons();
    virtual void InitZoomParams(LPCSTR section, bool useTexture);
    void Load3dssParams(LPCSTR section);

    virtual bool Action(u16 cmd, u32 flags);
    bool IsAmmoAvailable();
    virtual void UnloadMagazine(bool spawn_ammo = true);

    virtual bool GetBriefInfo(II_BriefInfo& info);

    bool HaveCartridgeInInventory(u8 cnt, u8 ammo_type = undefined_ammo_type);
    u8 GetAvailableCartridgesToLoad(bool full_reload, u8 ammo_type = undefined_ammo_type);
			
    std::string AddSuffixName(std::string M, std::string suffix, std::string test_suffix = "");
    std::string NeedAddSuffix(const char* M) override;

public:
    virtual bool SwitchMode();
    virtual bool SingleShotMode() { return 1 == m_iQueueSize; }
    virtual void SetQueueSize(int size);
    IC int GetQueueSize() const { return m_iQueueSize; };
    virtual bool StopedAfterQueueFired() { return m_bStopedAfterQueueFired; }
    virtual void StopedAfterQueueFired(bool value) { m_bStopedAfterQueueFired = value; }
    virtual float GetFireDispersion(float cartridge_k, bool for_crosshair = false);

protected:
    // максимальный размер очереди, которой можно стрельнуть
    int m_iQueueSize;
    // количество реально выстреляных патронов
    int m_iShotNum;
    // после какого патрона, при непрерывной стрельбе, начинается отдача (сделано из-за Абакана)
    int m_iBaseDispersionedBulletsCount;
    // скорость вылета патронов, на которые не влияет отдача (сделано из-за Абакана)
    float m_fBaseDispersionedBulletsSpeed;
    // интервал между первыми выстрелами без нарастающей отдачи (GUNSLINGER Mod)
    float m_fBaseDispersionedBulletsTimeDelta;
    // интервал между выстрелами при стрельбе одиночными (GUNSLINGER Mod)
    float m_fSingleShootsTimeDelta;
    // скорость вылета остальных патронов
    float m_fOldBulletSpeed;
    Fvector m_vStartPos, m_vStartDir;
    // флаг того, что мы остановились после того как выстреляли
    // ровно столько патронов, сколько было задано в m_iQueueSize
    bool m_bStopedAfterQueueFired;
    // флаг того, что хотя бы один выстрел мы должны сделать
    //(даже если очень быстро нажали на курок и вызвалось FireEnd)
    bool m_bFireSingleShot;
    // режимы стрельбы
    bool m_bHasDifferentFireModes;
    xr_vector<s8> m_aFireModes;
    int m_iCurFireMode;
    int m_iPrefferedFireMode;

    // переменная блокирует использование
    // только разных типов патронов
    bool m_bLockType;

    // Использовать ли 2D гильзы в виде партиклов
    bool m_bUse2DShells;

    // 3D cases (WeaponShells.h): a local prop per shot for ammo with shell3d_sect, instead of the shell particles
    shell3d::eject_params m_shell3d_world;
    shell3d::eject_params m_shell3d_hud;
    bool m_shell3d_enable{true};
    bool m_shell3d_drop_on_reload{}; // no case on the shot: the spent cases fall at the reload (break action, revolvers)
    u32 m_shell3d_timeout{}; // ms from the shot to the eject (bolt / pump action)
    u32 m_shell3d_reload_delay{}; // ms from the reload start to the drop of the spent cases
    bool m_shell3d_drop_on_unjam{};
    u32 m_shell3d_timeout_unjam{};

    struct shell3d_pending
    {
        u32 time;
        shared_str section;
    };
    xr_vector<shell3d_pending> m_shell3d_queue; // timed ejects, launched by UpdateShells3d
    xr_vector<shared_str> m_shell3d_spent; // shell3d_drop_on_reload: cases of the shots since the last reload (not saved)

    void LoadShells3d(LPCSTR section);
    // true: a case went or is pending (or the NPC gate skipped it), the particles are not played
    bool LaunchShell3d(const Fvector& play_pos);
    bool EjectShell3d(LPCSTR shell_sect);
    void UpdateShells3d();
    void OnStateSwitchShells3d(u32 S);

    // Добавлять ли к имени анимаций число оставшихся патронов (_2, _1, _0)
    bool m_bSuffixMagSize;

public:
    virtual void OnZoomIn();
    virtual void OnZoomOut();
    void OnNextFireMode(bool opt = false);
    void OnPrevFireMode(bool opt = false);
    bool HasFireModes() const { return m_bHasDifferentFireModes; };
    virtual int GetCurrentFireMode() { return HasFireModes() ? m_aFireModes[m_iCurFireMode] : 1; };
    virtual bool GetSuffixMagSize() { return m_bSuffixMagSize; };

    virtual void save(NET_Packet& output_packet);
    virtual void load(IReader& input_packet);

protected:
    virtual bool install_upgrade_impl(LPCSTR section, bool test);
    virtual bool AllowFireWhileWorking() { return false; }

    // виртуальные функции для проигрывания анимации HUD
    virtual void PlayAnimShow();
    virtual void PlayAnimHide();
    virtual void PlayAnimReload();

    bool AutoreloadingEnabled{};
    bool CartridgeInTheChamberEnabled{};
    bool ZoomOutAfterShoot{};
    u32 CartridgeInTheChamber{};

    virtual void PlayAnimShoot();
    virtual void PlayReloadSound();

    virtual int ShotsFired() { return m_iShotNum; }
    virtual float GetWeaponDeterioration();

    virtual void FireBullet(const Fvector& pos, const Fvector& dir, float fire_disp, const CCartridge& cartridge, u16 parent_id, u16 weapon_id, bool send_hit);
};