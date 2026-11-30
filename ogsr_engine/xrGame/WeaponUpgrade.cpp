#include "stdafx.h"
#include "Weapon.h"

static bool process_if_exists_deg2rad(LPCSTR section, LPCSTR name, float& value, bool test)
{
    if (!pSettings->line_exist(section, name))
    {
        return false;
    }
    LPCSTR str = pSettings->r_string(section, name);
    if (!str || !xr_strlen(str))
    {
        return false;
    }

    if (!test)
    {
        value += deg2rad(pSettings->r_float(section, name));
    }
    return true;
}

bool CWeapon::install_upgrade_impl(LPCSTR section, bool test)
{
    // inherited::install_upgrade( section );
    bool result = CInventoryItemObject::install_upgrade_impl(section, test);

    result |= install_upgrade_ammo_class(section, test);
    result |= install_upgrade_disp(section, test);
    result |= install_upgrade_hit(section, test);
    result |= install_upgrade_addon(section, test);

    return result;
}

bool CWeapon::install_upgrade_ammo_class(LPCSTR section, bool test)
{
    LPCSTR str;

    bool result = process_if_exists(section, "ammo_mag_size", &CInifile::r_s32, iMagazineSize, test);

    //	ammo_class = ammo_5.45x39_fmj, ammo_5.45x39_ap  // name of the ltx-section of used ammo
    bool result2 = process_if_exists_set(section, "ammo_class", &CInifile::r_string, str, test);
    if (result2 && !test)
    {
        m_ammoTypes.clear();
        string128 ammoItem;
        int count = _GetItemCount(str);
        for (int i = 0; i < count; ++i)
        {
            _GetItem(str, i, ammoItem);
            m_ammoTypes.push_back(ammoItem);
        }
        m_ammoType = 0;
    }
    result |= result2;

    return result;
}

