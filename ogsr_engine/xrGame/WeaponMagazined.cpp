#include "stdafx.h"
#include "hudmanager.h"
#include "WeaponMagazined.h"
#include "Actor.h"
#include "ParticlesObject.h"
#include "Scope.h"
#include "Silencer.h"
#include "GrenadeLauncher.h"
#include "Inventory.h"
#include "InventoryOwner.h"
#include "xrserver_objects_alife_items.h"
#include "ActorEffector.h"
#include "EffectorZoomInertion.h"
#include "xr_level_controller.h"
#include "UIGameCustom.h"
#include "object_broker.h"
#include "string_table.h"
#include "ui/UIXmlInit.h"
#include "ui/UIStatic.h"
#include "WeaponBinoculars.h"
#include "WeaponBinocularsVision.h"
#include "game_object_space.h"
#include "script_callback_ex.h"
#include "script_game_object.h"
#include "WeaponBM16.h"
#include "../xr_3da/x_ray.h"
#include "player_hud.h"

CWeaponMagazined::CWeaponMagazined(ESoundTypes eSoundType) : CWeapon()
{
    m_eSoundShow = ESoundTypes(SOUND_TYPE_ITEM_TAKING | eSoundType);
    m_eSoundHide = ESoundTypes(SOUND_TYPE_ITEM_HIDING | eSoundType);
    m_eSoundShot = ESoundTypes(SOUND_TYPE_WEAPON_SHOOTING | eSoundType);
    m_eSoundEmptyClick = ESoundTypes(SOUND_TYPE_WEAPON_EMPTY_CLICKING | eSoundType);
    m_eSoundReload = ESoundTypes(SOUND_TYPE_WEAPON_RECHARGING | eSoundType);
    m_sounds_enabled = true;

    m_sSndShotCurrent = nullptr;
    m_sSilencerFlameParticles = m_sSilencerSmokeParticles = nullptr;

    m_bFireSingleShot = false;
    m_iShotNum = 0;
    m_fOldBulletSpeed = 0;
    m_iQueueSize = WEAPON_ININITE_QUEUE;
    m_bLockType = false;

    m_bUse2DShells = false;
}

CWeaponMagazined::~CWeaponMagazined() {}

void CWeaponMagazined::net_Destroy() { inherited::net_Destroy(); }

void CWeaponMagazined::Load(LPCSTR section)
{
    inherited::Load(section);

    // Sounds
    m_sounds.LoadSound(section, "snd_draw", "sndShow", false, m_eSoundShow);
    m_sounds.LoadSound(section, "snd_holster", "sndHide", false, m_eSoundHide);
    m_layered_sounds.LoadSound(section, "snd_shoot", "sndShot", false, m_eSoundShot);
    m_sounds.LoadSound(section, "snd_empty", "sndEmptyClick", false, m_eSoundEmptyClick);
    m_sounds.LoadSound(section, "snd_reload", "sndReload", true, m_eSoundReload);
    if (pSettings->line_exist(section, "snd_reload_grenade"))
        m_sounds.LoadSound(section, "snd_reload_grenade", "sndReloadG", true, m_eSoundReload);
    if (pSettings->line_exist(section, "snd_reload_empty"))
        m_sounds.LoadSound(section, "snd_reload_empty", "sndReloadEmpty", true, m_eSoundReload);
    if (pSettings->line_exist(section, "snd_reload_misfire"))
        m_sounds.LoadSound(section, "snd_reload_misfire", "sndReloadMisfire", true, m_eSoundReload);
    if (pSettings->line_exist(section, "snd_firemode"))
        m_sounds.LoadSound(section, "snd_firemode", "sndFireMode", true, m_eSoundEmptyClick);
    if (pSettings->line_exist(section, "snd_pump"))
        m_sounds.LoadSound(section, "snd_pump", "sndPumpGun", true, m_eSoundReload);

    m_sSndShotCurrent = "sndShot";

    if (pSettings->line_exist(section, "snd_reload_6"))
        m_sounds.LoadSound(section, "snd_reload_6", "sndReload6", true, m_eSoundReload);
    if (pSettings->line_exist(section, "snd_reload_5"))
        m_sounds.LoadSound(section, "snd_reload_5", "sndReload5", true, m_eSoundReload);
    if (pSettings->line_exist(section, "snd_reload_4"))
        m_sounds.LoadSound(section, "snd_reload_4", "sndReload4", true, m_eSoundReload);
    if (pSettings->line_exist(section, "snd_reload_3"))
        m_sounds.LoadSound(section, "snd_reload_3", "sndReload3", true, m_eSoundReload);
    if (pSettings->line_exist(section, "snd_reload_2"))
        m_sounds.LoadSound(section, "snd_reload_2", "sndReload2", true, m_eSoundReload);
    if (pSettings->line_exist(section, "snd_reload_1"))
        m_sounds.LoadSound(section, "snd_reload_1", "sndReload1", true, m_eSoundReload);

    // звуки и партиклы глушителя, еслит такой есть
    if (SilencerAttachable() || m_eSilencerStatus == ALife::eAddonPermanent)
    {
        if (pSettings->line_exist(section, "silencer_flame_particles"))
            m_sSilencerFlameParticles = pSettings->r_string(section, "silencer_flame_particles");
        if (pSettings->line_exist(section, "silencer_smoke_particles"))
            m_sSilencerSmokeParticles = pSettings->r_string(section, "silencer_smoke_particles");

        m_layered_sounds.LoadSound(section, "snd_silncer_shot", "sndSilencerShot", false, m_eSoundShot);
    }

    m_iBaseDispersionedBulletsCount = READ_IF_EXISTS(pSettings, r_u8, section, "base_dispersioned_bullets_count", 0);
    m_fBaseDispersionedBulletsSpeed = READ_IF_EXISTS(pSettings, r_float, section, "base_dispersioned_bullets_speed", m_fStartBulletSpeed);
    m_fBaseDispersionedBulletsTimeDelta = READ_IF_EXISTS(pSettings, r_float, section, "base_dispersioned_bullets_time_delta", 0.0f);
    m_fSingleShootsTimeDelta = READ_IF_EXISTS(pSettings, r_float, section, "singleshoots_time_delta", 0.0f);

    m_bUse2DShells = READ_IF_EXISTS(pSettings, r_bool, section, "use_2d_shells", true);
    LoadShells3d(section);
    m_bSuffixMagSize = READ_IF_EXISTS(pSettings, r_bool, section, "add_mag_size_to_suffix", false);

    if (pSettings->line_exist(section, "fire_modes"))
    {
        m_bHasDifferentFireModes = true;
        shared_str FireModesList = pSettings->r_string(section, "fire_modes");
        int ModesCount = _GetItemCount(FireModesList.c_str());
        m_aFireModes.clear();

        for (int i = 0; i < ModesCount; i++)
        {
            string16 sItem;
            _GetItem(FireModesList.c_str(), i, sItem);
            m_aFireModes.push_back((s8)atoi(sItem));
        }

        m_iCurFireMode = ModesCount - 1;
        m_iPrefferedFireMode = READ_IF_EXISTS(pSettings, r_s16, section, "preffered_fire_mode", -1);
    }
    else
    {
        m_bHasDifferentFireModes = false;
    }
    LoadSilencerKoeffs();
	
    AutoreloadingEnabled = READ_IF_EXISTS(pSettings, r_bool, section, "AutoreloadingEnabled", true);
    CartridgeInTheChamberEnabled = READ_IF_EXISTS(pSettings, r_bool, section, "CartridgeInTheChamberEnabled", false);
    ZoomOutAfterShoot = READ_IF_EXISTS(pSettings, r_bool, section, "ZoomOutAfterShoot", false);
}

void CWeaponMagazined::FireStart()
{
    if (!IsMisfire())
    {
        if (IsValid())
        {
            if (!IsWorking() || AllowFireWhileWorking())
            {
                if (GetState() == eReload)
                    return;
                if (GetState() == eShowing)
                    return;
                if (GetState() == eHiding)
                    return;
                if (GetState() == eMisfire)
                    return;
                if (GetState() == eFireMode)
                    return;

                inherited::FireStart();

                if (iAmmoElapsed == 0)
                    OnMagazineEmpty();
                else
                {
                    R_ASSERT(H_Parent());
                    SwitchState(eFire);
                }
            }
        }
        else
        {
            if (eReload != GetState())
                OnMagazineEmpty();
        }
    }
    else
    { // misfire
        if (smart_cast<CActor*>(this->H_Parent()) && (Level().CurrentViewEntity() == H_Parent()))
            CurrentGameUI()->AddCustomStatic("gun_jammed", true);

        OnEmptyClick();
    }
}

