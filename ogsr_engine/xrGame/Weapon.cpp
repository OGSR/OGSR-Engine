#include "StdAfx.h"
#include "Weapon.h"
#include "ParticlesObject.h"
#include "entity_alive.h"
#include "inventory_item_impl.h"
#include "Inventory.h"
#include "xrserver_objects_alife_items.h"
#include "Actor.h"
#include "ActorEffector.h"
#include "Level.h"
#include "xr_level_controller.h"
#include "game_cl_base.h"
//#include "../Include/xrRender/Kinematics.h"
#include "ai_object_location.h"
#include "../xrPhysics/MathUtils.h"
#include "object_broker.h"
#include "player_hud.h"
#include "GamePersistent.h"
#include "EffectorFall.h"
#include "debug_renderer.h"
#include "static_cast_checked.hpp"
#include "clsid_game.h"
#include "WeaponBinocularsVision.h"
#include "ui/UIWindow.h"
#include "ui/UIXmlInit.h"
#include "Torch.h"

constexpr auto WEAPON_REMOVE_TIME = 60000;
constexpr auto ROTATION_TIME = 0.25f;

BOOL b_toggle_weapon_aim = FALSE;

static class CUIWpnScopeXmlManager : public pureUIReset, public pureAppEnd
{
    CUIXml m_xml;
    bool m_loaded{};

    void Load() { m_loaded = m_xml.Load(CONFIG_PATH, UI_PATH, "scopes.xml"); }

    void Clear()
    {
        m_xml.ClearInternal();
        m_loaded = false;
    }

public:
    void Init()
    {
        if (m_loaded)
            return;

        Load();
        Device.seqUIReset.Add(this);
    }

    void OnAppEnd() override
    {
        Clear();
        Device.seqUIReset.Remove(this);
    }

    void OnUIReset() override
    {
        Clear();
        if (g_pGameLevel)
            Load();
    }

    CUIXml& operator*() { return m_xml; }
} pWpnScopeXml;

CWeapon::CWeapon()
{
    SetState(eHidden);
    SetNextState(eHidden);
    m_sub_state = eSubstateReloadBegin;
    m_bTriStateReload = false;
    SetDefaults();

    m_Offset.identity();
    m_StrapOffset.identity();

    m_iAmmoCurrentTotal = 0;
    m_BriefInfo_CalcFrame = 0;

    iAmmoElapsed = -1;
    iMagazineSize = -1;
    m_ammoType = 0;

    eHandDependence = hdNone;

    m_zoom_params.m_fCurrentZoomFactor = g_fov;
    m_zoom_params.m_pVision = NULL;
    m_zoom_params.m_pNight_vision = NULL;

    m_pCurrentAmmo = NULL;

    m_pFlameParticles2 = NULL;
    m_sFlameParticles2 = NULL;

    m_fCurrentCartirdgeDisp = 1.f;

    m_strap_bone0 = 0;
    m_strap_bone1 = 0;
    m_StrapOffset.identity();
    m_strapped_mode = false;
    m_can_be_strapped = false;
    m_ef_main_weapon_type = u32(-1);
    m_ef_weapon_type = u32(-1);
    m_UIScope = nullptr;
    m_set_next_ammoType_on_reload = undefined_ammo_type;
    m_crosshair_inertion = 0.f;
    m_activation_speed_is_overriden = false;
    m_cur_scope = 0;
    m_bRememberActorNVisnStatus = false;
}

CWeapon::~CWeapon()
{
    xr_delete(m_UIScope);
    delete_data(m_scopes);
}

void CWeapon::Hit(SHit* pHDS) { inherited::Hit(pHDS); }

void CWeapon::UpdateXForm()
{
    if (Device.dwFrame == dwXF_Frame)
        return;

    dwXF_Frame = Device.dwFrame;

    if (!H_Parent())
        return;

    // Get access to entity and its visual
    CEntityAlive* E = smart_cast<CEntityAlive*>(H_Parent());

    if (!E)
        return;

    const CInventoryOwner* parent = smart_cast<const CInventoryOwner*>(E);
    if (!parent || parent && parent->use_simplified_visual())
        return;

    if (parent->attached(this))
        return;

    IKinematics* V = smart_cast<IKinematics*>(E->Visual());
    VERIFY(V);

    // Get matrices
    int boneL{BI_NONE}, boneR{BI_NONE}, boneR2{BI_NONE};

    E->g_WeaponBones(boneL, boneR, boneR2);

    if ((HandDependence() == hd1Hand) || (GetState() == eReload) || (!E->g_Alive()))
        boneL = boneR2;

    // KRodin: видимо такое случается иногда у некоторых визуалов нпс. Например если создать нпс с визуалом монстра наверно.
    if (boneL == BI_NONE || boneR == BI_NONE)
        return;

    if (auto pActor = smart_cast<CActor*>(H_Parent()); pActor && pActor->cam_Active() != pActor->cam_FirstEye())
    {
        // https://www.gameru.net/forum/index.php?s=&showtopic=23443&view=findpost&p=1677678
        V->CalculateBones_Invalidate();
        V->CalculateBones(true);
    }
    else
    {
        V->CalculateBones();
    }

    const Fmatrix& mL = V->LL_GetTransform(u16(boneL));
    const Fmatrix& mR = V->LL_GetTransform(u16(boneR));
    // Calculate
    Fmatrix mRes;
    Fvector R, D, N;
    D.sub(mL.c, mR.c);

    if (fis_zero(D.magnitude()))
    {
        mRes.set(E->XFORM());
        mRes.c.set(mR.c);
    }
    else
    {
        D.normalize();
        R.crossproduct(mR.j, D);

        N.crossproduct(D, R);
        N.normalize();

        mRes.set(R, N, D, mR.c);
        mRes.mulA_43(E->XFORM());
    }

    UpdatePosition(mRes);

    if (!GetHUDmode())
        UpdateAddonsTransform();
}

void CWeapon::UpdateFireDependencies_internal()
{
    if (skip_updated_frame == Device.dwFrame || Device.dwFrame != dwFP_Frame)
    {
        dwFP_Frame = Device.dwFrame;

        UpdateXForm();

        if (GetHUDmode())
        {
            HudItemData()->setup_firedeps(m_current_firedeps);
            VERIFY(_valid(m_current_firedeps.m_FireParticlesXForm));
        }
        else
        {
            // 3rd person or no parent
            Fmatrix& parent = XFORM();
            Fvector& fp = vLoadedFirePoint;
            Fvector& fp2 = vLoadedFirePoint2;
            Fvector& sp = vLoadedShellPoint;

            parent.transform_tiny(m_current_firedeps.vLastFP, fp);
            parent.transform_tiny(m_current_firedeps.vLastFP2, fp2);
            parent.transform_tiny(m_current_firedeps.vLastSP, sp);
            parent.transform_tiny(m_current_firedeps.vLastShootPoint, fp);

            m_current_firedeps.vLastFD.set(0.f, 0.f, 1.f);
            parent.transform_dir(m_current_firedeps.vLastFD);

            m_current_firedeps.m_FireParticlesXForm.set(parent);
            VERIFY(_valid(m_current_firedeps.m_FireParticlesXForm));
        }
    }
}

void CWeapon::ForceUpdateFireParticles()
{
    if (!GetHUDmode())
    { // update particlesXFORM real bullet direction

        if (!H_Parent())
            return;

        Fvector p, d;
        smart_cast<CEntity*>(H_Parent())->g_fireParams(this, p, d);

        Fmatrix _pxf;
        _pxf.k = d;
        _pxf.i.crossproduct(Fvector().set(0.0f, 1.0f, 0.0f), _pxf.k);
        _pxf.j.crossproduct(_pxf.k, _pxf.i);
        _pxf.c = XFORM().c;

        m_current_firedeps.m_FireParticlesXForm.set(_pxf);
    }
}

constexpr const char* wpn_scope_def_bone = "wpn_scope";
constexpr const char* wpn_silencer_def_bone = "wpn_silencer";
constexpr const char* wpn_launcher_def_bone_shoc = "wpn_launcher";
constexpr const char* wpn_launcher_def_bone_cop = "wpn_grenade_launcher";

static bool ReadBones(xr_vector<shared_str>& bones, LPCSTR section, LPCSTR line)
{
    if (pSettings->line_exist(section, line))
    {
        LPCSTR S = pSettings->r_string(section, line);
        if (S && strlen(S))
        {
            const int count = _GetItemCount(S);
            string128 bone{};
            for (int it = 0; it < count; ++it)
            {
                _GetItem(S, it, bone);
                bones.push_back(bone);
            }
            return true;
        }
    }

    return false;
}