bool CWeapon::install_upgrade_disp(LPCSTR section, bool test)
{
    bool result = process_if_exists(section, "fire_dispersion_condition_factor", &CInifile::r_float, fireDispersionConditionFactor, test);
    result |= process_if_exists(section, "fire_distance", &CInifile::r_float, fireDistance, test);

    u8 rm = (cam_recoil.ReturnMode) ? 1 : 0;
    result |= process_if_exists_set(section, "cam_return", &CInifile::r_u8, rm, test);
    cam_recoil.ReturnMode = (rm == 1);

    rm = (cam_recoil.StopReturn) ? 1 : 0;
    result |= process_if_exists_set(section, "cam_return_stop", &CInifile::r_u8, rm, test);
    cam_recoil.StopReturn = (rm == 1);

    result |= process_if_exists_deg2rad(section, "fire_dispersion_base", fireDispersionBase, test);

    result |= process_if_exists_deg2rad(section, "cam_relax_speed", cam_recoil.RelaxSpeed, test);
    result |= process_if_exists_deg2rad(section, "cam_relax_speed_ai", cam_recoil.RelaxSpeed_AI, test);
    result |= process_if_exists_deg2rad(section, "cam_dispersion", cam_recoil.Dispersion, test);
    result |= process_if_exists_deg2rad(section, "cam_dispersion_inc", cam_recoil.DispersionInc, test);

    result |= process_if_exists(section, "cam_dispersion_frac", &CInifile::r_float, cam_recoil.DispersionFrac, test);

    result |= process_if_exists_deg2rad(section, "cam_max_angle", cam_recoil.MaxAngleVert, test);
    result |= process_if_exists_deg2rad(section, "cam_max_angle_horz", cam_recoil.MaxAngleHorz, test);
    result |= process_if_exists_deg2rad(section, "cam_step_angle_horz", cam_recoil.StepAngleHorz, test);

    VERIFY(!fis_zero(cam_recoil.RelaxSpeed));
    VERIFY(!fis_zero(cam_recoil.RelaxSpeed_AI));
    VERIFY(!fis_zero(cam_recoil.MaxAngleVert));
    VERIFY(!fis_zero(cam_recoil.MaxAngleHorz));

    result |= process_if_exists_deg2rad(section, "zoom_cam_relax_speed", zoom_cam_recoil.RelaxSpeed, test); // zoom_ ...
    result |= process_if_exists_deg2rad(section, "zoom_cam_relax_speed_ai", zoom_cam_recoil.RelaxSpeed_AI, test);
    result |= process_if_exists_deg2rad(section, "zoom_cam_dispersion", zoom_cam_recoil.Dispersion, test);
    result |= process_if_exists_deg2rad(section, "zoom_cam_dispersion_inc", zoom_cam_recoil.DispersionInc, test);

    result |= process_if_exists(section, "zoom_cam_dispersion_frac", &CInifile::r_float, zoom_cam_recoil.DispersionFrac, test);

    result |= process_if_exists_deg2rad(section, "zoom_cam_max_angle", zoom_cam_recoil.MaxAngleVert, test);
    result |= process_if_exists_deg2rad(section, "zoom_cam_max_angle_horz", zoom_cam_recoil.MaxAngleHorz, test);
    result |= process_if_exists_deg2rad(section, "zoom_cam_step_angle_horz", zoom_cam_recoil.StepAngleHorz, test);

    VERIFY(!fis_zero(zoom_cam_recoil.RelaxSpeed));
    VERIFY(!fis_zero(zoom_cam_recoil.RelaxSpeed_AI));
    VERIFY(!fis_zero(zoom_cam_recoil.MaxAngleVert));
    VERIFY(!fis_zero(zoom_cam_recoil.MaxAngleHorz));

    result |= process_if_exists(section, "PDM_disp_base", &CInifile::r_float, m_pdm.m_fPDM_disp_base, test);
    result |= process_if_exists(section, "PDM_disp_vel_factor", &CInifile::r_float, m_pdm.m_fPDM_disp_vel_factor, test);
    result |= process_if_exists(section, "PDM_disp_accel_factor", &CInifile::r_float, m_pdm.m_fPDM_disp_accel_factor, test);
    result |= process_if_exists(section, "PDM_disp_crouch", &CInifile::r_float, m_pdm.m_fPDM_disp_crouch, test);
    result |= process_if_exists(section, "PDM_disp_crouch_no_acc", &CInifile::r_float, m_pdm.m_fPDM_disp_crouch_no_acc, test);

    result |= process_if_exists(section, "condition_shot_dec", &CInifile::r_float, conditionDecreasePerShot, test);
    result |= process_if_exists(section, "condition_queue_shot_dec", &CInifile::r_float, conditionDecreasePerQueueShot, test);
    result |= process_if_exists(section, "misfire_start_condition", &CInifile::r_float, misfireStartCondition, test);
    result |= process_if_exists(section, "misfire_end_condition", &CInifile::r_float, misfireEndCondition, test);
    result |= process_if_exists(section, "misfire_start_prob", &CInifile::r_float, misfireStartProbability, test);
    result |= process_if_exists(section, "misfire_end_prob", &CInifile::r_float, misfireEndProbability, test);

    BOOL value = m_zoom_params.m_bZoomEnabled;
    bool result2 = process_if_exists_set(section, "zoom_enabled", &CInifile::r_bool, value, test);
    if (result2 && !test)
    {
        m_zoom_params.m_bZoomEnabled = !!value;
    }
    result |= result2;

    return result;
}