void CWeaponMagazined::FireEnd()
{
    inherited::FireEnd();

    if (Core.Features.test(xrCore::Feature::autoreload_wpn) || AutoreloadingEnabled)
    {
        auto actor = smart_cast<CActor*>(H_Parent());
        if (m_pInventory && !iAmmoElapsed && actor && GetState() != eReload)
            Reload();
    }
}

void CWeaponMagazined::Reload()
{
    inherited::Reload();
    TryReload();
}

bool CWeaponMagazined::TryReload()
{
    if (m_pInventory)
    {
        if (ParentIsActor())
        {
            int AC = GetSuitableAmmoTotal();
            Actor()->callback(GameObject::eWeaponNoAmmoAvailable)(lua_game_object(), AC);
        }

        m_pCurrentAmmo = smart_cast<CWeaponAmmo*>(m_pInventory->GetAny(m_ammoTypes[m_ammoType].c_str()));

        if (IsMisfire() && iAmmoElapsed)
        {
            SetPending(TRUE);
            SwitchState(eReload);
            if (m_shell3d_drop_on_unjam)
                LaunchShell3d(get_LastSP());

            return true;
        }

        if (m_pCurrentAmmo || unlimited_ammo())
        {
            SetPending(TRUE);
            SwitchState(eReload);
            return true;
        }
        else
            for (u8 i = 0; i < u8(m_ammoTypes.size()); ++i)
            {
                m_pCurrentAmmo = smart_cast<CWeaponAmmo*>(m_pInventory->GetAny(m_ammoTypes[i].c_str()));
                if (m_pCurrentAmmo)
                {
                    m_set_next_ammoType_on_reload = i;
                    SetPending(TRUE);
                    SwitchState(eReload);
                    return true;
                }
            }
    }

    if (GetState() != eIdle)
        SwitchState(eIdle);

    return false;
}

bool CWeaponMagazined::IsAmmoAvailable()
{
    if (smart_cast<CWeaponAmmo*>(m_pInventory->GetAny(m_ammoTypes[m_ammoType].c_str())))
        return (true);
    else
        for (u32 i = 0; i < m_ammoTypes.size(); ++i)
            if (smart_cast<CWeaponAmmo*>(m_pInventory->GetAny(m_ammoTypes[i].c_str())))
                return (true);
    return (false);
}

void CWeaponMagazined::OnMagazineEmpty()
{
    if (GetState() == eIdle)
    {
        OnEmptyClick();
        return;
    }

    if (GetNextState() != eMagEmpty && GetNextState() != eReload)
    {
        SwitchState(eMagEmpty);
    }

    inherited::OnMagazineEmpty();
}

void CWeaponMagazined::UnloadMagazine(bool spawn_ammo)
{
    xr_map<LPCSTR, u16> l_ammo;

    while (!m_magazine.empty())
    {
        CCartridge& l_cartridge = m_magazine.back();
        xr_map<LPCSTR, u16>::iterator l_it;
        for (l_it = l_ammo.begin(); l_ammo.end() != l_it; ++l_it)
        {
            if (!xr_strcmp(*l_cartridge.m_ammoSect, l_it->first))
            {
                ++(l_it->second);
                break;
            }
        }

        if (l_it == l_ammo.end())
            l_ammo[*l_cartridge.m_ammoSect] = 1;
        m_magazine.pop_back();
        if (iAmmoElapsed > 0)
            --iAmmoElapsed;
    }

    VERIFY((u32)iAmmoElapsed == m_magazine.size());

    if (!spawn_ammo)
        return;

    xr_map<LPCSTR, u16>::iterator l_it;
    for (l_it = l_ammo.begin(); l_ammo.end() != l_it; ++l_it)
    {
        if (m_pInventory)
        {
            CWeaponAmmo* l_pA = smart_cast<CWeaponAmmo*>(m_pInventory->GetAny(l_it->first));
            if (l_pA)
            {
                u16 l_free = l_pA->m_boxSize - l_pA->m_boxCurr;
                l_pA->m_boxCurr = l_pA->m_boxCurr + (l_free < l_it->second ? l_free : l_it->second);
                l_it->second = l_it->second - (l_free < l_it->second ? l_free : l_it->second);
            }
        }
        if (l_it->second && !unlimited_ammo())
            SpawnAmmo(l_it->second, l_it->first);
    }
}

void CWeaponMagazined::ReloadMagazine()
{
    m_BriefInfo_CalcFrame = 0;

    //устранить осечку при перезарядке
    if (IsMisfire() && !IsGrenadeMode())
    {
        bMisfire = false;
		
        if (AnimationExist("anm_reload_jammed"))    // может, такой проверки хватит
            return;
    }
	
    //переменная блокирует использование
    //только разных типов патронов
    if (!m_bLockType)
    {
        m_pCurrentAmmo = NULL;
    }

    if (!m_pInventory)
        return;

    if (m_set_next_ammoType_on_reload != undefined_ammo_type)
    {
        m_ammoType = m_set_next_ammoType_on_reload;
        m_set_next_ammoType_on_reload = undefined_ammo_type;
    }

    if (!unlimited_ammo())
    {
        if (m_ammoTypes.size() <= m_ammoType)
            return;

        LPCSTR tmp_sect_name = m_ammoTypes[m_ammoType].c_str();

        if (!tmp_sect_name)
            return;

        // попытаться найти в инвентаре патроны текущего типа
        m_pCurrentAmmo = smart_cast<CWeaponAmmo*>(m_pInventory->GetAny(tmp_sect_name));

        if (!m_pCurrentAmmo && !m_bLockType)
        {
            for (u8 i = 0; i < u8(m_ammoTypes.size()); ++i)
            {
                // проверить патроны всех подходящих типов
                m_pCurrentAmmo = smart_cast<CWeaponAmmo*>(m_pInventory->GetAny(m_ammoTypes[i].c_str()));
                if (m_pCurrentAmmo)
                {
                    m_ammoType = i;
                    break;
                }
            }
        }
    }

    // нет патронов для перезарядки
    if (!m_pCurrentAmmo && !unlimited_ammo())
        return;

    // разрядить магазин, если загружаем патронами другого типа
    if (!m_bLockType && !m_magazine.empty() && (!m_pCurrentAmmo || xr_strcmp(m_pCurrentAmmo->cNameSect(), *m_magazine.back().m_ammoSect)))
        UnloadMagazine();

    VERIFY((u32)iAmmoElapsed == m_magazine.size());

    if (m_DefaultCartridge.m_LocalAmmoType != m_ammoType)
        m_DefaultCartridge.Load(m_ammoTypes[m_ammoType].c_str(), m_ammoType);
    CCartridge l_cartridge = m_DefaultCartridge;
    while (iAmmoElapsed < (iMagazineSize + static_cast<int>(CartridgeInTheChamber)))
    {
        if (!unlimited_ammo())
        {
            if (!m_pCurrentAmmo->Get(l_cartridge))
                break;
        }
        ++iAmmoElapsed;
        l_cartridge.m_LocalAmmoType = m_ammoType;
        m_magazine.push_back(l_cartridge);
    }

    VERIFY((u32)iAmmoElapsed == m_magazine.size());

    // выкинуть коробку патронов, если она пустая
    if (m_pCurrentAmmo && !m_pCurrentAmmo->m_boxCurr)
        m_pCurrentAmmo->SetDropManual(TRUE);

    if (iMagazineSize > iAmmoElapsed)
    {
        m_bLockType = true;
        ReloadMagazine();
        m_bLockType = false;
    }

    VERIFY((u32)iAmmoElapsed == m_magazine.size());
}

void CWeaponMagazined::OnStateSwitch(u32 S, u32 oldState)
{
    inherited::OnStateSwitch(S, oldState);
    CInventoryOwner* owner = smart_cast<CInventoryOwner*>(this->H_Parent());
    switch (S)
    {
    case eIdle: switch2_Idle(); break;
    case eFire: switch2_Fire(); break;
    case eMisfire:
        if (smart_cast<CActor*>(this->H_Parent()) && (Level().CurrentViewEntity() == H_Parent()))
            CurrentGameUI()->AddCustomStatic("gun_jammed", true);
        break;
    case eMagEmpty: switch2_Empty(); break;
    case eReload:
        if (owner)
            m_sounds_enabled = owner->CanPlayShHdRldSounds();
        switch2_Reload();
        break;
    case eShowing:
        if (owner)
            m_sounds_enabled = owner->CanPlayShHdRldSounds();
        switch2_Showing();
        break;
    case eHiding:
        if (owner)
            m_sounds_enabled = owner->CanPlayShHdRldSounds();
        if (oldState != eHiding)
            switch2_Hiding();
        break;
    case eHidden: switch2_Hidden(); break;
    case eFireMode: switch2_FireMode(); break;
    }

    OnStateSwitchShells3d(S);
}

std::string CWeaponMagazined::AddSuffixName(std::string M, std::string suffix, std::string test_suffix)
{
    std::string new_name = M + suffix;
    std::string test_name = new_name + test_suffix;

    if (AnimationExist(new_name.c_str()))
        return new_name;

    if (AnimationExist(test_name.c_str()))
        return test_name;

    return M;
}