void CWeapon::Load(LPCSTR section)
{
    inherited::Load(section);
    CShootingObject::Load(section);

    m_flags.set(FUsingCondition, READ_IF_EXISTS(pSettings, r_bool, section, "use_condition", true));

    if (pSettings->line_exist(section, "flame_particles_2"))
        m_sFlameParticles2 = pSettings->r_string(section, "flame_particles_2");

    // load ammo classes
    m_ammoTypes.clear();
    LPCSTR S = pSettings->r_string(section, "ammo_class");
    if (S && S[0])
    {
        string128 _ammoItem;
        int count = _GetItemCount(S);
        for (int it = 0; it < count; ++it)
        {
            _GetItem(S, it, _ammoItem);
            m_ammoTypes.push_back(_ammoItem);
        }
    }

    iAmmoElapsed = pSettings->r_s32(section, "ammo_elapsed");
    iMagazineSize = pSettings->r_s32(section, "ammo_mag_size");

    ////////////////////////////////////////////////////
    // дисперсия стрельбы

    // подбрасывание камеры во время отдачи
    u8 rm = READ_IF_EXISTS(pSettings, r_u8, section, "cam_return", 1);
    cam_recoil.ReturnMode = (rm == 1);

    rm = READ_IF_EXISTS(pSettings, r_u8, section, "cam_return_stop", 0);
    cam_recoil.StopReturn = (rm == 1);

    float temp_f = 0.0f;
    temp_f = pSettings->r_float(section, "cam_relax_speed");
    cam_recoil.RelaxSpeed = _abs(deg2rad(temp_f));
    VERIFY(!fis_zero(cam_recoil.RelaxSpeed));
    if (fis_zero(cam_recoil.RelaxSpeed))
    {
        cam_recoil.RelaxSpeed = EPS_L;
    }

    cam_recoil.RelaxSpeed_AI = cam_recoil.RelaxSpeed;
    if (pSettings->line_exist(section, "cam_relax_speed_ai"))
    {
        temp_f = pSettings->r_float(section, "cam_relax_speed_ai");
        cam_recoil.RelaxSpeed_AI = _abs(deg2rad(temp_f));
        VERIFY(!fis_zero(cam_recoil.RelaxSpeed_AI));
        if (fis_zero(cam_recoil.RelaxSpeed_AI))
        {
            cam_recoil.RelaxSpeed_AI = EPS_L;
        }
    }
    temp_f = pSettings->r_float(section, "cam_max_angle");
    cam_recoil.MaxAngleVert = _abs(deg2rad(temp_f));
    VERIFY(!fis_zero(cam_recoil.MaxAngleVert));
    if (fis_zero(cam_recoil.MaxAngleVert))
    {
        cam_recoil.MaxAngleVert = EPS;
    }

    temp_f = pSettings->r_float(section, "cam_max_angle_horz");
    cam_recoil.MaxAngleHorz = _abs(deg2rad(temp_f));
    VERIFY(!fis_zero(cam_recoil.MaxAngleHorz));
    if (fis_zero(cam_recoil.MaxAngleHorz))
    {
        cam_recoil.MaxAngleHorz = EPS;
    }

    temp_f = pSettings->r_float(section, "cam_step_angle_horz");
    cam_recoil.StepAngleHorz = deg2rad(temp_f);

    cam_recoil.DispersionFrac = _abs(READ_IF_EXISTS(pSettings, r_float, section, "cam_dispersion_frac", 0.7f));

    // подбрасывание камеры во время отдачи в режиме zoom ==> ironsight or scope
    // zoom_cam_recoil.Clone( cam_recoil ); ==== нельзя !!!!!!!!!!
    zoom_cam_recoil.RelaxSpeed = cam_recoil.RelaxSpeed;
    zoom_cam_recoil.RelaxSpeed_AI = cam_recoil.RelaxSpeed_AI;
    zoom_cam_recoil.DispersionFrac = cam_recoil.DispersionFrac;
    zoom_cam_recoil.MaxAngleVert = cam_recoil.MaxAngleVert;
    zoom_cam_recoil.MaxAngleHorz = cam_recoil.MaxAngleHorz;
    zoom_cam_recoil.StepAngleHorz = cam_recoil.StepAngleHorz;

    zoom_cam_recoil.ReturnMode = cam_recoil.ReturnMode;
    zoom_cam_recoil.StopReturn = cam_recoil.StopReturn;

    if (pSettings->line_exist(section, "zoom_cam_relax_speed"))
    {
        zoom_cam_recoil.RelaxSpeed = _abs(deg2rad(pSettings->r_float(section, "zoom_cam_relax_speed")));
        VERIFY(!fis_zero(zoom_cam_recoil.RelaxSpeed));
        if (fis_zero(zoom_cam_recoil.RelaxSpeed))
        {
            zoom_cam_recoil.RelaxSpeed = EPS_L;
        }
    }
    if (pSettings->line_exist(section, "zoom_cam_relax_speed_ai"))
    {
        zoom_cam_recoil.RelaxSpeed_AI = _abs(deg2rad(pSettings->r_float(section, "zoom_cam_relax_speed_ai")));
        VERIFY(!fis_zero(zoom_cam_recoil.RelaxSpeed_AI));
        if (fis_zero(zoom_cam_recoil.RelaxSpeed_AI))
        {
            zoom_cam_recoil.RelaxSpeed_AI = EPS_L;
        }
    }
    if (pSettings->line_exist(section, "zoom_cam_max_angle"))
    {
        zoom_cam_recoil.MaxAngleVert = _abs(deg2rad(pSettings->r_float(section, "zoom_cam_max_angle")));
        VERIFY(!fis_zero(zoom_cam_recoil.MaxAngleVert));
        if (fis_zero(zoom_cam_recoil.MaxAngleVert))
        {
            zoom_cam_recoil.MaxAngleVert = EPS;
        }
    }
    if (pSettings->line_exist(section, "zoom_cam_max_angle_horz"))
    {
        zoom_cam_recoil.MaxAngleHorz = _abs(deg2rad(pSettings->r_float(section, "zoom_cam_max_angle_horz")));
        VERIFY(!fis_zero(zoom_cam_recoil.MaxAngleHorz));
        if (fis_zero(zoom_cam_recoil.MaxAngleHorz))
        {
            zoom_cam_recoil.MaxAngleHorz = EPS;
        }
    }
    if (pSettings->line_exist(section, "zoom_cam_step_angle_horz"))
    {
        zoom_cam_recoil.StepAngleHorz = deg2rad(pSettings->r_float(section, "zoom_cam_step_angle_horz"));
    }
    if (pSettings->line_exist(section, "zoom_cam_dispersion_frac"))
    {
        zoom_cam_recoil.DispersionFrac = _abs(pSettings->r_float(section, "zoom_cam_dispersion_frac"));
    }

    m_pdm.m_fPDM_disp_base = READ_IF_EXISTS(pSettings, r_float, section, "PDM_disp_base", 1.0f);
    m_pdm.m_fPDM_disp_vel_factor = READ_IF_EXISTS(pSettings, r_float, section, "PDM_disp_vel_factor", 1.0f);
    m_pdm.m_fPDM_disp_accel_factor = READ_IF_EXISTS(pSettings, r_float, section, "PDM_disp_accel_factor", 1.0f);
    m_pdm.m_fPDM_disp_crouch = READ_IF_EXISTS(pSettings, r_float, section, "PDM_disp_crouch", 1.0f);
    m_pdm.m_fPDM_disp_crouch_no_acc = READ_IF_EXISTS(pSettings, r_float, section, "PDM_disp_crouch_no_acc", 1.0f);
    m_crosshair_inertion = READ_IF_EXISTS(pSettings, r_float, section, "crosshair_inertion", 5.91f);
    m_first_bullet_controller.load(section);
    fireDispersionConditionFactor = pSettings->r_float(section, "fire_dispersion_condition_factor");

    // modified by Peacemaker [17.10.08]
    //	misfireProbability			  = pSettings->r_float(section,"misfire_probability");
    //	misfireConditionK			  = READ_IF_EXISTS(pSettings, r_float, section, "misfire_condition_k",	1.0f);
    misfireStartCondition = pSettings->r_float(section, "misfire_start_condition");
    misfireEndCondition = READ_IF_EXISTS(pSettings, r_float, section, "misfire_end_condition", 0.f);
    misfireStartProbability = READ_IF_EXISTS(pSettings, r_float, section, "misfire_start_prob", 0.f);
    misfireEndProbability = pSettings->r_float(section, "misfire_end_prob");
    conditionDecreasePerShot = pSettings->r_float(section, "condition_shot_dec");
    conditionDecreasePerQueueShot = READ_IF_EXISTS(pSettings, r_float, section, "condition_queue_shot_dec", conditionDecreasePerShot);

    vLoadedFirePoint = pSettings->r_fvector3(section, "fire_point");

    if (pSettings->line_exist(section, "fire_point2"))
        vLoadedFirePoint2 = pSettings->r_fvector3(section, "fire_point2");
    else
        vLoadedFirePoint2 = vLoadedFirePoint;

    // hands
    eHandDependence = EHandDependence(pSettings->r_s32(section, "hand_dependence"));
    m_bIsSingleHanded = true;
    if (pSettings->line_exist(section, "single_handed"))
        m_bIsSingleHanded = !!pSettings->r_bool(section, "single_handed");
    //
    m_fMinRadius = pSettings->r_float(section, "min_radius");
    m_fMaxRadius = pSettings->r_float(section, "max_radius");

    // информация о возможных апгрейдах и их визуализации в инвентаре
    m_eScopeStatus = (ALife::EWeaponAddonStatus)READ_IF_EXISTS(pSettings, r_s32, section, "scope_status", 0);
    m_eSilencerStatus = (ALife::EWeaponAddonStatus)READ_IF_EXISTS(pSettings, r_s32, section, "silencer_status", 0);
    m_eGrenadeLauncherStatus = (ALife::EWeaponAddonStatus)READ_IF_EXISTS(pSettings, r_s32, section, "grenade_launcher_status", 0);

    m_zoom_params.m_bZoomEnabled = !!pSettings->r_bool(section, "zoom_enabled");
    m_zoom_params.m_bUseScopeZoom = !!READ_IF_EXISTS(pSettings, r_bool, section, "use_scope_zoom", false);
    m_zoom_params.m_bUseScopeGrenadeZoom = !!READ_IF_EXISTS(pSettings, r_bool, section, "use_scope_grenade_zoom", false);
    m_zoom_params.m_bScopeShowIndicators = !!READ_IF_EXISTS(pSettings, r_bool, section, "scope_show_indicators", true);
    m_zoom_params.m_bIgnoreScopeTexture = !!READ_IF_EXISTS(pSettings, r_bool, section, "ignore_scope_texture", false);

    m_fZoomRotateTime = READ_IF_EXISTS(pSettings, r_float, hud_sect, "zoom_rotate_time", 0.25f);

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

    if (ScopeAttachable() && pSettings->line_exist(section, "scopes_sect"))
    {
        LPCSTR str = pSettings->r_string(section, "scopes_sect");
        string128 scope_item;
        const int count = _GetItemCount(str);
        for (int i = 0; i < count; ++i)
        {
            _GetItem(str, i, scope_item);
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
        m_scopes.push_back(section);
    }

    if (SilencerAttachable())
    {
        m_sSilencerName = pSettings->r_string(section, "silencer_name");
        m_iSilencerX = pSettings->r_s32(section, "silencer_x");
        m_iSilencerY = pSettings->r_s32(section, "silencer_y");
        read_blocked_by(silencer_blocked_by_addons, section, "silencer_blocked_by_addons");
    }

    if (GrenadeLauncherAttachable())
    {
        m_sGrenadeLauncherName = pSettings->r_string(section, "grenade_launcher_name");
        m_iGrenadeLauncherX = pSettings->r_s32(section, "grenade_launcher_x");
        m_iGrenadeLauncherY = pSettings->r_s32(section, "grenade_launcher_y");
        read_blocked_by(grenade_launcher_blocked_by_addons, section, "grenade_launcher_blocked_by_addons");
    }

    // Кости мировой модели оружия
    m_sWpn_scope_bone = READ_IF_EXISTS(pSettings, r_string, section, "scope_bone", wpn_scope_def_bone);
    m_sWpn_silencer_bone = READ_IF_EXISTS(pSettings, r_string, section, "silencer_bone", wpn_silencer_def_bone);
    m_sWpn_launcher_bone = READ_IF_EXISTS(pSettings, r_string, section, "launcher_bone", wpn_launcher_def_bone_shoc);

    ReadBones(hidden_bones, section, "hidden_bones");
    ReadBones(shown_bones, section, "shown_bones");

    // All scopes bones
    m_all_scope_bones.clear();
    if (ScopeAttachable() && pSettings->line_exist(section, "scopes_sect"))
    {
        LPCSTR ScopeSect = pSettings->r_string(section, "scopes_sect");
        ReadBones(m_all_scope_bones, ScopeSect, "show_bones");
    }
	
    // Кости худовой модели оружия - если не прописаны, используются имена из конфига мировой модели.
    m_sHud_wpn_scope_bone = READ_IF_EXISTS(pSettings, r_string, hud_sect, "scope_bone", m_sWpn_scope_bone);
    m_sHud_wpn_silencer_bone = READ_IF_EXISTS(pSettings, r_string, hud_sect, "silencer_bone", m_sWpn_silencer_bone);
    m_sHud_wpn_launcher_bone = READ_IF_EXISTS(pSettings, r_string, hud_sect, "launcher_bone", m_sWpn_launcher_bone);

    if (!ReadBones(hud_hidden_bones, hud_sect.c_str(), "hidden_bones"))
        hud_hidden_bones = hidden_bones;

    if (!ReadBones(hud_shown_bones, hud_sect.c_str(), "shown_bones"))
        hud_shown_bones = shown_bones;

    InitAddons();
    if (pSettings->line_exist(section, "weapon_remove_time"))
        m_dwWeaponRemoveTime = pSettings->r_u32(section, "weapon_remove_time");
    else
        m_dwWeaponRemoveTime = WEAPON_REMOVE_TIME;

    if (pSettings->line_exist(section, "auto_spawn_ammo"))
        m_bAutoSpawnAmmo = pSettings->r_bool(section, "auto_spawn_ammo");
    else
        m_bAutoSpawnAmmo = TRUE;

    m_zoom_params.m_bHideCrosshairInZoom = true;

    if (pSettings->line_exist(hud_sect, "zoom_hide_crosshair"))
        m_zoom_params.m_bHideCrosshairInZoom = !!pSettings->r_bool(hud_sect, "zoom_hide_crosshair");

    m_dof_transition_time = READ_IF_EXISTS(pSettings, r_float, section, "dof_transition_time", 0.6f);
    m_dof_params_zoom = READ_IF_EXISTS(pSettings, r_fvector4, section, "dof_zoom_params", (Fvector4{0.f, 0.f, 0.f, 1.6f})); //(Fvector4{0.1, 0.4, 0, 1.6})
    m_dof_params_reload = READ_IF_EXISTS(pSettings, r_fvector4, section, "dof_reload_params", (Fvector4{0.f, 0.f, 1.f, 0.f}));

    m_bZoomInertionAllow = READ_IF_EXISTS(pSettings, r_bool, hud_sect, "allow_zoom_inertion", READ_IF_EXISTS(pSettings, r_bool, "features", "default_allow_zoom_inertion", true));
    m_bScopeZoomInertionAllow = READ_IF_EXISTS(pSettings, r_bool, hud_sect, "allow_scope_zoom_inertion", READ_IF_EXISTS(pSettings, r_bool, "features", "default_allow_scope_zoom_inertion", true));

    m_bHasTracers = !!READ_IF_EXISTS(pSettings, r_bool, section, "tracers", true);
    m_u8TracerColorID = READ_IF_EXISTS(pSettings, r_u8, section, "tracers_color_ID", u8(-1));

    string256 temp;
    for (int i = egdNovice; i < egdCount; ++i)
    {
        xr_strconcat(temp, "hit_probability_", get_token_name(difficulty_type_token, i));
        m_hit_probability[i] = READ_IF_EXISTS(pSettings, r_float, section, temp, 1.f);
    }

    m_zoom_params.m_bUseDynamicZoom = READ_IF_EXISTS(pSettings, r_bool, section, "scope_dynamic_zoom", FALSE);
    m_zoom_params.m_sUseZoomPostprocess = 0;
    m_zoom_params.m_sUseBinocularVision = 0;
}

bool CWeapon::LoadScopeAttachParams(LPCSTR scope_section)
{
    if (READ_IF_EXISTS(pSettings, r_bool, cNameSect(), "scope_attach", false))
    {
        // two key sets (both in the S2WP configs): attach_hud_visual / attach_bone_hud / hud_attach_offset ... and
        // scope_hud_visual / scope_hud_attach_bone / scope_hud_attach_pos ...; each key from the scope section (one scope sits on
        // different weapons differently), else from the weapon section
        const auto find = [&](LPCSTR key, LPCSTR alt) -> std::pair<LPCSTR, LPCSTR> {
            for (LPCSTR sect : {scope_section, cNameSect().c_str()})
            {
                if (!sect)
                    continue;
                if (pSettings->line_exist(sect, key))
                    return {sect, key};
                if (alt && pSettings->line_exist(sect, alt))
                    return {sect, alt};
            }
            return {nullptr, nullptr};
        };
        const auto read_str = [&](LPCSTR key, LPCSTR alt, LPCSTR def) { const auto [s, k] = find(key, alt); return s ? pSettings->r_string(s, k) : def; };
        const auto read_vec = [&](LPCSTR key, LPCSTR alt, const Fvector& def) { const auto [s, k] = find(key, alt); return s ? pSettings->r_fvector3(s, k) : def; };
        const auto read_flt = [&](LPCSTR key, LPCSTR alt, float def) { const auto [s, k] = find(key, alt); return s ? pSettings->r_float(s, k) : def; };

        const bool has_visual = scope_section && (pSettings->line_exist(scope_section, "attach_hud_visual") || pSettings->line_exist(scope_section, "scope_hud_visual"));
        if (has_visual)
        {
            m_scopeHUDAttachVisual = read_str("attach_hud_visual", "scope_hud_visual", nullptr);
            m_scopeAttachVisual = read_str("attach_world_visual", "scope_visual", m_scopeHUDAttachVisual.c_str());

            m_scopeHUDAttachBone = read_str("attach_bone_hud", "scope_hud_attach_bone", wpn_scope_def_bone);
            m_scopeHUDAttachOffset[0] = read_vec("hud_attach_offset", "scope_hud_attach_pos", Fvector{});
            m_scopeHUDAttachOffset[1] = read_vec("hud_attach_rotation", "scope_hud_attach_rot", Fvector{});
            m_scopeHUDAttachScale = read_flt("hud_attach_scale", "scope_hud_attach_scale", 1.f);

            // the world model: its own bone, else the HUD one (a bone it lacks: the root, CalcAddonOffset)
            m_scopeAttachBone = read_str("attach_bone_world", "scope_attach_bone", m_scopeHUDAttachBone.c_str());
            m_scopeAttachOffset[0] = read_vec("world_attach_offset", "scope_attach_pos", m_scopeHUDAttachOffset[0]);
            m_scopeAttachOffset[1] = read_vec("world_attach_rotation", "scope_attach_rot", m_scopeHUDAttachOffset[1]);
            m_scopeAttachScale = read_flt("world_attach_scale", "scope_attach_scale", m_scopeHUDAttachScale);

            return true;
        }
    }

    m_scopeHUDAttachVisual = {};
    m_scopeAttachVisual = {};

    m_scopeHUDAttachBone = {};
    m_scopeAttachBone = {};

    //m_scopeAimAlt = AimAlt;

    //m_scopeSimpleDOF = false;

    m_scopeHUDAttachOffset[0] = m_scopeHUDAttachOffset[1] = Fvector().set(0, 0, 0);
    m_scopeAttachOffset[0] = m_scopeAttachOffset[1] = Fvector().set(0, 0, 0);

    m_scopeHUDAttachScale = 0.f;
    m_scopeAttachScale = 0.f;

    return false;
}

void CWeapon::LoadScope(const shared_str& section)
{
    pWpnScopeXml.Init();
    R_ASSERT(m_UIScope);
    CUIXmlInit::InitWindow(*pWpnScopeXml, section.c_str(), 0, m_UIScope);
}

void CWeapon::LoadFireParams(LPCSTR section)
{
    cam_recoil.Dispersion = deg2rad(pSettings->r_float(section, "cam_dispersion"));
    cam_recoil.DispersionInc = 0.0f;

    if (pSettings->line_exist(section, "cam_dispersion_inc"))
    {
        cam_recoil.DispersionInc = deg2rad(pSettings->r_float(section, "cam_dispersion_inc"));
    }

    zoom_cam_recoil.Dispersion = cam_recoil.Dispersion;
    zoom_cam_recoil.DispersionInc = cam_recoil.DispersionInc;

    if (pSettings->line_exist(section, "zoom_cam_dispersion"))
    {
        zoom_cam_recoil.Dispersion = deg2rad(pSettings->r_float(section, "zoom_cam_dispersion"));
    }
    if (pSettings->line_exist(section, "zoom_cam_dispersion_inc"))
    {
        zoom_cam_recoil.DispersionInc = deg2rad(pSettings->r_float(section, "zoom_cam_dispersion_inc"));
    }

    CShootingObject::LoadFireParams(section);
};

BOOL CWeapon::net_Spawn(CSE_Abstract* DC)
{
    m_fRTZoomFactor = m_zoom_params.m_fScopeZoomFactor;
    BOOL bResult = inherited::net_Spawn(DC);

    auto E = smart_cast<CSE_ALifeItemWeapon*>(DC);

    // iAmmoCurrent					= E->a_current;
    iAmmoElapsed = E->a_elapsed;
    m_flagsAddOnState = E->m_addon_flags.get();
    m_ammoType = E->ammo_type;
    SetState(E->wpn_state);
    SetNextState(E->wpn_state);

    m_DefaultCartridge.Load(m_ammoTypes[m_ammoType].c_str(), m_ammoType);
    if (iAmmoElapsed)
    {
        m_fCurrentCartirdgeDisp = m_DefaultCartridge.param_s.kDisp;
        for (int i = 0; i < iAmmoElapsed; ++i)
            m_magazine.push_back(m_DefaultCartridge);
    }

    InitAddons();
    UpdateAimOffsets();
    UpdateAddonsVisibility();

    m_dwWeaponIndependencyTime = 0;

    VERIFY((u32)iAmmoElapsed == m_magazine.size());
    m_bAmmoWasSpawned = false;

    return bResult;
}

void CWeapon::net_Destroy()
{
    inherited::net_Destroy();

    // удалить объекты партиклов
    StopFlameParticles();
    StopFlameParticles2();
    StopLight();
    Light_Destroy();

    while (m_magazine.size())
        m_magazine.pop_back();
}

BOOL CWeapon::IsUpdating()
{
    bool bIsActiveItem = m_pInventory && m_pInventory->ActiveItem() == this;
    return bIsActiveItem || bWorking; // || IsPending() || getVisible();
}

void CWeapon::net_Export(NET_Packet& P)
{
    inherited::net_Export(P);

    P.w_float_q8(GetCondition(), 0.0f, 1.0f);

    u8 need_upd = IsUpdating() ? 1 : 0;
    P.w_u8(need_upd);
    P.w_u16(u16(iAmmoElapsed));
    P.w_u8(m_flagsAddOnState);
    P.w_u8(m_ammoType);
    P.w_u8((u8)GetState());
    P.w_u8((u8)IsZoomed());
}

void CWeapon::net_Import(NET_Packet& P)
{
    inherited::net_Import(P);

    float _cond;
    P.r_float_q8(_cond, 0.0f, 1.0f);
    SetCondition(_cond);

    u8 flags = 0;
    P.r_u8(flags);

    u16 ammo_elapsed = 0;
    P.r_u16(ammo_elapsed);

    P.r_u8(m_flagsAddOnState);

    u8 ammoType, wstate;
    P.r_u8(ammoType);
    P.r_u8(wstate);

    u8 Zoom;
    P.r_u8(Zoom);

    if (H_Parent() && H_Parent()->Remote())
    {
        if (Zoom)
            OnZoomIn();
        else
            OnZoomOut();
    };
    switch (wstate)
    {
    case eFire:
    case eFire2:
    case eSwitch:
    case eReload: {
    }
    break;
    default: {
        if (ammoType >= m_ammoTypes.size())
            Msg("!! Weapon [%d], State - [%d]", ID(), wstate);
        else
        {
            m_ammoType = ammoType;
            SetAmmoElapsed((ammo_elapsed));
        }
    }
    break;
    }

    VERIFY((u32)iAmmoElapsed == m_magazine.size());

    UpdateAddonsVisibility();
}

void CWeapon::save(NET_Packet& output_packet)
{
    inherited::save(output_packet);
    save_data(iAmmoElapsed, output_packet);
    save_data(m_cur_scope, output_packet);
    save_data(m_flagsAddOnState, output_packet);
    save_data(m_ammoType, output_packet);
    save_data(m_zoom_params.m_bIsZoomModeNow, output_packet);
    save_data(m_bRememberActorNVisnStatus, output_packet);
}

void CWeapon::load(IReader& input_packet)
{
    inherited::load(input_packet);
    load_data(iAmmoElapsed, input_packet);
    load_data(m_cur_scope, input_packet);
    load_data(m_flagsAddOnState, input_packet);
    load_data(m_ammoType, input_packet);
    load_data(m_zoom_params.m_bIsZoomModeNow, input_packet);

    if (m_zoom_params.m_bIsZoomModeNow)
        OnZoomIn();
    else
        OnZoomOut();

    load_data(m_bRememberActorNVisnStatus, input_packet);
    UpdateAddonsVisibility();
}

void CWeapon::OnEvent(NET_Packet& P, u16 type)
{
    switch (type)
    {
    /*case GE_ADDON_CHANGE: {
        P.r_u8(m_flagsAddOnState);
        InitAddons();
        UpdateAddonsVisibility();
    }
    break;*/

    case GE_WPN_STATE_CHANGE: {
        u8 state;
        P.r_u8(state);
        P.r_u8(m_sub_state);
        //			u8 NewAmmoType =
        P.r_u8();
        /*u8 AmmoElapsed =*/ P.r_u8();
        u8 NextAmmo = P.r_u8();
        if (NextAmmo == undefined_ammo_type)
            m_set_next_ammoType_on_reload = undefined_ammo_type;
        else
            m_set_next_ammoType_on_reload = NextAmmo;

        OnStateSwitch(u32(state), GetState());
    }
    break;
    default: {
        inherited::OnEvent(P, type);
    }
    break;
    }
};

void CWeapon::shedule_Update(u32 dT)
{
    // Queue shrink
    //	u32	dwTimeCL		= Level().timeServer()-NET_Latency;
    //	while ((NET.size()>2) && (NET[1].dwTimeStamp<dwTimeCL)) NET.pop_front();

    // Inherited
    inherited::shedule_Update(dT);
}

void CWeapon::OnH_B_Independent(bool just_before_destroy)
{
    RemoveShotEffector();

    inherited::OnH_B_Independent(just_before_destroy);

    FireEnd();
    SetPending(FALSE);
    SwitchState(eHidden);

    m_strapped_mode = false;
    m_zoom_params.m_bIsZoomModeNow = false;
    UpdateXForm();
}

void CWeapon::OnH_A_Independent()
{
    m_dwWeaponIndependencyTime = Level().timeServer();
    inherited::OnH_A_Independent();
    Light_Destroy();
    UpdateAddonsVisibility();
};

void CWeapon::OnH_A_Chield()
{
    inherited::OnH_A_Chield();
    UpdateAddonsVisibility();
};

void CWeapon::OnActiveItem()
{
    //. from Activate
    UpdateAddonsVisibility();
    m_BriefInfo_CalcFrame = 0;

    //. Show
    SwitchState(eShowing);
    //-

    inherited::OnActiveItem();
    // если мы занружаемся и оружие было в руках
    //.	SetState					(eIdle);
    //.	SetNextState				(eIdle);
}

void CWeapon::OnHiddenItem()
{
    m_BriefInfo_CalcFrame = 0;

    SwitchState(eHiding);

    OnZoomOut();
    inherited::OnHiddenItem();

    m_set_next_ammoType_on_reload = undefined_ammo_type;
}

void CWeapon::SendHiddenItem()
{
    if (!CHudItem::object().getDestroy() && m_pInventory)
    {
        // !!! Just single entry for given state !!!
        NET_Packet P;
        CHudItem::object().u_EventGen(P, GE_WPN_STATE_CHANGE, CHudItem::object().ID());
        P.w_u8(u8(eHiding));
        P.w_u8(u8(m_sub_state));
        P.w_u8(m_ammoType);
        P.w_u8(u8(iAmmoElapsed & 0xff));
        P.w_u8(m_set_next_ammoType_on_reload);
        CHudItem::object().u_EventSend(P, net_flags(TRUE, TRUE, FALSE, TRUE));
        SetPending(TRUE);
    }
}

void CWeapon::OnH_B_Chield()
{
    m_dwWeaponIndependencyTime = 0;
    inherited::OnH_B_Chield();

    OnZoomOut();
    m_set_next_ammoType_on_reload = undefined_ammo_type;
}

extern int g_bHudAdjustMode;

void CWeapon::UpdateCL()
{
    if (H_Parent() && !ParentIsActor() && (strapped_mode() || IsHidden()))
        return;

    inherited::UpdateCL();
    //UpdateHUDAddonsVisibility();
    // подсветка от выстрела
    UpdateLight();

    // нарисовать партиклы
    UpdateFlameParticles();
    UpdateFlameParticles2();

    if (AllowBore())
    {
        if (GetNextState() == GetState() && H_Parent() == Level().CurrentEntity())
        {
            CActor* pActor = smart_cast<CActor*>(H_Parent());
            if (pActor && !pActor->AnyMove() && this == pActor->inventory().ActiveItem())
            {
                if (g_bHudAdjustMode == 0 && GetState() == eIdle && (Device.dwTimeGlobal - m_dw_curr_substate_time > 20000) && !IsZoomed() &&
                    g_player_hud->attached_item(1) == NULL)
                {
                    SwitchState(eBore);
                    ResetSubStateTime();
                }
            }
        }
    }

    if (m_zoom_params.m_pNight_vision && !need_renderable())
    {
        if (!m_zoom_params.m_pNight_vision->IsActive())
        {
            CActor* pA = smart_cast<CActor*>(H_Parent());
            R_ASSERT(pA);
            CTorch* pTorch = smart_cast<CTorch*>(pA->inventory().ItemFromSlot(TORCH_SLOT));
            if (pTorch && pTorch->GetNightVisionStatus())
            {
                m_bRememberActorNVisnStatus = pTorch->GetNightVisionStatus();
                pTorch->SwitchNightVision(false, false);
            }
            m_zoom_params.m_pNight_vision->Start(m_zoom_params.m_sUseZoomPostprocess, pA, false);
        }
    }
    else if (m_bRememberActorNVisnStatus)
    {
        m_bRememberActorNVisnStatus = false;
        EnableActorNVisnAfterZoom();
    }

    if (m_zoom_params.m_pVision)
        m_zoom_params.m_pVision->Update();
}
void CWeapon::EnableActorNVisnAfterZoom()
{
    CActor* pA = smart_cast<CActor*>(H_Parent());
    if (!pA)
        pA = g_actor;

    if (pA)
    {
        CTorch* pTorch = smart_cast<CTorch*>(pA->inventory().ItemFromSlot(TORCH_SLOT));
        if (pTorch)
        {
            pTorch->SwitchNightVision(true, false);
            pTorch->GetNightVision()->PlaySounds(CNightVisionEffector::eIdleSound);
        }
    }
}

void CWeapon::renderable_Render(u32 context_id, IRenderable* root)
{
    UpdateXForm();

    // нарисовать подсветку
    RenderLight();

    if (m_scopeAttach && m_scopeVisual)
    {
        // UpdateXForm places the scope only in hands (on the ground, strapped: it returns early and the scope stayed where the hands
        // left it): from the weapon's own transform at every draw, into a local (render contexts may run in parallel)
        Fmatrix scope_xform;
        CalcAddonOffset(XFORM(), *smart_cast<IKinematics*>(Visual()), m_scopeAttachBone, GetAddonMatrix(m_scopeAttachOffset[0], m_scopeAttachOffset[1]), scope_xform, m_scopeAttachScale);
        ::Render->add_Visual(context_id, root, m_scopeVisual->dcast_RenderVisual(), scope_xform);
    }

    inherited::renderable_Render(context_id, root);
}

void CWeapon::render_hud_mode(u32 context_id, IRenderable* root)
{
    RenderLight();

    if (m_scopeAttach && m_scopeHUDVisual)
        ::Render->add_Visual(context_id, root, m_scopeHUDVisual->dcast_RenderVisual(), m_scopeHUDAttachTransform);

    inherited::render_hud_mode(context_id, root);
}

bool CWeapon::need_renderable() { return !(IsZoomed() && UseScopeTexture() && !IsRotatingToZoom()); }

void CWeapon::signal_HideComplete()
{
    if (H_Parent())
        setVisible(FALSE);
    SetPending(FALSE);
}

void CWeapon::SetDefaults()
{
    SetPending(FALSE);

    m_flags.set(FUsingCondition, TRUE);
    bMisfire = false;
    m_flagsAddOnState = 0;
    m_zoom_params.m_bIsZoomModeNow = false;
}

void CWeapon::UpdatePosition(const Fmatrix& trans)
{
    Position().set(trans.c);
    XFORM().mul(trans, m_strapped_mode ? m_StrapOffset : m_Offset);
    VERIFY(!fis_zero(DET(renderable.xform)));
}

bool CWeapon::Action(u16 cmd, u32 flags)
{
    if (inherited::Action(cmd, flags))
        return true;

    switch (cmd)
    {
    case kWPN_FIRE: {
        // если оружие чем-то занято, то ничего не делать
        {
            if (IsPending())
                return false;

            if (flags & CMD_START)
                FireStart();
            else
                FireEnd();
        };
    }
        return true;
    case kWPN_NEXT: {
        if (IsPending())
            return false;

        return SwitchAmmoType(flags);
    }

    case kWPN_ZOOM:
        if (IsZoomEnabled())
        {
            if (b_toggle_weapon_aim)
            {
                if (flags & CMD_START)
                {
                    if (!IsZoomed())
                    {
                        if (!IsPending())
                        {
                            if (GetState() != eIdle)
                                SwitchState(eIdle);
                            OnZoomIn();
                        }
                    }
                    else
                        OnZoomOut();
                }
            }
            else
            {
                if (flags & CMD_START)
                {
                    if (!IsZoomed() && !IsPending())
                    {
                        if (GetState() != eIdle)
                            SwitchState(eIdle);
                        OnZoomIn();
                    }
                }
                else if (IsZoomed())
                    OnZoomOut();
            }
            return true;
        }
        else
            return false;

    case kWPN_ZOOM_INC:
    case kWPN_ZOOM_DEC:
        if (IsZoomEnabled() && IsZoomed() && (flags & CMD_START))
        {
            if (cmd == kWPN_ZOOM_INC)
                ZoomInc();
            else
                ZoomDec();
            return true;
        }
        else
            return false;
    }
    return false;
}

bool CWeapon::SwitchAmmoType(u32 flags)
{
    if (IsPending() || !(flags & CMD_START) || IsMisfire())
        return false;

    u8 l_newType = m_ammoType;
    bool b1, b2;
    do
    {
        l_newType = u8((u32(l_newType + 1)) % m_ammoTypes.size());
        b1 = (l_newType != m_ammoType);
        b2 = unlimited_ammo() ? false : (!m_pInventory->GetAny(m_ammoTypes[l_newType].c_str()));
    } while (b1 && b2);

    if (l_newType != m_ammoType)
    {
        m_set_next_ammoType_on_reload = l_newType;
        Reload();
    }
    return true;
}

void CWeapon::SpawnAmmo(u32 boxCurr, LPCSTR ammoSect, u32 ParentID)
{
    if (!m_ammoTypes.size())
        return;
    m_bAmmoWasSpawned = true;

    int l_type = 0;
    l_type %= m_ammoTypes.size();

    if (!ammoSect)
        ammoSect = m_ammoTypes[l_type].c_str();

    ++l_type;
    l_type %= m_ammoTypes.size();

    CSE_Abstract* D = F_entity_Create(ammoSect);

    {
        CSE_ALifeItemAmmo* l_pA = smart_cast<CSE_ALifeItemAmmo*>(D);
        R_ASSERT(l_pA);
        l_pA->m_boxSize = (u16)pSettings->r_s32(ammoSect, "box_size");
        D->s_name = ammoSect;
        D->set_name_replace("");
        //.		D->s_gameid					= u8(GameID());
        D->s_RP = 0xff;
        D->ID = 0xffff;
        if (ParentID == 0xffffffff)
            D->ID_Parent = (u16)H_Parent()->ID();
        else
            D->ID_Parent = (u16)ParentID;

        D->ID_Phantom = 0xffff;
        D->s_flags.assign(M_SPAWN_OBJECT_LOCAL);
        D->RespawnTime = 0;
        l_pA->m_tNodeID = ai_location().level_vertex_id();

        if (boxCurr == 0xffffffff)
            boxCurr = l_pA->m_boxSize;

        while (boxCurr)
        {
            l_pA->a_elapsed = (u16)(boxCurr > l_pA->m_boxSize ? l_pA->m_boxSize : boxCurr);
            NET_Packet P;
            D->Spawn_Write(P, TRUE);
            Level().Send(P, net_flags(TRUE));

            if (boxCurr > l_pA->m_boxSize)
                boxCurr -= l_pA->m_boxSize;
            else
                boxCurr = 0;
        }
    }
    F_entity_Destroy(D);
}

int CWeapon::GetSuitableAmmoTotal(bool use_item_to_spawn) const
{
    int ae_count = iAmmoElapsed;
    if (!m_pInventory)
    {
        return ae_count;
    }

    // чтоб не делать лишних пересчетов
    if (m_pInventory->ModifyFrame() <= m_BriefInfo_CalcFrame)
    {
        return ae_count + m_iAmmoCurrentTotal;
    }
    m_BriefInfo_CalcFrame = Device.dwFrame;

    m_iAmmoCurrentTotal = 0;
    for (u8 i = 0; i < u8(m_ammoTypes.size()); ++i)
    {
        m_iAmmoCurrentTotal += GetAmmoCount_forType(m_ammoTypes[i]);

        if (!use_item_to_spawn)
        {
            continue;
        }
        if (!inventory_owner().item_to_spawn())
        {
            continue;
        }
        m_iAmmoCurrentTotal += inventory_owner().ammo_in_box_to_spawn();
    }
    return ae_count + m_iAmmoCurrentTotal;
}

int CWeapon::GetAmmoCount(u8 ammo_type) const
{
    VERIFY(m_pInventory);
    R_ASSERT(ammo_type < m_ammoTypes.size());

    return GetAmmoCount_forType(m_ammoTypes[ammo_type]);
}

int CWeapon::GetAmmoCount_forType(shared_str const& ammo_type) const
{
    int res = 0;

    TIItemContainer::iterator itb = m_pInventory->m_belt.begin();
    TIItemContainer::iterator ite = m_pInventory->m_belt.end();
    for (; itb != ite; ++itb)
    {
        CWeaponAmmo* pAmmo = smart_cast<CWeaponAmmo*>(*itb);
        if (pAmmo && (pAmmo->cNameSect() == ammo_type))
        {
            res += pAmmo->m_boxCurr;
        }
    }

    itb = m_pInventory->m_ruck.begin();
    ite = m_pInventory->m_ruck.end();
    for (; itb != ite; ++itb)
    {
        CWeaponAmmo* pAmmo = smart_cast<CWeaponAmmo*>(*itb);
        if (pAmmo && (pAmmo->cNameSect() == ammo_type))
        {
            res += pAmmo->m_boxCurr;
        }
    }
    return res;
}

float CWeapon::GetConditionMisfireProbability() const
{
    // modified by Peacemaker [17.10.08]
    //	if(GetCondition() > 0.95f)
    //		return 0.0f;
    if (GetCondition() > misfireStartCondition)
        return 0.0f;
    if (GetCondition() < misfireEndCondition)
        return misfireEndProbability;
    //	float mis = misfireProbability+powf(1.f-GetCondition(), 3.f)*misfireConditionK;
    float mis = misfireStartProbability +
        ((misfireStartCondition - GetCondition()) * // condition goes from 1.f to 0.f
         (misfireEndProbability - misfireStartProbability) / // probability goes from 0.f to 1.f
         ((misfireStartCondition == misfireEndCondition) ? // !!!say "No" to devision by zero
              misfireStartCondition :
              (misfireStartCondition - misfireEndCondition)));
    clamp(mis, 0.0f, 0.99f);
    return mis;
}

BOOL CWeapon::CheckForMisfire()
{
    if (!smart_cast<CActor*>(H_Parent())) // KRodin: НПС не нужны осечки.
        return FALSE;

    float rnd = ::Random.randF(0.f, 1.f);
    float mp = GetConditionMisfireProbability();
    if (rnd < mp)
    {
        FireEnd();

        bMisfire = true;
        SwitchState(eMisfire);

        return TRUE;
    }
    else
    {
        return FALSE;
    }
}

BOOL CWeapon::IsMisfire() const { return bMisfire; }
void CWeapon::Reload() { OnZoomOut(); }

bool CWeapon::IsAddonAttached(ALife::EWeaponAddonStatus addon_status, int addon_state) const
{
    return (ALife::eAddonAttachable == addon_status && 0 != (addon_state)) || ALife::eAddonPermanent == addon_status;
}

bool CWeapon::AddonAttachable(ALife::EWeaponAddonStatus addon_status) const { return (ALife::eAddonAttachable == addon_status); }

void CWeapon::UpdateHUDAddonsVisibility()
{
    if (!GetHUDmode())
        return;

    auto* hud = HudItemData();

    //VisMask new_mask;
    //new_mask.set_all();
    //hud->m_model->LL_SetBonesVisible(new_mask);
	
    auto SetBoneVisible = [&](const shared_str& bone_name, BOOL bVisibility, ALife::EWeaponAddonStatus addon_status) {
        hud->set_bone_visible(bone_name, bVisibility, (ALife::eAddonDisabled == addon_status || ALife::eAddonPermanent == addon_status));
    };

    for (const shared_str& bone_name : hud_hidden_bones)
        hud->set_bone_visible(bone_name, FALSE, TRUE);

    for (const shared_str& bone_name : hud_shown_bones)
        hud->set_bone_visible(bone_name, TRUE, TRUE);

    for (const shared_str& bone_name : m_all_scope_bones)
        hud->set_bone_visible(bone_name, FALSE, TRUE);
		
    for (const shared_str& bone_name : m_cur_scope_hide_bones)
        hud->set_bone_visible(bone_name, FALSE, TRUE);

    for (const shared_str& bone_name : m_cur_scope_show_bones)
        hud->set_bone_visible(bone_name, TRUE, TRUE);

    SetBoneVisible(m_sHud_wpn_scope_bone, IsScopeAttached(), m_eScopeStatus);
    SetBoneVisible(m_sHud_wpn_silencer_bone, IsSilencerAttached(), m_eSilencerStatus);
    SetBoneVisible(m_sHud_wpn_launcher_bone, IsGrenadeLauncherAttached(), m_eGrenadeLauncherStatus);
}

void CWeapon::UpgradeKeepAddons()
{
    m_upgrade_scope = ScopeAttachable() && IsScopeAttached() ? GetScopeName() : shared_str{};
    m_upgrade_silencer = SilencerAttachable() && IsSilencerAttached() ? GetSilencerName() : shared_str{};
    m_upgrade_launcher = GrenadeLauncherAttachable() && IsGrenadeLauncherAttached() ? GetGrenadeLauncherName() : shared_str{};

    // off for the upgrade (it may change the statuses and the scope list), nothing spawned
    if (m_upgrade_scope.size())
        m_flagsAddOnState &= ~CSE_ALifeItemWeapon::eWeaponAddonScope;
    if (m_upgrade_silencer.size())
        m_flagsAddOnState &= ~CSE_ALifeItemWeapon::eWeaponAddonSilencer;
    if (m_upgrade_launcher.size())
        m_flagsAddOnState &= ~CSE_ALifeItemWeapon::eWeaponAddonGrenadeLauncher;
}

void CWeapon::UpgradeRestoreAddons()
{
    bool changed = false;

    if (m_upgrade_scope.size())
    {
        // the same scope item in the (maybe new) list: back on, its own entry (mount, model, aim)
        bool on = false;
        if (ScopeAttachable())
        {
            for (u32 i = 0; i < m_scopes.size(); ++i)
            {
                if (m_upgrade_scope == pSettings->r_string(m_scopes[i], "scope_name"))
                {
                    m_cur_scope = u8(i);
                    m_flagsAddOnState |= CSE_ALifeItemWeapon::eWeaponAddonScope;
                    on = true;
                    break;
                }
            }
        }
        if (!on)
            CInventoryItemObject::Detach(m_upgrade_scope.c_str(), true);
        changed = true;
    }

    if (m_upgrade_silencer.size())
    {
        if (SilencerAttachable() && GetSilencerName() == m_upgrade_silencer)
            m_flagsAddOnState |= CSE_ALifeItemWeapon::eWeaponAddonSilencer;
        else
            CInventoryItemObject::Detach(m_upgrade_silencer.c_str(), true);
        changed = true;
    }

    if (m_upgrade_launcher.size())
    {
        if (GrenadeLauncherAttachable() && GetGrenadeLauncherName() == m_upgrade_launcher)
            m_flagsAddOnState |= CSE_ALifeItemWeapon::eWeaponAddonGrenadeLauncher;
        else
            CInventoryItemObject::Detach(m_upgrade_launcher.c_str(), true);
        changed = true;
    }

    m_upgrade_scope = m_upgrade_silencer = m_upgrade_launcher = {};

    if (changed)
    {
        InitAddons();
        UpdateAimOffsets();
        UpdateAddonsVisibility();
    }
}

void CWeapon::UpdateAimOffsets()
{
    const auto hud = HudItemData();
    if (!hud)
        return;

    hud->m_measures.load_aim_offsets(HudSection());

    // a scope with its own aim position (cur_scope_aim_offsets = true and aim_hud_offset_pos / _rot in the scope section, S2WP): the eye
    // goes behind that scope, ironsight and scope zoom alike. A key missing in this aspect falls back to the other one
    if (!IsScopeAttached() || m_scopes.empty() || m_cur_scope >= m_scopes.size())
        return;
    LPCSTR scope_sect = m_scopes[m_cur_scope].c_str();
    if (!READ_IF_EXISTS(pSettings, r_bool, scope_sect, "cur_scope_aim_offsets", false))
        return;

    const bool is_16x9 = UI().is_widescreen();
    const auto read = [&](LPCSTR base, Fvector& dest) {
        string128 wide;
        xr_strconcat(wide, base, "_16x9");
        LPCSTR first = is_16x9 ? wide : base;
        LPCSTR second = is_16x9 ? base : wide;
        if (pSettings->line_exist(scope_sect, first))
            dest = pSettings->r_fvector3(scope_sect, first);
        else if (pSettings->line_exist(scope_sect, second))
            dest = pSettings->r_fvector3(scope_sect, second);
    };

    auto& m = hud->m_measures;
    for (u8 k = hud_item_measures::m_hands_offset_pos; k <= hud_item_measures::m_hands_offset_rot; ++k)
    {
        Fvector& aim = m.m_hands_offset[k][hud_item_measures::m_hands_offset_type_aim];
        read(k == hud_item_measures::m_hands_offset_pos ? "aim_hud_offset_pos" : "aim_hud_offset_rot", aim);
        // the scope zoom and the aim with a grenade launcher on look through the same scope
        m.m_hands_offset[k][hud_item_measures::m_hands_offset_type_aim_scope] = aim;
        m.m_hands_offset[k][hud_item_measures::m_hands_offset_type_aim_gl_normal] = aim;
        m.m_hands_offset[k][hud_item_measures::m_hands_offset_type_gl_normal_scope] = aim;
    }
}

void CWeapon::UpdateAddonsVisibility()
{
    auto pWeaponVisual = smart_cast<IKinematics*>(Visual());
    VERIFY(pWeaponVisual);

    //VisMask new_mask;
    //new_mask.set_all();
    //pWeaponVisual->LL_SetBonesVisible(new_mask);

    UpdateHUDAddonsVisibility();

    u16 bone_id{};

    auto SetBonesVisible = [&](const shared_str& bone_name, BOOL bShow) {
        bone_id = pWeaponVisual->LL_BoneID(bone_name);
        if (bone_id != BI_NONE && (bShow != pWeaponVisual->LL_GetBoneVisible(bone_id)))
            pWeaponVisual->LL_SetBoneVisible(bone_id, bShow, TRUE);
    };

    for (const auto& bone_name : hidden_bones)
        SetBonesVisible(bone_name, FALSE);

    for (const auto& bone_name : shown_bones)
        SetBonesVisible(bone_name, TRUE);

    for (const auto& bone_name : m_all_scope_bones)
        SetBonesVisible(bone_name, FALSE);

    for (const auto& bone_name : m_cur_scope_hide_bones)
        SetBonesVisible(bone_name, FALSE);

    for (const auto& bone_name : m_cur_scope_show_bones)
        SetBonesVisible(bone_name, TRUE);

    auto SetBoneVisible = [&](const shared_str& bone_name, bool bAttached, ALife::EWeaponAddonStatus addon_status) {
        bone_id = pWeaponVisual->LL_BoneID(bone_name);

        if (AddonAttachable(addon_status))
        {
            ASSERT_FMT_DBG(bone_id != BI_NONE, "!![%s] Bone [%s] not found in weapon section [%s]", __FUNCTION__, bone_name.c_str(), this->cNameSect().c_str());
            if (bone_id != BI_NONE)
            {
                if (bAttached)
                {
                    if (!pWeaponVisual->LL_GetBoneVisible(bone_id))
                        pWeaponVisual->LL_SetBoneVisible(bone_id, TRUE, TRUE);
                }
                else
                {
                    if (pWeaponVisual->LL_GetBoneVisible(bone_id))
                        pWeaponVisual->LL_SetBoneVisible(bone_id, FALSE, TRUE);
                }
            }
        }

        if (addon_status == ALife::eAddonDisabled && bone_id != BI_NONE && pWeaponVisual->LL_GetBoneVisible(bone_id))
            pWeaponVisual->LL_SetBoneVisible(bone_id, FALSE, TRUE);
        else if (addon_status == ALife::eAddonPermanent && bone_id != BI_NONE && !pWeaponVisual->LL_GetBoneVisible(bone_id))
            pWeaponVisual->LL_SetBoneVisible(bone_id, TRUE, TRUE);
    };

    SetBoneVisible(m_sWpn_scope_bone, IsScopeAttached(), m_eScopeStatus);
    SetBoneVisible(m_sWpn_silencer_bone, IsSilencerAttached(), m_eSilencerStatus);
    SetBoneVisible(m_sWpn_launcher_bone, IsGrenadeLauncherAttached(), m_eGrenadeLauncherStatus);

    ///////////////////////////////////////////////////////////////////

    pWeaponVisual->CalculateBones_Invalidate();
    pWeaponVisual->CalculateBones();
}

void CWeapon::UpdateAddonsTransform(bool for_hud)
{
    if (for_hud && m_bNeedUpdateAddonsHudParams)
    {
        auto* hud = HudItemData();

        if (m_eScopeStatus != ALife::eAddonDisabled && IsScopeAttached())
        {
            hud->m_measures.m_custom_addon_offset[0] = m_scopeHUDAttachOffset[0];
            hud->m_measures.m_custom_addon_offset[1] = m_scopeHUDAttachOffset[1];
            hud->m_measures.m_custom_addon_scale = m_scopeHUDAttachScale;
        }

        m_bNeedUpdateAddonsHudParams = false;
    }

    // Only if there is separate addon mesh. If addon is a part of weapon mesh - don't need this code to execute
    if (!m_scopeAttach)
        return;

    if (for_hud)
    {
        auto* hud = HudItemData();
        auto& hud_item_measures = hud->m_measures;
        Fmatrix base_model_trans = hud->m_item_transform;
        IKinematics* base_model = hud->m_model;

        m_scopeHUDAttachOffsetMatrix = GetAddonMatrix(hud_item_measures.m_custom_addon_offset[0], hud_item_measures.m_custom_addon_offset[1]);
        CalcAddonOffset(base_model_trans, *base_model, m_scopeHUDAttachBone, m_scopeHUDAttachOffsetMatrix, m_scopeHUDAttachTransform, m_scopeHUDAttachScale);
    }
    else
    {
        Fmatrix base_model_trans = XFORM();
        IKinematics* base_model = smart_cast<IKinematics*>(Visual());

        m_scopeAttachOffsetMatrix = GetAddonMatrix(m_scopeAttachOffset[0], m_scopeAttachOffset[1]);
        CalcAddonOffset(base_model_trans, *base_model, m_scopeAttachBone, m_scopeAttachOffsetMatrix, m_scopeAttachTransform, m_scopeAttachScale);
    }
}

void CWeapon::InitAddons() {}

float CWeapon::CurrentZoomFactor() { return IsScopeAttached() ? m_zoom_params.m_fScopeZoomFactor : m_zoom_params.m_fIronSightZoomFactor; }

void GetZoomData(const float scope_factor, float& delta, float& min_zoom_factor);

float LastZoomFactor = 0.0f;

void CWeapon::OnZoomIn()
{
    m_zoom_params.m_bIsZoomModeNow = true;
    if (m_zoom_params.m_bUseDynamicZoom && IsScopeAttached())
    {
        if (LastZoomFactor)
            m_fRTZoomFactor = LastZoomFactor;
        else
            m_fRTZoomFactor = CurrentZoomFactor();
        float delta, min_zoom_factor;
        GetZoomData(m_zoom_params.m_fScopeZoomFactor, delta, min_zoom_factor);
        clamp(m_fRTZoomFactor, m_zoom_params.m_fScopeZoomFactor, min_zoom_factor);
        SetZoomFactor(m_fRTZoomFactor);
    }
    else if (CurrentZoomFactor() != 0)
        m_zoom_params.m_fCurrentZoomFactor = CurrentZoomFactor();

    if (IsScopeAttached() && !IsGrenadeMode())
    {
        if (!m_bScopeZoomInertionAllow)
            AllowHudInertion(FALSE);
    }
    else if (!m_bZoomInertionAllow)
        AllowHudInertion(FALSE);

    if (m_zoom_params.m_sUseBinocularVision.size() && IsScopeAttached() && m_zoom_params.m_pVision == nullptr)
        m_zoom_params.m_pVision = xr_new<CBinocularsVision>(m_zoom_params.m_sUseBinocularVision);

    if (m_zoom_params.m_sUseZoomPostprocess.size() && IsScopeAttached())
    {
        CActor* actor = smart_cast<CActor*>(H_Parent());

        if (actor && m_zoom_params.m_pNight_vision == nullptr)
            m_zoom_params.m_pNight_vision = xr_new<CNightVisionEffector>(m_zoom_params.m_sUseZoomPostprocess);
    }

    Apply3dssParams();

    g_player_hud->updateMovementLayerState();
}

void CWeapon::OnZoomOut()
{
    m_zoom_params.m_bIsZoomModeNow = false;
    m_fRTZoomFactor = GetZoomFactor(); // store current
    m_zoom_params.m_fCurrentZoomFactor = g_fov;

    AllowHudInertion(TRUE);

    ResetSubStateTime();

    xr_delete(m_zoom_params.m_pVision);
    if (m_zoom_params.m_pNight_vision)
    {
        m_zoom_params.m_pNight_vision->Stop(100000.0f, false);
        xr_delete(m_zoom_params.m_pNight_vision);
    }

    g_player_hud->updateMovementLayerState();
}

void CWeapon::SwitchState(u32 S)
{
#ifndef MASTER_GOLD
    if (bDebug)
    {
        Msg("---Server is going to send GE_WPN_STATE_CHANGE to [%d], weapon_section[%s], parent[%s]", S, cNameSect().c_str(),
            H_Parent() ? H_Parent()->cName().c_str() : "NULL Parent");
    }
#endif // #ifndef MASTER_GOLD

    SetNextState(S);
    if (CHudItem::object().Local() && !CHudItem::object().getDestroy() && m_pInventory)
    {
        // !!! Just single entry for given state !!!
        NET_Packet P;
        CHudItem::object().u_EventGen(P, GE_WPN_STATE_CHANGE, CHudItem::object().ID());
        P.w_u8(u8(S));
        P.w_u8(u8(m_sub_state));
        P.w_u8(m_ammoType);
        P.w_u8(u8(iAmmoElapsed & 0xff));
        P.w_u8(m_set_next_ammoType_on_reload);
        CHudItem::object().u_EventSend(P, net_flags(TRUE, TRUE, FALSE, TRUE));
    }
}

void CWeapon::OnMagazineEmpty() { VERIFY((u32)iAmmoElapsed == m_magazine.size()); }

void CWeapon::reinit()
{
    CShootingObject::reinit();
    CHudItemObject::reinit();
}

void CWeapon::reload(LPCSTR section)
{
    CShootingObject::reload(section);
    CHudItemObject::reload(section);

    m_can_be_strapped = true;
    m_strapped_mode = false;

    if (pSettings->line_exist(section, "strap_bone0"))
        m_strap_bone0 = pSettings->r_string(section, "strap_bone0");
    else
        m_can_be_strapped = false;

    if (pSettings->line_exist(section, "strap_bone1"))
        m_strap_bone1 = pSettings->r_string(section, "strap_bone1");
    else
        m_can_be_strapped = false;

    if (ScopeAttachable() && IsScopeAttached())
    {
        m_addon_holder_range_modifier = READ_IF_EXISTS(pSettings, r_float, GetScopeName(), "holder_range_modifier", m_holder_range_modifier);
        m_addon_holder_fov_modifier = READ_IF_EXISTS(pSettings, r_float, GetScopeName(), "holder_fov_modifier", m_holder_fov_modifier);
    }
    else
    {
        m_addon_holder_range_modifier = m_holder_range_modifier;
        m_addon_holder_fov_modifier = m_holder_fov_modifier;
    }

    {
        Fvector pos, ypr;
        pos = pSettings->r_fvector3(section, "position");
        ypr = pSettings->r_fvector3(section, "orientation");
        ypr.mul(PI / 180.f);

        m_Offset.setHPB(ypr.x, ypr.y, ypr.z);
        m_Offset.translate_over(pos);
    }

    m_StrapOffset = m_Offset;
    if (pSettings->line_exist(section, "strap_position") && pSettings->line_exist(section, "strap_orientation"))
    {
        Fvector pos, ypr;
        pos = pSettings->r_fvector3(section, "strap_position");
        ypr = pSettings->r_fvector3(section, "strap_orientation");
        ypr.mul(PI / 180.f);

        m_StrapOffset.setHPB(ypr.x, ypr.y, ypr.z);
        m_StrapOffset.translate_over(pos);
    }
    else
        m_can_be_strapped = false;

    m_ef_main_weapon_type = READ_IF_EXISTS(pSettings, r_u32, section, "ef_main_weapon_type", u32(-1));
    m_ef_weapon_type = READ_IF_EXISTS(pSettings, r_u32, section, "ef_weapon_type", u32(-1));
}

void CWeapon::create_physic_shell() { CPhysicsShellHolder::create_physic_shell(); }

bool CWeapon::ActivationSpeedOverriden(Fvector& dest, bool clear_override)
{
    if (m_activation_speed_is_overriden)
    {
        if (clear_override)
        {
            m_activation_speed_is_overriden = false;
        }

        dest = m_overriden_activation_speed;
        return true;
    }

    return false;
}

void CWeapon::SetActivationSpeedOverride(Fvector const& speed)
{
    m_overriden_activation_speed = speed;
    m_activation_speed_is_overriden = true;
}

void CWeapon::activate_physic_shell()
{
    UpdateXForm();
    CPhysicsShellHolder::activate_physic_shell();
}

void CWeapon::setup_physic_shell() { CPhysicsShellHolder::setup_physic_shell(); }

int g_iWeaponRemove = 1;

bool CWeapon::NeedToDestroyObject() const { return false; }

ALife::_TIME_ID CWeapon::TimePassedAfterIndependant() const
{
    if (!H_Parent() && m_dwWeaponIndependencyTime != 0)
        return Level().timeServer() - m_dwWeaponIndependencyTime;
    else
        return 0;
}

bool CWeapon::can_kill() const
{
    if (GetSuitableAmmoTotal(true) || m_ammoTypes.empty())
        return (true);

    return (false);
}

CInventoryItem* CWeapon::can_kill(CInventory* inventory) const
{
    if (GetAmmoElapsed() || m_ammoTypes.empty())
        return (const_cast<CWeapon*>(this));

    TIItemContainer::iterator I = inventory->m_all.begin();
    TIItemContainer::iterator E = inventory->m_all.end();
    for (; I != E; ++I)
    {
        CInventoryItem* inventory_item = smart_cast<CInventoryItem*>(*I);
        if (!inventory_item)
            continue;

        xr_vector<shared_str>::const_iterator i = std::find(m_ammoTypes.begin(), m_ammoTypes.end(), inventory_item->object().cNameSect());
        if (i != m_ammoTypes.end())
            return (inventory_item);
    }

    return (0);
}

const CInventoryItem* CWeapon::can_kill(const xr_vector<const CGameObject*>& items) const
{
    if (m_ammoTypes.empty())
        return (this);

    xr_vector<const CGameObject*>::const_iterator I = items.begin();
    xr_vector<const CGameObject*>::const_iterator E = items.end();
    for (; I != E; ++I)
    {
        const CInventoryItem* inventory_item = smart_cast<const CInventoryItem*>(*I);
        if (!inventory_item)
            continue;

        xr_vector<shared_str>::const_iterator i = std::find(m_ammoTypes.begin(), m_ammoTypes.end(), inventory_item->object().cNameSect());
        if (i != m_ammoTypes.end())
            return (inventory_item);
    }

    return (0);
}

bool CWeapon::ready_to_kill() const
{
    // Alundaio
    const CInventoryOwner* io = smart_cast<const CInventoryOwner*>(H_Parent());
    if (!io)
        return false;

    if (io->inventory().ActiveItem() == NULL || io->inventory().ActiveItem()->object().ID() != ID())
        return false;
    //-Alundaio
    return (!IsMisfire() && ((GetState() == eIdle) || (GetState() == eFire) || (GetState() == eFire2)) && GetAmmoElapsed());
}

// Получить индекс текущих координат худа
u8 CWeapon::GetCurrentHudOffsetIdx() const
{
    if (IsZoomed())
    {
        const bool has_gl = GrenadeLauncherAttachable() && IsGrenadeLauncherAttached();
        const bool has_scope = ScopeAttachable() && IsScopeAttached();
        //const bool has_aim_alt = AimAlt && is_second_zoom_offset_enabled;

        if (IsGrenadeMode())
        {
            if (m_zoom_params.m_bUseScopeGrenadeZoom && has_scope)
                return hud_item_measures::m_hands_offset_type_gl_scope;
            else
                return hud_item_measures::m_hands_offset_type_gl;
        }
        else if (has_gl)
        {
            if (m_zoom_params.m_bUseScopeZoom && has_scope)
                return hud_item_measures::m_hands_offset_type_gl_normal_scope;
            else
                return hud_item_measures::m_hands_offset_type_aim_gl_normal;
        }
        else
        {
            if (m_zoom_params.m_bUseScopeZoom && has_scope)
                return hud_item_measures::m_hands_offset_type_aim_scope;
            //else if (has_aim_alt)
            //    return hud_item_measures::m_hands_offset_type_alt_aim;
            else
                return hud_item_measures::m_hands_offset_type_aim;
        }
    }

    //if (LoweredActive && !(g_actor->get_state() & mcSprint))
    //    return hud_item_measures::m_hands_offset_type_lowered;

    return hud_item_measures::m_hands_offset_type_normal;
}

void CWeapon::SetAmmoElapsed(int ammo_count)
{
    iAmmoElapsed = ammo_count;

    u32 uAmmo = u32(iAmmoElapsed);

    if (uAmmo != m_magazine.size())
    {
        if (uAmmo > m_magazine.size())
        {
            CCartridge l_cartridge;
            l_cartridge.Load(m_ammoTypes[m_ammoType].c_str(), m_ammoType);
            while (uAmmo > m_magazine.size())
                m_magazine.push_back(l_cartridge);
        }
        else
        {
            while (uAmmo < m_magazine.size())
                m_magazine.pop_back();
        };
    };
}

u32 CWeapon::ef_main_weapon_type() const
{
    VERIFY(m_ef_main_weapon_type != u32(-1));
    return (m_ef_main_weapon_type);
}

u32 CWeapon::ef_weapon_type() const
{
    VERIFY(m_ef_weapon_type != u32(-1));
    return (m_ef_weapon_type);
}

bool CWeapon::IsNecessaryItem(const shared_str& item_sect) { return (std::find(m_ammoTypes.begin(), m_ammoTypes.end(), item_sect) != m_ammoTypes.end()); }

void CWeapon::modify_holder_params(float& range, float& fov) const
{
    if (!IsScopeAttached())
    {
        inherited::modify_holder_params(range, fov);
        return;
    }
    range *= m_addon_holder_range_modifier;
    fov *= m_addon_holder_fov_modifier;
}

bool CWeapon::render_item_ui_query()
{
    bool b_is_active_item = (m_pInventory->ActiveItem() == this);
    // a 3D scope has no scope texture to draw, only the alive detector's frames
    bool res = b_is_active_item && IsZoomed() && !IsRotatingToZoom() && ((ZoomHideCrosshair() && UseScopeTexture()) || (Is3dssEnabled() && m_zoom_params.m_pVision));
    return res;
}

void CWeapon::render_item_ui()
{
    if (m_zoom_params.m_pVision)
        m_zoom_params.m_pVision->Draw();

    if (m_UIScope && UseScopeTexture())
    {
        m_UIScope->Update();
        m_UIScope->Draw();
    }
}

bool CWeapon::unlimited_ammo()
{
    if (m_pInventory)
    {
        return inventory_owner().unlimited_ammo() && m_DefaultCartridge.m_flags.test(CCartridge::cfCanBeUnlimited);
    }
    else
        return false;
};

float CWeapon::GetMagazineWeight(const decltype(CWeapon::m_magazine)& mag) const
{
    float res = 0;
    const char* last_type = nullptr;
    float last_ammo_weight = 0;
    for (auto& c : mag)
    {
        // Usually ammos in mag have same type, use this fact to improve performance
        if (last_type != c.m_ammoSect.c_str())
        {
            last_type = c.m_ammoSect.c_str();
            last_ammo_weight = c.Weight();
        }
        res += last_ammo_weight;
    }
    return res;
}

float CWeapon::Weight() const
{
    float res = CInventoryItemObject::Weight();

    if (IsGrenadeLauncherAttached() && GetGrenadeLauncherName().size())
    {
        res += pSettings->r_float(GetGrenadeLauncherName(), "inv_weight");
    }
    if (IsScopeAttached() && m_scopes.size())
    {
        res += pSettings->r_float(GetScopeName(), "inv_weight");
    }
    if (IsSilencerAttached() && GetSilencerName().size())
    {
        res += pSettings->r_float(GetSilencerName(), "inv_weight");
    }

    res += GetMagazineWeight(m_magazine);
    return res;
}

bool CWeapon::show_crosshair()
{
    if (GetState() == eHidden)
        return false;

    return !IsPending() && (!IsZoomed() || !ZoomHideCrosshair());
}

bool CWeapon::show_indicators() { return !(IsZoomed() && (UseScopeTexture() || !m_zoom_params.m_bScopeShowIndicators)); }

float CWeapon::GetConditionToShow() const
{
    return (GetCondition()); // powf(GetCondition(),4.0f));
}

bool CWeapon::ParentIsActor() const { return smart_cast<const CActor*>(H_Parent()) != nullptr; }

extern int g_bHudAdjustMode;

void CWeapon::debug_draw_firedeps()
{
#ifdef DEBUG
    if (g_bHudAdjustMode == 5 || g_bHudAdjustMode == 6 || g_bHudAdjustMode == 7)
    {
        CDebugRenderer& render = Level().debug_renderer();

        if (g_bHudAdjustMode == 5)
            render.draw_aabb(get_LastFP(), 0.005f, 0.005f, 0.005f, D3DCOLOR_XRGB(255, 0, 0));

        if (g_bHudAdjustMode == 6)
            render.draw_aabb(get_LastFP2(), 0.005f, 0.005f, 0.005f, D3DCOLOR_XRGB(0, 0, 255));

        if (g_bHudAdjustMode == 7)
            render.draw_aabb(get_LastSP(), 0.005f, 0.005f, 0.005f, D3DCOLOR_XRGB(0, 255, 0));
    }
#endif // DEBUG
}

float CWeapon::hit_probability() const
{
    static const bool fixed_hit_probability = READ_IF_EXISTS(pSettings, r_bool, "features", "fixed_hit_probability", false);
    if (fixed_hit_probability)
        return m_hit_probability[g_SingleGameDifficulty];
    else
        return m_hit_probability[egdNovice];
}

void CWeapon::OnStateSwitch(u32 S, u32 oldState)
{
    inherited::OnStateSwitch(S, oldState);
    m_BriefInfo_CalcFrame = 0;

    // if(GetState()==eReload)
    //{
    //	if(H_Parent()==Level().CurrentEntity() && !fsimilar(m_zoom_params.m_ReloadDof.w,-1.0f))
    //	{
    //		CActor* current_actor	= smart_cast<CActor*>(H_Parent());
    //		if (current_actor)
    //			current_actor->Cameras().AddCamEffector(xr_new<CEffectorDOF>(m_zoom_params.m_ReloadDof) );
    //	}
    // }
}

void CWeapon::OnAnimationEnd(u32 state) { inherited::OnAnimationEnd(state); }

bool CWeapon::MovingAnimAllowedNow() const { return inherited::MovingAnimAllowedNow() && !IsZoomed(); }

bool CWeapon::IsHudModeNow() { return (HudItemData() != NULL); }

void CWeapon::ZoomInc()
{
    if (!IsScopeAttached())
        return;
    if (!m_zoom_params.m_bUseDynamicZoom)
        return;
    float delta, min_zoom_factor;
    GetZoomData(m_zoom_params.m_fScopeZoomFactor, delta, min_zoom_factor);

    float f = GetZoomFactor() - delta;
    clamp(f, m_zoom_params.m_fScopeZoomFactor, min_zoom_factor);
    SetZoomFactor(f);
    LastZoomFactor = f;
}

void CWeapon::ZoomDec()
{
    if (!IsScopeAttached())
        return;
    if (!m_zoom_params.m_bUseDynamicZoom)
        return;
    float delta, min_zoom_factor;
    GetZoomData(m_zoom_params.m_fScopeZoomFactor, delta, min_zoom_factor);

    float f = GetZoomFactor() + delta;
    clamp(f, m_zoom_params.m_fScopeZoomFactor, min_zoom_factor);
    SetZoomFactor(f);
    LastZoomFactor = f;
}
u32 CWeapon::Cost() const
{
    u32 res = CInventoryItem::Cost();
    if (IsGrenadeLauncherAttached() && GetGrenadeLauncherName().size())
    {
        res += pSettings->r_u32(GetGrenadeLauncherName(), "cost");
    }
    if (IsScopeAttached() && m_scopes.size())
    {
        res += pSettings->r_u32(GetScopeName(), "cost");
    }
    if (IsSilencerAttached() && GetSilencerName().size())
    {
        res += pSettings->r_u32(GetSilencerName(), "cost");
    }

    if (iAmmoElapsed)
    {
        float w = pSettings->r_float(m_ammoTypes[m_ammoType].c_str(), "cost");
        float bs = pSettings->r_float(m_ammoTypes[m_ammoType].c_str(), "box_size");

        res += iFloor(w * (iAmmoElapsed / bs));
    }
    return res;
}

void CWeapon::on_a_hud_attach()
{
    inherited::on_a_hud_attach();
    UpdateAimOffsets();
    UpdateHUDAddonsVisibility();
#pragma todo("SIMP: хз, надо ли здесь")
    /*
    VisMask new_mask;
    new_mask.set_all();

    IKinematics* K = HudItemData()->m_model;
    K->LL_SetBonesVisible(new_mask);
    */
}

void CWeapon::on_b_hud_detach() { inherited::on_b_hud_detach(); }

float CWeapon::GetHudFov()
{
    const float last_nw_hf = inherited::GetHudFov();

    if (m_fZoomRotationFactor > 0.0f)
    {
        if (Is3dssEnabled() && m_3dss_params.m_f3dssHudFov > 0.0f)
        {
            // В линзе зума
            const float fDiff = last_nw_hf - m_3dss_params.m_f3dssHudFov;
            return m_3dss_params.m_f3dssHudFov + (fDiff * (1 - m_fZoomRotationFactor));
        }
        //SIMP: хз надо ли отдельный худ фов без 3дсс, в тч ветке переусложнено, тут возможно не надо
        /*if ((m_eScopeStatus == ALife::eAddonDisabled || IsScopeAttached()) && !IsGrenadeMode() && m_fZoomHudFov > 0.0f)
        {
            // В процессе зума
            const float fDiff = last_nw_hf - m_fZoomHudFov;
            return m_fZoomHudFov + (fDiff * (1 - m_fZoomRotationFactor));
        }*/
    }

    return last_nw_hf;
}

// Определять что у оружия 3дсс прицел будем по наличию в конфиге параметра 3d_lense_hud_fov не равному нулю
bool CWeapon::Is3dssEnabled() const { return psActorFlags.test(AF_3D_SCOPES) && !fis_zero(m_3dss_params.m_f3dssHudFov) && !IsGrenadeMode(); }

// Чувствительность мышки с оружием в руках во время прицеливания
float CWeapon::GetControlInertionFactor() const
{
    const float fInertionFactor = inherited::GetControlInertionFactor();

    if (IsZoomed() && Is3dssEnabled() && !IsRotatingToZoom())
    {
        return m_zoom_params.m_fScopeInertionFactor;
    }

    return fInertionFactor;
}

// Применение параметров 3dss для рендера
void CWeapon::Apply3dssParams() const
{
    auto pack_binary_settings = [this] {
        uint8_t mask{};

        if (m_3dss_params.NVG_BLUR)
            mask |= (1 << 0); // 1
        if (m_3dss_params.PARALLAX_SHADOW)
            mask |= (1 << 1); // 2
        if (m_3dss_params.SEE_THROUGH)
            mask |= (1 << 2); // 4
        if (m_3dss_params.THERMAL_PIXELATION)
            mask |= (1 << 3); // 8
        if (m_3dss_params.CHROMATISM)
            mask |= (1 << 4); // 16

        return mask;
    };

    shader_exports.set_custom_params("s3ds_param_1", {m_3dss_params.reticle_size, m_3dss_params.eye_relief, m_3dss_params.exit_pupil, m_3dss_params.ffp});
    shader_exports.set_custom_params("s3ds_param_2", {m_3dss_params.reflection_hue, m_3dss_params.zoom_factor, m_3dss_params.min_zoom, m_3dss_params.zoom_factor});
    shader_exports.set_custom_params("s3ds_param_3", {m_3dss_params.image_type, m_3dss_params.reticle_type, m_3dss_params.dirt_intensity, m_3dss_params.chroma_power});
    shader_exports.set_custom_params("s3ds_param_4",
                                     {m_3dss_params.lens_color.x, m_3dss_params.lens_color.y, m_3dss_params.lens_color.z, static_cast<float>(pack_binary_settings())});
    shader_exports.set_custom_params("mark_number", {m_3dss_params.mark_number});
}