bool CWeapon::install_upgrade_hit(LPCSTR section, bool test)
{
    bool result = false;

    shared_str s_sHitPower;
    bool result2 = process_if_exists_set(section, "hit_power", &CInifile::r_string_wb, s_sHitPower, test);
    if (result2 && !test)
    {
        string32 buffer;
        fvHitPower[egdMaster] = (float)atof(_GetItem(*s_sHitPower, 0, buffer));
        fvHitPower[egdNovice] = fvHitPower[egdStalker] = fvHitPower[egdVeteran] = fvHitPower[egdMaster];

        int num_game_diff_param = _GetItemCount(*s_sHitPower);
        if (num_game_diff_param > 1)
        {
            fvHitPower[egdVeteran] = (float)atof(_GetItem(*s_sHitPower, 1, buffer));
        }
        if (num_game_diff_param > 2)
        {
            fvHitPower[egdStalker] = (float)atof(_GetItem(*s_sHitPower, 2, buffer));
        }
        if (num_game_diff_param > 3)
        {
            fvHitPower[egdNovice] = (float)atof(_GetItem(*s_sHitPower, 3, buffer));
        }
    }
    result |= result2;

    shared_str s_sHitPowerCritical;
    result2 = process_if_exists_set(section, "hit_power_critical", &CInifile::r_string_wb, s_sHitPower, test);
    if (result2 && !test)
    {
        string32 buffer;
        fvHitPowerCritical[egdMaster] = (float)atof(_GetItem(*s_sHitPowerCritical, 0, buffer));
        fvHitPowerCritical[egdNovice] = fvHitPowerCritical[egdStalker] = fvHitPowerCritical[egdVeteran] = fvHitPowerCritical[egdMaster];

        int num_game_diff_param = _GetItemCount(*s_sHitPowerCritical);
        if (num_game_diff_param > 1)
        {
            fvHitPowerCritical[egdVeteran] = (float)atof(_GetItem(*s_sHitPowerCritical, 1, buffer));
        }
        if (num_game_diff_param > 2)
        {
            fvHitPowerCritical[egdStalker] = (float)atof(_GetItem(*s_sHitPowerCritical, 2, buffer));
        }
        if (num_game_diff_param > 3)
        {
            fvHitPowerCritical[egdNovice] = (float)atof(_GetItem(*s_sHitPowerCritical, 3, buffer));
        }
    }
    result |= result2;

    result |= process_if_exists(section, "hit_impulse", &CInifile::r_float, fHitImpulse, test);
    result |= process_if_exists(section, "bullet_speed", &CInifile::r_float, m_fStartBulletSpeed, test);

    /*
    silencer_hit_power           = 0.55, 0.55, 0.55, 0.55
    silencer_hit_impulse         = 120
    silencer_fire_distance       = 600
    silencer_bullet_speed        = 310
    */

    result |= process_if_exists_set(section, "use_aim_bullet", &CInifile::r_bool, m_bUseAimBullet, test);
    if (m_bUseAimBullet) // first super bullet
    {
        result |= process_if_exists(section, "time_to_aim", &CInifile::r_float, m_fTimeToAim, test);
    }

    //	LPCSTR weapon_section = cNameSect().c_str();
    float rpm = 60.0f / fOneShotTime; // pSettings->r_float( weapon_section, "rpm" ); // fOneShotTime * 60.0f;
    result2 = process_if_exists(section, "rpm", &CInifile::r_float, rpm, test);
    if (result2 && !test)
    {
        VERIFY(rpm > 0.0f);
        fOneShotTime = 60.0f / rpm;
    }
    result |= result2;

    return result;
}