std::string CWeaponMagazined::NeedAddSuffix(const char* M)
{
    std::string new_name = M;

    if (IsSilencerAttached())
        new_name = AddSuffixName(new_name, "_sil");

    if (IsGrenadeLauncherAttached())
        new_name = AddSuffixName(new_name, IsGrenadeMode() ? "_g" : "_w_gl");

    if (IsZoomed())
    {
        new_name = AddSuffixName(new_name, "_aim");

        if (IsScopeAttached() && ScopeAttachable())
            new_name = AddSuffixName(new_name, "_scope");
        else if (IsRotatingToZoom() && !IsRotatingFromZoom())
            new_name = AddSuffixName(new_name, "_start");
        else if (!IsRotatingToZoom() && IsRotatingFromZoom())
            new_name = AddSuffixName(new_name, "_end");
    }

    if (IsMisfire())
    {
        new_name = AddSuffixName(new_name, "_jammed");
        new_name = AddSuffixName(new_name, "_misfire");

        if (GetAmmoElapsed() == 0)
            new_name = AddSuffixName(new_name, "_last");
    }
    else if (!IsGrenadeMode())
    {
        if (GetAmmoElapsed() == 1)
        {
            new_name = AddSuffixName(new_name, "_last");
            new_name = AddSuffixName(new_name, "_l");
        }
        else if (GetAmmoElapsed() == 0)
            new_name = AddSuffixName(new_name, "_empty");
    }

    if (GetSuffixMagSize())
    {
        std::string mag_size = std::to_string(GetAmmoElapsed()).c_str();
        mag_size = "_" + mag_size;
        new_name = AddSuffixName(new_name, mag_size);
    }

    // временное, для отладки
    //if (ParentIsActor() && Core.ParamFlags.test(Core.ParamFlag::dbg))
    //    Msg("Weapon %s, animation %s", *cName(), new_name.c_str());

    return new_name;
}

void CWeaponMagazined::UpdateCL()
{
    if (H_Parent() && !ParentIsActor() && (strapped_mode() || IsHidden()))
        return;

    inherited::UpdateCL();
    float dt = Device.fTimeDelta;

    UpdateShells3d();

    // когда происходит апдейт состояния оружия
    // ничего другого не делать
    if (GetNextState() == GetState())
    {
        switch (GetState())
        {
        case eShowing:
        case eHiding:
        case eReload:
        case eSprintStart:
        case eSprintEnd:
        case eFireMode:
        case eIdle: {
            fShotTimeCounter -= dt;
            clamp(fShotTimeCounter, 0.0f, flt_max);
        }
        break;
        case eFire: {
            if ((!IsMisfire() || IsGrenadeMode()) && GetAmmoElapsed() > 0)
                state_Fire(dt);
        }
            if (ZoomOutAfterShoot)
                OnZoomOut();
            break;
        case eMisfire: state_Misfire(dt); break;
        case eMagEmpty: state_MagEmpty(dt); break;
        case eHidden: break;
        }
    }

    UpdateSounds();
}

void CWeaponMagazined::UpdateSounds()
{
    if (Device.dwFrame == dwUpdateSounds_Frame)
        return;

    dwUpdateSounds_Frame = Device.dwFrame;

    Fvector P = get_LastFP();
    m_sounds.SetPosition("sndShow", P);
    m_sounds.SetPosition("sndHide", P);
    //. nah	m_sounds.SetPosition("sndShot", P);
    m_sounds.SetPosition("sndReload", P);
    if (m_sounds.FindSoundItem("sndReloadG", false))
        m_sounds.SetPosition("sndReloadG", P);
    if (m_sounds.FindSoundItem("sndReloadEmpty", false))
        m_sounds.SetPosition("sndReloadEmpty", P);
    if (m_sounds.FindSoundItem("sndReloadMisfire", false))
        m_sounds.SetPosition("sndReloadMisfire", P);
    if (m_sounds.FindSoundItem("sndFireMode", false))
        m_sounds.SetPosition("sndFireMode", P);
    if (m_sounds.FindSoundItem("sndPumpGun", false))
        m_sounds.SetPosition("sndPumpGun", P);
    //. nah	m_sounds.SetPosition("sndEmptyClick", P);
}

void CWeaponMagazined::state_Fire(float dt)
{
    if (iAmmoElapsed > 0)
    {
        auto Parent = H_Parent();
        auto ParentEnt = smart_cast<CEntity*>(Parent);
        if (!Parent || !ParentEnt)
        {
            StopShooting();
            return;
        }

        CInventoryOwner* io = smart_cast<CInventoryOwner*>(H_Parent());
        if (!io->inventory().ActiveItem())
        {
            StopShooting();
            return; // Alundaio: This is not supposed to happen but it does. GSC was aware but why no return here? Known to cause crash on game load if npc immediatly enters
                    // combat.
        }

        if (!ParentEnt->g_stateFire())
        {
            StopShooting();
            return;
        }

        Fvector p1{}, d{};
        p1.set(get_LastFP());
        d.set(get_LastFD());

        ParentEnt->g_fireParams(this, p1, d);
        if (m_iShotNum == 0)
        {
            m_vStartPos = p1;
            m_vStartDir = d;
        }

        VERIFY(!m_magazine.empty());

        while (!m_magazine.empty() && fShotTimeCounter < 0 && (IsWorking() || m_bFireSingleShot) && (m_iQueueSize < 0 || m_iShotNum < m_iQueueSize))
        {
            m_bFireSingleShot = false;

            if (m_iQueueSize == 1 && m_fSingleShootsTimeDelta > 0.0f)
                fShotTimeCounter += m_fSingleShootsTimeDelta;
            else if (m_fBaseDispersionedBulletsTimeDelta > 0.0f && m_iShotNum < m_iBaseDispersionedBulletsCount)
                fShotTimeCounter += m_fBaseDispersionedBulletsTimeDelta;
            else
                fShotTimeCounter += fOneShotTime;

            ++m_iShotNum;

            OnShot();

            if (m_iShotNum > m_iBaseDispersionedBulletsCount)
                FireTrace(p1, d);
            else
                FireTrace(m_vStartPos, m_vStartDir);

            if (CheckForMisfire())
            {
                StopShooting();
                return;
            }
        }

        if (m_iShotNum == m_iQueueSize)
            m_bStopedAfterQueueFired = true;

        UpdateSounds();
    }

    if (fShotTimeCounter < 0)
    {
        /*
                if(bDebug && H_Parent() && (H_Parent()->ID() != Actor()->ID()))
                {
                    Msg("stop shooting w=[%s] magsize=[%d] sshot=[%s] qsize=[%d] shotnum=[%d]",
                            IsWorking()?"true":"false",
                            m_magazine.size(),
                            m_bFireSingleShot?"true":"false",
                            m_iQueueSize,
                            m_iShotNum);
                }
        */
        if (iAmmoElapsed == 0)
            OnMagazineEmpty();

        StopShooting();
    }
    else
    {
        fShotTimeCounter -= dt;
    }
}

void CWeaponMagazined::state_Misfire(float dt)
{
    OnEmptyClick();
    SwitchState(eIdle);

    bMisfire = true;

    UpdateSounds();
}

void CWeaponMagazined::state_MagEmpty(float dt) {}

void CWeaponMagazined::SetDefaults() { CWeapon::SetDefaults(); }

void CWeaponMagazined::OnShot()
{
    // Если актор бежит - останавливаем его
    if (ParentIsActor())
        Actor()->set_state_wishful(Actor()->get_state_wishful() & (~mcSprint));

    // Sound
    m_layered_sounds.PlaySound(m_sSndShotCurrent.c_str(), get_LastFP(), H_Root(), !!GetHUDmode(), false, (u8)-1);

    if (m_sounds.FindSoundItem("sndPumpGun", false))
        PlaySound("sndPumpGun", get_LastFP());

    // Camera
    AddShotEffector();

    // Animation
    PlayAnimShoot();

    // Shell Drop: a 3D case (WeaponShells.h), else the particles
    Fvector vel;
    PHGetLinearVell(vel);
    if (!LaunchShell3d(get_LastSP()) && m_bUse2DShells)
        OnShellDrop(get_LastSP(), vel);

    // Огонь из ствола
    StartFlameParticles();

    // дым из ствола
    ForceUpdateFireParticles();
    StartSmokeParticles(get_LastFP(), vel);
}

void CWeaponMagazined::OnEmptyClick() { PlaySound("sndEmptyClick", get_LastFP()); }

void CWeaponMagazined::OnAnimationEnd(u32 state)
{
    switch (state)
    {
    case eReload:
        ReloadMagazine();
        SwitchState(eIdle);
        break; // End of reload animation
    case eHiding: SwitchState(eHidden); break; // End of Hide
    case eShowing: SwitchState(eIdle); break; // End of Show
    case eFireMode: SwitchState(eIdle); break; // End of misfire animation
    case eIdle: switch2_Idle(); break; // Keep showing idle
    }
    inherited::OnAnimationEnd(state);
}

void CWeaponMagazined::switch2_FireMode()
{
    if (GetState() != eFireMode)
        return;

    FireEnd();

    if (AnimationExist("anm_changefiremode") || AnimationExist("anm_firemode"))
        PlayHUDMotionSuffix({"anm_changefiremode", "anm_firemode"}, true, GetState());
    else
        SwitchState(eIdle);
		
    SetPending(TRUE);
}

void CWeaponMagazined::switch2_Idle()
{
    m_iShotNum = 0;
    if (m_fOldBulletSpeed != 0.f)
        SetBulletSpeed(m_fOldBulletSpeed);

    SetPending(FALSE);
    PlayAnimIdle();
}

#ifdef DEBUG
#include "ai/stalker/ai_stalker.h"
#include "object_handler_planner.h"
#endif
void CWeaponMagazined::switch2_Fire()
{
    CInventoryOwner* io = smart_cast<CInventoryOwner*>(H_Parent());
    if (!io)
        return;

    CInventoryItem* ii = smart_cast<CInventoryItem*>(this);
    if (ii != io->inventory().ActiveItem())
    {
        Msg("WARNING: Not an active item, item %s, owner %s, active item %s", *cName(), *H_Parent()->cName(),
            io->inventory().ActiveItem() ? *io->inventory().ActiveItem()->object().cName() : "no_active_item");
        return;
    }
#ifdef DEBUG
    if (!(io && (ii == io->inventory().ActiveItem())))
    {
        CAI_Stalker* stalker = smart_cast<CAI_Stalker*>(H_Parent());
        if (stalker)
        {
            stalker->planner().show();
            stalker->planner().show_current_world_state();
            stalker->planner().show_target_world_state();
        }
    }
#endif // DEBUG

    //
    //	VERIFY2(
    //		io && (ii == io->inventory().ActiveItem()),
    //		make_string(
    //			"item[%s], parent[%s]",
    //			*cName(),
    //			H_Parent() ? *H_Parent()->cName() : "no_parent"
    //		)
    //	);

    m_bStopedAfterQueueFired = false;
    m_bFireSingleShot = true;
    m_iShotNum = 0;
}

void CWeaponMagazined::switch2_Empty()
{
    if ((!Core.Features.test(xrCore::Feature::autoreload_wpn) || !AutoreloadingEnabled) && smart_cast<CActor*>(H_Parent()))
    {
        OnEmptyClick();
        return;
    }

    OnZoomOut();

    if (!TryReload())
    {
        OnEmptyClick();
    }
    else
    {
        inherited::FireEnd();
    }
}
void CWeaponMagazined::PlayReloadSound()
{
    if (m_sounds_enabled)
    {
        const char* sound_name{};
        if (IsGrenadeMode() && m_sounds.FindSoundItem("sndReloadG", false))
            sound_name = "sndReloadG";
        else if (bMisfire && m_sounds.FindSoundItem("sndReloadMisfire", false))
            sound_name = "sndReloadMisfire";
        else
        {
            u8 bullets_to_load = iMagazineSize - GetAvailableCartridgesToLoad(!iAmmoElapsed);

            string128 sndReloadName{};
            xr_strconcat(sndReloadName, "sndReload",
                         (bullets_to_load > 0 && m_set_next_ammoType_on_reload == undefined_ammo_type) ? std::to_string(bullets_to_load).c_str() : "Empty");

            if (m_sounds.FindSoundItem(sndReloadName, false))
                sound_name = sndReloadName;
            else
                sound_name = "sndReload";
        }

        PlaySound(sound_name, get_LastFP());
    }
}

void CWeaponMagazined::switch2_Reload()
{
    CWeapon::FireEnd();

    if (CartridgeInTheChamberEnabled && (iAmmoElapsed > 0) && !IsGrenadeMode())
        CartridgeInTheChamber = 1;
    else
        CartridgeInTheChamber = 0;

    PlayReloadSound();
    PlayAnimReload();
    SetPending(TRUE);
}

void CWeaponMagazined::switch2_Hiding()
{
    OnZoomOut();
    CWeapon::FireEnd();

    if (m_sounds_enabled)
        PlaySound("sndHide", get_LastFP());

    PlayAnimHide();
    SetPending(TRUE);
}

void CWeaponMagazined::switch2_Hidden()
{
    CWeapon::FireEnd();

    StopCurrentAnimWithoutCallback();

    signal_HideComplete();
    RemoveShotEffector();
}
void CWeaponMagazined::switch2_Showing()
{
    if (m_sounds_enabled)
        PlaySound("sndShow", get_LastFP());

    SetPending(TRUE);
    PlayAnimShow();
}

bool CWeaponMagazined::Action(u16 cmd, u32 flags)
{
    if (inherited::Action(cmd, flags))
        return true;

    //если оружие чем-то занято, то ничего не делать
    if (IsPending() && cmd != kWPN_FIREMODE_PREV && cmd != kWPN_FIREMODE_NEXT)
        return false;

    switch (cmd)
    {
    case kWPN_RELOAD: {
        if (!ParentIsActor() || !(g_actor->get_state() & mcSprint))
            if (flags & CMD_START)
                if (iAmmoElapsed < iMagazineSize || (IsMisfire() && !IsGrenadeMode()))
                    Reload();
    }
        return true;
    case kWPN_FIREMODE_PREV: {
        if (flags & CMD_START)
        {
            OnPrevFireMode(flags & CMD_OPT);
            return true;
        }
    }
    break;
    case kWPN_FIREMODE_NEXT: {
        if (flags & CMD_START)
        {
            OnNextFireMode(flags & CMD_OPT);
            return true;
        }
    }
    break;
    }
    return false;
}

bool CWeaponMagazined::AttachIsBlockedByAnotherAddon(const shared_str& addon_name)
{
    if (addon_name.empty())
        return false;

    static auto is_addon_attached_by_section = [&](const shared_str& name) {

        if (name == GetScopeName())
            return IsScopeAttached();
        if (name == GetSilencerName())
            return IsSilencerAttached();
        if (name == GetGrenadeLauncherName())
            return IsGrenadeLauncherAttached();

        return false;
    };

    if (m_sScopeParams.contains(addon_name))
        return std::ranges::any_of(m_sScopeParams.at(addon_name).blocked_by_addons, is_addon_attached_by_section);

    if (m_sSilencerName == addon_name)
        return std::ranges::any_of(silencer_blocked_by_addons, is_addon_attached_by_section);

    if (m_sGrenadeLauncherName == addon_name)
        return std::ranges::any_of(grenade_launcher_blocked_by_addons, is_addon_attached_by_section);

    return false;
}

bool CWeaponMagazined::CanAttach(const PIItem pIItem)
{
    CScope* pScope = smart_cast<CScope*>(pIItem);
    CSilencer* pSilencer = smart_cast<CSilencer*>(pIItem);
    CGrenadeLauncher* pGrenadeLauncher = smart_cast<CGrenadeLauncher*>(pIItem);

    if (pScope && ScopeAttachable() && !IsScopeAttached())
    {
        auto it = m_scopes.begin();
        for (; it != m_scopes.end(); ++it)
        {
            shared_str s_scope_name = pSettings->r_string((*it), "scope_name");
            if ((s_scope_name == pIItem->object().cNameSect()) && !AttachIsBlockedByAnotherAddon(s_scope_name))
                return true;
        }
        return false;
    }

    if (pSilencer && SilencerAttachable() && !IsSilencerAttached() && !GetSilencerName().empty() && (GetSilencerName() == pIItem->object().cNameSect()) &&
        !AttachIsBlockedByAnotherAddon(GetSilencerName()))
        return true;

    if (pGrenadeLauncher && GrenadeLauncherAttachable() && !IsGrenadeLauncherAttached() && !GetGrenadeLauncherName().empty() &&
        GetGrenadeLauncherName() == pIItem->object().cNameSect() && !AttachIsBlockedByAnotherAddon(GetGrenadeLauncherName()))
        return true;

    return inherited::CanAttach(pIItem);
}

bool CWeaponMagazined::CanDetach(const char* item_section_name)
{
    if (ScopeAttachable() && IsScopeAttached())
    {
        auto it = m_scopes.begin();
        for (; it != m_scopes.end(); ++it)
        {
            if (pSettings->r_string((*it), "scope_name") == item_section_name)
                return true;
        }
        return false;
    }

    if (SilencerAttachable() && IsSilencerAttached() && !GetSilencerName().empty() && (GetSilencerName().c_str() == item_section_name))
        return true;

    if (GrenadeLauncherAttachable() && IsGrenadeLauncherAttached() && !GetGrenadeLauncherName().empty() && (GetGrenadeLauncherName().c_str() == item_section_name))
        return true;

    return inherited::CanDetach(item_section_name);
}