bool CWeapon::install_upgrade_addon(LPCSTR section, bool test)
{
    bool result = false;
    // LPCSTR weapon_section = cNameSect().c_str();

    static auto read_blocked_by = [&](BlockedByAddonsSet& set, LPCSTR read_sect, LPCSTR read_line) {
        if (LPCSTR s = READ_IF_EXISTS(pSettings, r_string, read_sect, read_line, nullptr); s && strlen(s))
        {
            string128 blocked_by_item;
            const int blocked_count = _GetItemCount(s);
            for (int j = 0; j < blocked_count; ++j)
            {
                _GetItem(s, j, blocked_by_item);
                set.insert(blocked_by_item);
            }
        }
    };

    // 0 - no addon // 1 - permanent // 2 - attachable
    int temp_int = (int)m_eScopeStatus;
    bool result2 = process_if_exists_set(section, "scope_status", &CInifile::r_s32, temp_int, test);
    if (result2 && !test)
    {
        m_eScopeStatus = (ALife::EWeaponAddonStatus)temp_int;
        if (ScopeAttachable() || m_eScopeStatus == ALife::eAddonPermanent)
        {
            result |= process_if_exists(section, "holder_range_modifier", &CInifile::r_float, m_addon_holder_range_modifier, test);
            result |= process_if_exists(section, "holder_fov_modifier", &CInifile::r_float, m_addon_holder_fov_modifier, test);

            if (ScopeAttachable() && pSettings->line_exist(section, "scopes_sect"))
            {
                LPCSTR str = pSettings->r_string(section, "scopes_sect");
                string128 scope_item;
                const int count = _GetItemCount(str);
                for (int i = 0; i < count; ++i)
                {
                    _GetItem(str, i, scope_item);
                    // a scope the weapon already lists (S2WP weapons list the upgrade's scopes from the start): no second entry
                    if (std::find(m_scopes.begin(), m_scopes.end(), shared_str{scope_item}) != m_scopes.end())
                        continue;
                    m_scopes.push_back(scope_item);

                    LPCSTR scope_name = pSettings->r_string(scope_item, "scope_name");
                    AttachableParams& scope = m_sScopeParams[scope_name];
                    scope.x = READ_IF_EXISTS(pSettings, r_s32, scope_item, "scope_x", 0);
                    scope.y = READ_IF_EXISTS(pSettings, r_s32, scope_item, "scope_y", 0);
                    read_blocked_by(scope.blocked_by_addons, scope_item, "scope_blocked_by_addons");
                }
            }
            else if (pSettings->line_exist(section, "scope_name"))
            {
                LPCSTR scope_name = pSettings->r_string(section, "scope_name");
                AttachableParams& scope = m_sScopeParams[scope_name];
                scope.x = READ_IF_EXISTS(pSettings, r_s32, section, "scope_x", 0);
                scope.y = READ_IF_EXISTS(pSettings, r_s32, section, "scope_y", 0);
                read_blocked_by(scope.blocked_by_addons, scope_name, "scope_blocked_by_addons");
                // vanilla upgrade (scope_name in the upgrade section): only when no listed scope takes that item already, else the
                // upgrade's entry (no model, no mount) would shadow the weapon's own one in Attach
                const bool listed = std::any_of(m_scopes.begin(), m_scopes.end(), [&](const shared_str& s) { return !xr_strcmp(pSettings->r_string(s, "scope_name"), scope_name); });
                if (!listed)
                    m_scopes.push_back(section);
                InitAddons();
            }
        }
    }
    result |= process_if_exists_set(section, "scope_dynamic_zoom", &CInifile::r_bool, m_zoom_params.m_bUseDynamicZoom, test);
    result |= process_if_exists_set(section, "scope_nightvision", &CInifile::r_string_wb, m_zoom_params.m_sUseZoomPostprocess, test);
    result |= process_if_exists_set(section, "scope_alive_detector", &CInifile::r_string_wb, m_zoom_params.m_sUseBinocularVision, test);

    result |= result2;

    temp_int = (int)m_eSilencerStatus;
    result2 = process_if_exists_set(section, "silencer_status", &CInifile::r_s32, temp_int, test);
    if (result2 && !test)
    {
        m_eSilencerStatus = (ALife::EWeaponAddonStatus)temp_int;
        if (SilencerAttachable() || m_eSilencerStatus == ALife::eAddonPermanent)
        {
            m_sSilencerName = pSettings->r_string(section, "silencer_name");
            m_iSilencerX = pSettings->r_s32(section, "silencer_x");
            m_iSilencerY = pSettings->r_s32(section, "silencer_y");
            read_blocked_by(silencer_blocked_by_addons, section, "silencer_blocked_by_addons");
            if (m_eSilencerStatus == ALife::eAddonPermanent)
                InitAddons();
        }
    }
    result |= result2;

    temp_int = (int)m_eGrenadeLauncherStatus;
    result2 = process_if_exists_set(section, "grenade_launcher_status", &CInifile::r_s32, temp_int, test);
    if (result2 && !test)
    {
        m_eGrenadeLauncherStatus = (ALife::EWeaponAddonStatus)temp_int;
        if (GrenadeLauncherAttachable() || m_eGrenadeLauncherStatus == ALife::eAddonPermanent)
        {
            m_sGrenadeLauncherName = pSettings->r_string(section, "grenade_launcher_name");
            m_iGrenadeLauncherX = pSettings->r_s32(section, "grenade_launcher_x");
            m_iGrenadeLauncherY = pSettings->r_s32(section, "grenade_launcher_y");
            read_blocked_by(grenade_launcher_blocked_by_addons, section, "grenade_launcher_blocked_by_addons");
            if (m_eGrenadeLauncherStatus == ALife::eAddonPermanent)
                InitAddons();
        }
    }
    result |= result2;

    return result;
}