bool CWeaponMagazined::Attach(PIItem pIItem, bool b_send_event)
{
    bool result = false;

    CScope* pScope = smart_cast<CScope*>(pIItem);
    CSilencer* pSilencer = smart_cast<CSilencer*>(pIItem);
    CGrenadeLauncher* pGrenadeLauncher = smart_cast<CGrenadeLauncher*>(pIItem);

    if (CanAttach(pIItem))
    {
        if (pScope)
        {
            auto it = m_scopes.begin();
            for (; it != m_scopes.end(); ++it)
            {
                shared_str s_scope_name = pSettings->r_string((*it), "scope_name");
                if (s_scope_name == pIItem->object().cNameSect())
                    m_cur_scope = u8(it - m_scopes.begin());
            }

            m_flagsAddOnState |= CSE_ALifeItemWeapon::eWeaponAddonScope;
            result = true;
        }
        else if (pSilencer)
        {
            m_flagsAddOnState |= CSE_ALifeItemWeapon::eWeaponAddonSilencer;
            result = true;
        }
        else if (pGrenadeLauncher)
        {
            m_flagsAddOnState |= CSE_ALifeItemWeapon::eWeaponAddonGrenadeLauncher;
            result = true;
        }
    }

    if (result)
    {
        if (b_send_event)
            pIItem->object().DestroyObject();

        InitAddons();
        UpdateAimOffsets();
        UpdateAddonsVisibility();

        if (GetState() == eIdle)
            PlayAnimIdle();

        return true;
    }
    else
        return inherited::Attach(pIItem, b_send_event);
}

bool CWeaponMagazined::DetachScope(const char* item_section_name, bool b_spawn_item)
{
    bool detached = false;
    auto it = m_scopes.begin();
    for (; it != m_scopes.end(); ++it)
    {
        LPCSTR iter_scope_name = pSettings->r_string((*it), "scope_name");
        if (!xr_strcmp(iter_scope_name, item_section_name))
        {
            m_cur_scope = 0;
            m_cur_scope_show_bones.clear();
            m_cur_scope_hide_bones.clear();
            detached = true;
        }
    }
    return detached;
}

bool CWeaponMagazined::Detach(const char* item_section_name, bool b_spawn_item)
{
    if (CanDetach(item_section_name))
    {
        if (DetachScope(item_section_name, b_spawn_item))
        {
            m_flagsAddOnState &= ~CSE_ALifeItemWeapon::eWeaponAddonScope;

            InitAddons();
            UpdateAimOffsets();
            UpdateAddonsVisibility();

            return CInventoryItemObject::Detach(item_section_name, b_spawn_item);
        }

        if (xr_strcmp(GetSilencerName().c_str(), item_section_name) == 0)
        {
            m_flagsAddOnState &= ~CSE_ALifeItemWeapon::eWeaponAddonSilencer;

            InitAddons();
            UpdateAddonsVisibility();

            return CInventoryItemObject::Detach(item_section_name, b_spawn_item);
        }

        if (xr_strcmp(GetGrenadeLauncherName().c_str(), item_section_name) == 0)
        {
            m_flagsAddOnState &= ~CSE_ALifeItemWeapon::eWeaponAddonGrenadeLauncher;

            InitAddons();
            UpdateAddonsVisibility();

            return CInventoryItemObject::Detach(item_section_name, b_spawn_item);
        }

        return inherited::Detach(item_section_name, b_spawn_item);
    }

    return false;
}

// 3D scope keys found in the section; the others keep their values (defaults, or the scope item's keys under a scopes_sect entry's)
void CWeaponMagazined::Load3dssParams(LPCSTR section)
{
    auto& p = m_3dss_params;

    p.m_f3dssHudFov = READ_IF_EXISTS(pSettings, r_float, section, "3d_lense_hud_fov", p.m_f3dssHudFov);
    p.reticle_size = READ_IF_EXISTS(pSettings, r_float, section, "3d_reticle_size", p.reticle_size);
    p.eye_relief = READ_IF_EXISTS(pSettings, r_float, section, "3d_eye_relief", p.eye_relief);
    p.exit_pupil = READ_IF_EXISTS(pSettings, r_float, section, "3d_exit_pupil", p.exit_pupil);
    p.ffp = READ_IF_EXISTS(pSettings, r_float, section, "3d_ffp", p.ffp);
    p.min_zoom = READ_IF_EXISTS(pSettings, r_float, section, "3d_min_zoom", p.min_zoom);
    p.zoom_factor = READ_IF_EXISTS(pSettings, r_float, section, "3d_zoom_factor", p.zoom_factor);
    p.reflection_hue = READ_IF_EXISTS(pSettings, r_float, section, "3d_reflection_hue", p.reflection_hue);
    p.image_type = READ_IF_EXISTS(pSettings, r_float, section, "3d_image_type", p.image_type);
    p.reticle_type = READ_IF_EXISTS(pSettings, r_float, section, "3d_reticle_type", p.reticle_type);
    p.dirt_intensity = READ_IF_EXISTS(pSettings, r_float, section, "3d_dirt_intensity", p.dirt_intensity);
    p.chroma_power = READ_IF_EXISTS(pSettings, r_float, section, "3d_chroma_power", p.chroma_power);
    p.mark_number = READ_IF_EXISTS(pSettings, r_float, section, "mark_number", p.mark_number);
    p.lens_color = READ_IF_EXISTS(pSettings, r_fvector3, section, "3d_lens_color", p.lens_color);
    p.NVG_BLUR = READ_IF_EXISTS(pSettings, r_bool, section, "3d_nvg_blur", p.NVG_BLUR);
    p.PARALLAX_SHADOW = READ_IF_EXISTS(pSettings, r_bool, section, "3d_parallax_shadow", p.PARALLAX_SHADOW);
    p.SEE_THROUGH = READ_IF_EXISTS(pSettings, r_bool, section, "3d_see_through", p.SEE_THROUGH);
    p.THERMAL_PIXELATION = READ_IF_EXISTS(pSettings, r_bool, section, "3d_thermal_pixelation", p.THERMAL_PIXELATION);
    p.CHROMATISM = READ_IF_EXISTS(pSettings, r_bool, section, "3d_chromatism", p.CHROMATISM);

    saved_3dss_section = section;
}

void CWeaponMagazined::InitZoomParams(LPCSTR section, bool useTexture)
{
    //m_fMinZoomK = def_min_zoom_k;
    //m_fZoomStepCount = def_zoom_step_count;

    LPCSTR dynamicZoomParams = READ_IF_EXISTS(pSettings, r_string, section, "scope_dynamic_zoom", NULL);
    if (dynamicZoomParams)
    {
        int num_zoom_param = _GetItemCount(dynamicZoomParams);

        ASSERT_FMT(num_zoom_param >= 1, "!![%s] : Invalid scope_dynamic_zoom parameter in section [%s]", __FUNCTION__, section);

        string128 tmp;
        m_zoom_params.m_bUseDynamicZoom = CInifile::IsBOOL(_GetItem(dynamicZoomParams, 0, tmp));

        //if (num_zoom_param > 1)
        //    m_fZoomStepCount = atof(_GetItem(dynamicZoomParams, 1, tmp));

        //if (num_zoom_param > 2)
        //    m_fMinZoomK = atof(_GetItem(dynamicZoomParams, 2, tmp));
    }
    else
        m_zoom_params.m_bUseDynamicZoom = false;

    m_zoom_params.m_fScopeInertionFactor = READ_IF_EXISTS(pSettings, r_float, section, "scope_inertion_factor", m_fControlInertionFactor);
    //clamp(m_zoom_params.m_fScopeInertionFactor, m_fControlInertionFactor, m_zoom_params.m_fScopeInertionFactor); //???

    m_zoom_params.m_fScopeZoomFactor = pSettings->r_float(section, "scope_zoom_factor");
    m_zoom_params.m_sUseZoomPostprocess = READ_IF_EXISTS(pSettings, r_string, section, "scope_nightvision", 0);
    m_zoom_params.m_sUseBinocularVision = READ_IF_EXISTS(pSettings, r_string, section, "scope_alive_detector", 0);

    // m_fZoomHudFov = READ_IF_EXISTS(pSettings, r_float, section, "scope_zoom_hud_fov", 0.0f);
    m_3dss_params = S3DSSparams{};
    Load3dssParams(section);

    if (m_UIScope)
        xr_delete(m_UIScope);

    if (useTexture)
    {
        shared_str scope_tex_name = READ_IF_EXISTS(pSettings, r_string, section, "scope_texture", "");
        //const bool scope_tex_autoresize = READ_IF_EXISTS(pSettings, r_bool, section, "scope_texture_autoresize", true);

        if (scope_tex_name.size() > 0 && !scope_tex_name.equal("none"))
        {
            m_UIScope = xr_new<CUIWindow>();

            //bool was_set = false;
            LoadScope(scope_tex_name);
            //if (Core.Features.test(xrCore::Feature::cop_style_scope_texture))
            /* {
                createWpnScopeXML();

                if (pWpnScopeXml->NavigateToNode(scope_tex_name.c_str()))
                {
                    CUIXmlInit::InitWindow(*pWpnScopeXml, scope_tex_name.c_str(), 0, m_UIScope);

                    //was_set = true;
                }
                else if (pWpnScopeXml->NavigateToNode("wpn_crosshair_fallback") && READ_IF_EXISTS(pSettings, r_bool, section, "wpn_crosshair_fallback", true))
                {
                    CUIXmlInit::InitWindow(*pWpnScopeXml, "wpn_crosshair_fallback", 0, m_UIScope);

                    //was_set = true;

                    CUIWindow* scope_wnd = m_UIScope->FindChild("scope_texture");
                    if (scope_wnd && smart_cast<CUIStatic*>(scope_wnd))
                    {
                        smart_cast<CUIStatic*>(scope_wnd)->InitTexture(scope_tex_name.c_str());
                    }
                }
            }*/
            
            /* if (!was_set)
            {
                m_UIScope->SetWndRect(0, 0, UI_BASE_WIDTH, UI_BASE_HEIGHT);

                // legacy mode
                CUIStatic* inner = xr_new<CUIStatic>();
                inner->SetAutoDelete(true);
                inner->SetWndRect(0, 0, UI_BASE_WIDTH, UI_BASE_HEIGHT);
                inner->SetStretchTexture(true);
                inner->GetStaticItem()->Init(scope_tex_name.c_str(), (Core.Features.test(xrCore::Feature::scope_textures_autoresize) && scope_tex_autoresize) ? "hud\\scope" : "hud\\default", 0, 0, alNone);
                m_UIScope->AttachChild(inner);
            }*/
        }
    }
}

void CWeaponMagazined::InitAddons()
{
    //////////////////////////////////////////////////////////////////////////
    // Прицел
    m_zoom_params.m_fIronSightZoomFactor = READ_IF_EXISTS(pSettings, r_float, cNameSect(), "ironsight_zoom_factor", 50.0f);

    if (m_scopeHUDVisual)
    {
        IRenderVisual* v = m_scopeHUDVisual->dcast_RenderVisual();
        ::Render->model_Delete(v);
        m_scopeHUDVisual = nullptr;
        // Msg("Function %s Scope Visual = %s Scope Status = %s", __FUNCTION__, m_scopeHUDVisual, m_eScopeStatus);
    }

    if (m_scopeVisual)
    {
        IRenderVisual* v = m_scopeVisual->dcast_RenderVisual();
        ::Render->model_Delete(v);
        m_scopeVisual = nullptr;
        // Msg("Function %s Scope Visual = %s Scope Status = %s", __FUNCTION__, m_scopeVisual, m_eScopeStatus);
    }

    m_scopeAttach = false;

    if (IsScopeAttached())
    {
        if (ScopeAttachable())
        {
            AttachableParams& scope = m_sScopeParams[*GetScopeName()];
            m_iScopeX = scope.x;
            m_iScopeY = scope.y;

            m_scopeAttach = LoadScopeAttachParams(m_scopes[m_cur_scope].c_str());
            // one scope item sits on different weapons as different models: the entry's keys over the item's.
            // A single scope has the weapon section as its entry, where these keys mean the weapon itself (scope_zoom_factor: the iron sight)
            LPCSTR entry = m_scopes[m_cur_scope].c_str();
            const bool own_entry = m_scopes[m_cur_scope] != cNameSect();
            const bool ignore_texture = m_zoom_params.m_bIgnoreScopeTexture || (own_entry && READ_IF_EXISTS(pSettings, r_bool, entry, "ignore_scope_texture", false));

            InitZoomParams(*GetScopeName(), !ignore_texture);

            if (own_entry)
                m_zoom_params.m_fScopeZoomFactor = READ_IF_EXISTS(pSettings, r_float, entry, "scope_zoom_factor", m_zoom_params.m_fScopeZoomFactor);
            if (pSettings->line_exist(entry, "3d_lense_hud_fov"))
                Load3dssParams(entry);

            m_cur_scope_show_bones.clear();
            m_cur_scope_hide_bones.clear();
			if (pSettings->line_exist(m_scopes[m_cur_scope], "show_bones"))
            {
                m_cur_scope_show_bones.clear();
                LPCSTR BonesToShow = pSettings->r_string(m_scopes[m_cur_scope], "show_bones");

                for (int i = 0; i < _GetItemCount(BonesToShow); i++)
                {
                    string128 bone;
                    _GetItem(BonesToShow, i, bone);

                    m_cur_scope_show_bones.push_back(bone);
                }
            }

            if (pSettings->line_exist(m_scopes[m_cur_scope], "hide_bones"))
            {
                m_cur_scope_hide_bones.clear();
                LPCSTR BonesToHide = pSettings->r_string(m_scopes[m_cur_scope], "hide_bones");

                for (int i = 0; i < _GetItemCount(BonesToHide); i++)
                {
                    string128 bone;
                    _GetItem(BonesToHide, i, bone);

                    m_cur_scope_hide_bones.push_back(bone);
                }
            }
        }
        else if (m_eScopeStatus == ALife::eAddonPermanent)
        {
            InitZoomParams(cNameSect().c_str(), !m_zoom_params.m_bIgnoreScopeTexture);

            // CWeaponBinoculars always use dynamic zoom
            m_zoom_params.m_bUseDynamicZoom = m_zoom_params.m_bUseDynamicZoom || !!smart_cast<CWeaponBinoculars*>(this);

            m_scopeAttach = LoadScopeAttachParams(cNameSect().c_str());
        }

        if (m_scopeAttach)
        {
            ::Render->shader_option_hud_loading(true);
            m_scopeHUDVisual = smart_cast<IKinematics*>(::Render->model_Create(m_scopeHUDAttachVisual.c_str()));
            ::Render->shader_option_hud_loading(false);

            m_scopeVisual = smart_cast<IKinematics*>(::Render->model_Create(m_scopeAttachVisual.c_str()));

            m_bNeedUpdateAddonsHudParams = true;
        }
    }
    else
    {
        m_zoom_params.m_bUseDynamicZoom = false;

        if (IsZoomEnabled())
        {
            InitZoomParams(cNameSect().c_str(), !!READ_IF_EXISTS(pSettings, r_bool, cNameSect(), "force_scope_texture", false));

            // for weapon without any scope - scope_zoom_factor will overrider ironsight_zoom_factor
            m_zoom_params.m_fIronSightZoomFactor = m_zoom_params.m_fScopeZoomFactor;
        }
        else
        {
        //    m_fZoomHudFov = 0.0f;
            m_3dss_params.m_f3dssHudFov = 0.0f;
            saved_3dss_section = nullptr;

            m_zoom_params.m_fScopeInertionFactor = m_fControlInertionFactor;
        }
    }

    if (m_zoom_params.m_bUseDynamicZoom)
    {
        {
            //if (Core.Features.test(xrCore::Feature::ogse_wpn_zoom_system))
            //{
            //    float delta, min_zoom_factor;
            //    GetZoomData(m_zoom_params.m_fScopeZoomFactor, delta, min_zoom_factor);
            //
            //    m_fRTZoomFactor = min_zoom_factor; // set minimal zoom by default for ogse mode
            //}
            //else
            {
                m_fRTZoomFactor = m_zoom_params.m_fScopeZoomFactor;
            }
        }
    }

    if (IsSilencerAttached() && SilencerAttachable())
    {
        m_sFlameParticlesCurrent = m_sSilencerFlameParticles;
        m_sSmokeParticlesCurrent = m_sSilencerSmokeParticles;
        m_sSndShotCurrent = "sndSilencerShot";

        // подсветка от выстрела
        LoadLights(*cNameSect(), "silencer_");
        ApplySilencerKoeffs();
    }
    else
    {
        m_sFlameParticlesCurrent = m_sFlameParticles;
        m_sSmokeParticlesCurrent = m_sSmokeParticles;
        m_sSndShotCurrent = "sndShot";

        // подсветка от выстрела
        LoadLights(*cNameSect(), "");
        ResetSilencerKoeffs();
    }

    inherited::InitAddons();
}

void CWeaponMagazined::LoadSilencerKoeffs()
{
    if (m_eSilencerStatus == ALife::eAddonAttachable)
    {
        LPCSTR sect = m_sSilencerName.c_str();
        m_silencer_koef.hit_power = READ_IF_EXISTS(pSettings, r_float, sect, "bullet_hit_power_k", 1.0f);
        m_silencer_koef.hit_impulse = READ_IF_EXISTS(pSettings, r_float, sect, "bullet_hit_impulse_k", 1.0f);
        m_silencer_koef.bullet_speed = READ_IF_EXISTS(pSettings, r_float, sect, "bullet_speed_k", 1.0f);
        m_silencer_koef.fire_dispersion = READ_IF_EXISTS(pSettings, r_float, sect, "fire_dispersion_base_k", 1.0f);
        m_silencer_koef.cam_dispersion = READ_IF_EXISTS(pSettings, r_float, sect, "cam_dispersion_k", 1.0f);
        m_silencer_koef.cam_disper_inc = READ_IF_EXISTS(pSettings, r_float, sect, "cam_dispersion_inc_k", 1.0f);
    }

    clamp(m_silencer_koef.hit_power, 0.0f, 1.0f);
    clamp(m_silencer_koef.hit_impulse, 0.0f, 1.0f);
    clamp(m_silencer_koef.bullet_speed, 0.0f, 1.0f);
    clamp(m_silencer_koef.fire_dispersion, 0.0f, 3.0f);
    clamp(m_silencer_koef.cam_dispersion, 0.0f, 1.0f);
    clamp(m_silencer_koef.cam_disper_inc, 0.0f, 1.0f);
}

void CWeaponMagazined::ApplySilencerKoeffs() { cur_silencer_koef = m_silencer_koef; }

void CWeaponMagazined::ResetSilencerKoeffs() { cur_silencer_koef.Reset(); }

void CWeaponMagazined::PlayAnimShow()
{
    if (GetState() == eShowing)
        PlayHUDMotionSuffix({"anm_show"}, false, GetState());
}

void CWeaponMagazined::PlayAnimHide()
{
    if (GetState() == eHiding)
        PlayHUDMotionSuffix({"anm_hide"}, true, GetState());
}

void CWeaponMagazined::PlayAnimReload()
{
    if (GetState() == eReload)
    {
        // в оригинальной игре анимации перезарядки двустволок идут от обратной логики; пока что будет такой костыль
        bool b_size_one =
            ((m_magazine.size() == 1 || !HaveCartridgeInInventory(2)) && (m_set_next_ammoType_on_reload == undefined_ammo_type || m_ammoType == m_set_next_ammoType_on_reload));
        const char* bm_16_cop_anim = b_size_one ? "anm_reload_1" : "anm_reload_2";

        PlayHUDMotionSuffix({"anm_reload", bm_16_cop_anim}, true, GetState());
    }
}

void CWeaponMagazined::PlayAnimShoot()
{
    if (GetState() == eFire)
        PlayHUDMotionSuffix({"anm_shoot", "anm_shots", "anm_shot"}, false, GetState());
}

void CWeaponMagazined::OnZoomIn()
{
    inherited::OnZoomIn();

    if (GetState() == eIdle)
        PlayAnimIdle();

    CActor* pActor = smart_cast<CActor*>(H_Parent());
    if (pActor)
    {
        CEffectorZoomInertion* S = smart_cast<CEffectorZoomInertion*>(pActor->Cameras().GetCamEffector(eCEZoom));
        if (!S)
        {
            S = (CEffectorZoomInertion*)pActor->Cameras().AddCamEffector(xr_new<CEffectorZoomInertion>());
            S->Init(this);
        }
        S->SetRndSeed(pActor->GetZoomRndSeed());
        R_ASSERT(S);
    }
}
void CWeaponMagazined::OnZoomOut()
{
    if (!IsZoomed())
        return;

    inherited::OnZoomOut();

    if (GetState() == eIdle)
        PlayAnimIdle();

    CActor* pActor = smart_cast<CActor*>(H_Parent());

    if (pActor)
        pActor->Cameras().RemoveCamEffector(eCEZoom);
}

// переключение режимов стрельбы одиночными и очередями
bool CWeaponMagazined::SwitchMode()
{
    if (eIdle != GetState() || IsPending())
        return false;

    if (SingleShotMode())
        m_iQueueSize = WEAPON_ININITE_QUEUE;
    else
        m_iQueueSize = 1;

    PlaySound("sndEmptyClick", get_LastFP());

    return true;
}

void CWeaponMagazined::OnNextFireMode(bool opt)
{
    if (!m_bHasDifferentFireModes)
        return;
    if (GetState() != eIdle)
        return;
    if (opt && m_iCurFireMode + 1 == m_aFireModes.size())
        return;
    m_iCurFireMode = (m_iCurFireMode + 1 + m_aFireModes.size()) % m_aFireModes.size();
    SetQueueSize(GetCurrentFireMode());

    if (m_sounds.FindSoundItem("sndFireMode", false))
        PlaySound("sndFireMode", get_LastFP());

    SwitchState(eFireMode);
};

void CWeaponMagazined::OnPrevFireMode(bool opt)
{
    if (!m_bHasDifferentFireModes)
        return;
    if (GetState() != eIdle)
        return;
    if (opt && m_iCurFireMode == 0)
        return;
    m_iCurFireMode = (m_iCurFireMode - 1 + m_aFireModes.size()) % m_aFireModes.size();
    SetQueueSize(GetCurrentFireMode());

    if (m_sounds.FindSoundItem("sndFireMode", false))
        PlaySound("sndFireMode", get_LastFP());

    SwitchState(eFireMode);
};

void CWeaponMagazined::OnH_A_Chield()
{
    if (m_bHasDifferentFireModes)
    {
        CActor* actor = smart_cast<CActor*>(H_Parent());
        if (!actor)
            SetQueueSize(-1);
        else
            SetQueueSize(GetCurrentFireMode());
    };
    inherited::OnH_A_Chield();
};

void CWeaponMagazined::SetQueueSize(int size) { m_iQueueSize = size; };

float CWeaponMagazined::GetWeaponDeterioration()
{
    // modified by Peacemaker [17.10.08]
    //	if (!m_bHasDifferentFireModes || m_iPrefferedFireMode == -1 || u32(GetCurrentFireMode()) <= u32(m_iPrefferedFireMode))
    //		return inherited::GetWeaponDeterioration();
    //	return m_iShotNum*conditionDecreasePerShot;
    return (m_iShotNum == 1) ? conditionDecreasePerShot : conditionDecreasePerQueueShot;
};

void CWeaponMagazined::save(NET_Packet& output_packet)
{
    inherited::save(output_packet);
    save_data(m_iQueueSize, output_packet);
    save_data(m_iShotNum, output_packet);
    save_data(m_iCurFireMode, output_packet);
}

void CWeaponMagazined::load(IReader& input_packet)
{
    inherited::load(input_packet);
    load_data(m_iQueueSize, input_packet);
    SetQueueSize(m_iQueueSize);
    load_data(m_iShotNum, input_packet);
    load_data(m_iCurFireMode, input_packet);
}

void CWeaponMagazined::net_Export(NET_Packet& P)
{
    inherited::net_Export(P);

    P.w_u8(u8(m_iCurFireMode & 0x00ff));
}

void CWeaponMagazined::net_Import(NET_Packet& P)
{
    inherited::net_Import(P);

    m_iCurFireMode = P.r_u8();
    SetQueueSize(GetCurrentFireMode());
}

#include "string_table.h"
bool CWeaponMagazined::GetBriefInfo(II_BriefInfo& info)
{
    VERIFY(m_pInventory);
    string32 int_str;

    const int ae = GetAmmoElapsed();
    xr_sprintf(int_str, "%d", ae);
    info.cur_ammo._set(int_str);

    if (HasFireModes())
    {
        if (m_iQueueSize == WEAPON_ININITE_QUEUE)
            info.fire_mode._set("A");
        else
        {
            xr_sprintf(int_str, "%d", m_iQueueSize);
            info.fire_mode._set(int_str);
        }
    }
    else
        info.fire_mode._set("");

    if (m_pInventory->ModifyFrame() <= m_BriefInfo_CalcFrame)
        return false;

    GetSuitableAmmoTotal();

    info.grenade = "";

    const u32 at_size = m_ammoTypes.size();
    if (unlimited_ammo() || at_size == 0)
    {
        info.bag_ammo._set("--");
        info.fmj_ammo._set("--");
        info.ap_ammo._set("--");

        xr_sprintf(int_str, "%d/--", ae);
        info.full_ammo._set(int_str);
    }
    else
    {
        info.fmj_ammo._set("");
        info.ap_ammo._set("");

        int total = 0;
        if (at_size >= 1)
        {
            const int fmj = GetAmmoCount(0);
            xr_sprintf(int_str, "%d", fmj);
            info.fmj_ammo._set(int_str);
            total += fmj;
        }
        if (at_size >= 2)
        {
            const int ap = GetAmmoCount(1);
            xr_sprintf(int_str, "%d", ap);
            info.ap_ammo._set(int_str);
            total += ap;
        }

        xr_sprintf(int_str, "/%d", total);
        info.bag_ammo._set(int_str);

        xr_sprintf(int_str, "%d/%d", ae, total);
        info.full_ammo._set(int_str);
    }

    if (ae != 0 && m_magazine.size() != 0)
    {
        LPCSTR ammo_type = m_ammoTypes[m_magazine.back().m_LocalAmmoType].c_str();
        info.name._set(CStringTable().translate(pSettings->r_string(ammo_type, "inv_name_short")));
        info.icon._set(ammo_type);
    }
    else
    {
        LPCSTR ammo_type = m_ammoTypes[m_ammoType].c_str();
        info.name._set(CStringTable().translate(pSettings->r_string(ammo_type, "inv_name_short")));
        info.icon._set(ammo_type);
    }
    return true;
}

bool CWeaponMagazined::install_upgrade_impl(LPCSTR section, bool test)
{
    bool result = inherited::install_upgrade_impl(section, test);

    LPCSTR str;
    // fire_modes = 1, 2, -1
    bool result2 = process_if_exists_set(section, "fire_modes", &CInifile::r_string, str, test);
    if (result2 && !test)
    {
        int ModesCount = _GetItemCount(str);
        m_aFireModes.clear();
        for (int i = 0; i < ModesCount; ++i)
        {
            string16 sItem;
            _GetItem(str, i, sItem);
            m_aFireModes.push_back((s8)atoi(sItem));
        }
        m_iCurFireMode = ModesCount - 1;
    }
    result |= result2;

    result |= process_if_exists_set(section, "base_dispersioned_bullets_count", &CInifile::r_s32, m_iBaseDispersionedBulletsCount, test);
    result |= process_if_exists_set(section, "base_dispersioned_bullets_speed", &CInifile::r_float, m_fBaseDispersionedBulletsSpeed, test);

    // sounds (name of the sound, volume (0.0 - 1.0), delay (sec))
    result2 = process_if_exists_set(section, "snd_draw", &CInifile::r_string, str, test);
    if (result2 && !test)
    {
        m_sounds.LoadSound(section, "snd_draw", "sndShow", false, m_eSoundShow);
    }
    result |= result2;

    result2 = process_if_exists_set(section, "snd_holster", &CInifile::r_string, str, test);
    if (result2 && !test)
    {
        m_sounds.LoadSound(section, "snd_holster", "sndHide", false, m_eSoundHide);
    }
    result |= result2;

    result2 = process_if_exists_set(section, "snd_shoot", &CInifile::r_string, str, test);
    if (result2 && !test)
    {
        m_layered_sounds.LoadSound(section, "snd_shoot", "sndShot", false, m_eSoundShot);
    }
    result |= result2;

    result2 = process_if_exists_set(section, "snd_empty", &CInifile::r_string, str, test);
    if (result2 && !test)
    {
        m_sounds.LoadSound(section, "snd_empty", "sndEmptyClick", false, m_eSoundEmptyClick);
    }
    result |= result2;

    result2 = process_if_exists_set(section, "snd_reload", &CInifile::r_string, str, test);
    if (result2 && !test)
    {
        m_sounds.LoadSound(section, "snd_reload", "sndReload", true, m_eSoundReload);
    }
    result |= result2;

    result2 = process_if_exists_set(section, "snd_reload_grenade", &CInifile::r_string, str, test);
    if (result2 && !test)
    {
        m_sounds.LoadSound(section, "snd_reload_grenade", "sndReloadG", true, m_eSoundReload);
    }
    result |= result2;

    result2 = process_if_exists_set(section, "snd_reload_empty", &CInifile::r_string, str, test);
    if (result2 && !test)
    {
        m_sounds.LoadSound(section, "snd_reload_empty", "sndReloadEmpty", true, m_eSoundReload);
    }
    result |= result2;

    result2 = process_if_exists_set(section, "snd_reload_misfire", &CInifile::r_string, str, test);
    if (result2 && !test)
    {
        m_sounds.LoadSound(section, "snd_reload_misfire", "sndReloadMisfire", true, m_eSoundReload);
    }
    result |= result2;

    result2 = process_if_exists_set(section, "snd_firemode", &CInifile::r_string, str, test);
    if (result2 && !test)
    {
        m_sounds.LoadSound(section, "snd_firemode", "sndFireMode", false, m_eSoundEmptyClick);
    }
    result |= result2;

    // snd_shoot1     = weapons\ak74u_shot_1 ??
    // snd_shoot2     = weapons\ak74u_shot_2 ??
    // snd_shoot3     = weapons\ak74u_shot_3 ??

    if (m_eSilencerStatus == ALife::eAddonAttachable || m_eSilencerStatus == ALife::eAddonPermanent)
    {
        result |= process_if_exists_set(section, "silencer_flame_particles", &CInifile::r_string, m_sSilencerFlameParticles, test);
        result |= process_if_exists_set(section, "silencer_smoke_particles", &CInifile::r_string, m_sSilencerSmokeParticles, test);

        result2 = process_if_exists_set(section, "snd_silncer_shot", &CInifile::r_string, str, test);
        if (result2 && !test)
        {
            m_layered_sounds.LoadSound(section, "snd_silncer_shot", "sndSilencerShot", false, m_eSoundShot);
        }
        result |= result2;
    }

    // fov for zoom mode
    result |= process_if_exists(section, "ironsight_zoom_factor", &CInifile::r_float, m_zoom_params.m_fIronSightZoomFactor, test);

    if (IsScopeAttached())
    {
        // if ( m_eScopeStatus == ALife::eAddonAttachable )
        {
            result |= process_if_exists(section, "scope_zoom_factor", &CInifile::r_float, m_zoom_params.m_fScopeZoomFactor, test);
        }
    }
    else
    {
        if (IsZoomEnabled())
        {
            result |= process_if_exists(section, "scope_zoom_factor", &CInifile::r_float, m_zoom_params.m_fIronSightZoomFactor, test);
        }
    }

    return result;
}
// текущая дисперсия (в радианах) оружия с учетом используемого патрона и недисперсионных пуль
float CWeaponMagazined::GetFireDispersion(float cartridge_k, bool for_crosshair)
{
    float fire_disp = GetBaseDispersion(cartridge_k);
    if (for_crosshair || !m_iBaseDispersionedBulletsCount || !m_iShotNum || m_iShotNum > m_iBaseDispersionedBulletsCount)
    {
        fire_disp = inherited::GetFireDispersion(cartridge_k);
    }
    return fire_disp;
}
void CWeaponMagazined::FireBullet(const Fvector& pos, const Fvector& shot_dir, float fire_disp, const CCartridge& cartridge, u16 parent_id, u16 weapon_id, bool send_hit)
{
    if (m_iBaseDispersionedBulletsCount)
    {
        if (m_iShotNum <= 1)
        {
            m_fOldBulletSpeed = GetBulletSpeed();
            SetBulletSpeed(m_fBaseDispersionedBulletsSpeed);
        }
        else if (m_iShotNum > m_iBaseDispersionedBulletsCount)
        {
            SetBulletSpeed(m_fOldBulletSpeed);
        }
    }
    inherited::FireBullet(pos, shot_dir, fire_disp, cartridge, parent_id, weapon_id, send_hit);
}

bool CWeaponMagazined::HaveCartridgeInInventory(u8 cnt, u8 ammo_type)
{
    if (unlimited_ammo())
        return true;

    if (!m_pInventory)
        return false;

    if (ammo_type != undefined_ammo_type)
        return GetAmmoCount(ammo_type) >= cnt;

    u32 ac = GetAmmoCount(m_ammoType);
    if (ac < cnt)
    {
        for (u8 i = 0; i < u8(m_ammoTypes.size()); ++i)
        {
            if (m_ammoType == i)
                continue;

            ac += GetAmmoCount(i);
            if (ac >= cnt)
            {
                m_ammoType = i;
                break;
            }
        }
    }

    return ac >= cnt;
}

u8 CWeaponMagazined::GetAvailableCartridgesToLoad(bool full_reload, u8 ammo_type)
{
    if (full_reload)
    {
        if (HaveCartridgeInInventory(iMagazineSize, ammo_type))
            return iMagazineSize;

        for (u8 try_load = (iMagazineSize - 1); try_load > 0; try_load--)
        {
            if (HaveCartridgeInInventory(try_load, ammo_type))
                return try_load;
        }

        return 0;
    }
    else
    {
        u8 needed = iMagazineSize - iAmmoElapsed;

        if (HaveCartridgeInInventory(needed, ammo_type))
            return needed;

        for (u8 try_load = needed - 1; try_load > 0; try_load--)
        {
            if (HaveCartridgeInInventory(try_load, ammo_type))
                return try_load;
        }

        return 0;
    }
}
