#include "stdafx.h"
#include "Actor_Flags.h"
#include "HUDManager.h"
#ifdef DEBUG

#include "PHDebug.h"
#endif // DEBUG
#include "alife_space.h"
#include "Hit.h"
#include "PHDestroyable.h"
#include "Car.h"
#include "xrserver_objects_alife_monsters.h"
#include "cameralook.h"
#include "CameraFirstEye.h"
#include "EffectorFall.h"
#include "EffectorBobbing.h"
#include "ActorEffector.h"
#include "EffectorZoomInertion.h"
#include "SleepEffector.h"
#include "character_info.h"
#include "CustomOutfit.h"
#include "ActorCondition.h"
#include "UIGameCustom.h"
#include "../xrPhysics/matrix_utils.h"
#include "clsid_game.h"
#include "Grenade.h"
#include "Torch.h"

// breakpoints
#include "../xr_3da/xr_input.h"
//
#include "Actor.h"
#include "ActorAnimation.h"
#include "actor_anim_defs.h"
#include "HudItem.h"
#include "ai_sounds.h"
#include "ai_space.h"
#include "trade.h"
#include "Inventory.h"
// #include "Physics.h"
#include "Level.h"
#include "GamePersistent.h"
#include "xrmessages.h"
#include "string_table.h"
#include "UsableScriptObject.h"
#include "../xrCDB/cl_intersect.h"
// #include "ExtendedGeom.h"
#include "alife_registry_wrappers.h"
#include "../Include/xrRender/Kinematics.h"
#include "Artefact.h"
#include "CharacterPhysicsSupport.h"
#include "material_manager.h"
#include "../xrPhysics/IColisiondamageInfo.h"
#include "ui/UIMainIngameWnd.h"
#include "map_manager.h"
#include "GametaskManager.h"
#include "actor_memory.h"
#include "script_game_object.h"
#include "game_object_space.h"
#include "script_callback_ex.h"
#include "InventoryBox.h"
#include "location_manager.h"
#include "player_hud.h"
#include "ai/monsters/basemonster/base_monster.h"

#include "../Include/xrRender/UIRender.h"

#include "ai_object_location.h"
#include "ui/UIMotionIcon.h"
#include "ui/UIActorMenu.h"
#include "ActorHelmet.h"
#include "ui/UIDragDropReferenceList.h"
#include "eatable_item.h"
#include "PickupManager.h"

#include "../xr_3da/Rain.h"

const u32 patch_frames = 50;
const float respawn_delay = 1.f;
const float respawn_auto = 7.f;

static float IReceived = 0;
static float ICoincidenced = 0;
extern float cammera_into_collision_shift;

string32 ACTOR_DEFS::g_quick_use_slots[4]{};
// skeleton

static Fbox bbStandBox;
static Fbox bbCrouchBox;
static Fvector vFootCenter;
static Fvector vFootExt;

Flags32 psActorFlags = {AF_GODMODE_RT | AF_AUTOPICKUP | AF_RUN_BACKWARD | AF_IMPORTANT_SAVE | AF_DOF_ZOOM | AF_DOF_RELOAD};
int psActorSleepTime = 1;

CActor::CActor() : CEntityAlive()
{
    encyclopedia_registry = xr_new<CEncyclopediaRegistryWrapper>();
    game_news_registry = xr_new<CGameNewsRegistryWrapper>();
    // Cameras
    cameras[eacFirstEye] = xr_new<CCameraFirstEye>(this);
    cameras[eacFirstEye]->Load("actor_firsteye_cam");

    if constexpr (true /*strstr(Core.Params,"-psp")*/)
        psActorFlags.set(AF_PSP, TRUE);
    else
        psActorFlags.set(AF_PSP, FALSE);

    if (psActorFlags.test(AF_PSP))
    {
        cameras[eacLookAt] = xr_new<CCameraLook2>(this);
        cameras[eacLookAt]->Load("actor_look_cam_psp");
    }
    else
    {
        cameras[eacLookAt] = xr_new<CCameraLook>(this);
        cameras[eacLookAt]->Load("actor_look_cam");
    }
    cameras[eacFreeLook] = xr_new<CCameraLook>(this);
    cameras[eacFreeLook]->Load("actor_free_cam");
    cameras[eacFixedLookAt] = xr_new<CCameraFixedLook>(this);
    cameras[eacFixedLookAt]->Load("actor_look_cam");

    cam_active = eacFirstEye;
    fPrevCamPos = 0.0f;
    vPrevCamDir.set(0.f, 0.f, 1.f);
    fCurAVelocity = 0.0f;
    // эффекторы
    pCamBobbing = 0;

    r_torso.yaw = 0;
    r_torso.pitch = 0;
    r_torso.roll = 0;
    r_torso_tgt_roll = 0;
    r_model_yaw = 0;
    r_model_yaw_delta = 0;
    r_model_yaw_dest = 0;

    b_DropActivated = 0;
    f_DropPower = 0.f;

    m_fRunFactor = 2.f;
    m_fCrouchFactor = 0.2f;
    m_fClimbFactor = 1.f;
    m_fCamHeightFactor = 0.87f;

    m_fFallTime = s_fFallTime;
    m_bAnimTorsoPlayed = false;

    m_pPhysicsShell = nullptr;

    m_fFeelGrenadeRadius = 10.0f;
    m_fFeelGrenadeTime = 1.0f;

    m_holder = nullptr;
    m_holderID = u16(-1);

#ifdef DEBUG
    Device.seqRender.Add(this, REG_PRIORITY_LOW);
#endif

    // разрешить использование пояса в inventory
    inventory().SetBeltUseful(true);

    m_pPersonWeLookingAt = nullptr;
    m_pVehicleWeLookingAt = nullptr;
    m_pObjectWeLookingAt = nullptr;
    pPickup = xr_new<CPickUpManager>(this);

    m_pActorEffector = nullptr;

    SetZoomAimingMode(false);

    m_sDefaultObjAction = nullptr;

    m_fSprintFactor = 4.f;

    m_pUsableObject = nullptr;

    m_anims = xr_new<SActorMotions>();
    m_vehicle_anims = xr_new<SActorVehicleAnims>();
    m_entity_condition = nullptr;
    m_iLastHitterID = u16(-1);
    m_iLastHittingWeaponID = u16(-1);
    m_statistic_manager = nullptr;
    //-----------------------------------------------------------------------------------
    m_memory = xr_new<CActorMemory>(this);
    m_bOutBorder = false;
    m_hit_probability = 1.f;
    m_feel_touch_characters = 0;
    //-----------------------------------------------------------------------------------
    m_dwILastUpdateTime = 0;

    m_location_manager = xr_new<CLocationManager>(this);
    m_block_sprint_counter = 0;

    m_disabled_hitmarks = false;
    m_inventory_disabled = false;
}

CActor::~CActor()
{
    removeFPCam();
    xr_delete(m_location_manager);
    xr_delete(m_memory);
    xr_delete(encyclopedia_registry);
    xr_delete(game_news_registry);
#ifdef DEBUG
    Device.seqRender.Remove(this);
#endif
    // xr_delete(Weapons);
    for (int i = 0; i < eacMaxCam; ++i)
        xr_delete(cameras[i]);

    m_HeavyBreathSnd.destroy();
    m_BloodSnd.destroy();
    m_DangerSnd.destroy();

    xr_delete(m_pActorEffector);

    xr_delete(m_pPhysics_support);

    xr_delete(m_anims);
    xr_delete(m_vehicle_anims);
    xr_delete(pPickup);
}

void CActor::reinit()
{
    character_physics_support()->movement()->CreateCharacter();
    character_physics_support()->movement()->SetPhysicsRefObject(this);
    CEntityAlive::reinit();
    CInventoryOwner::reinit();

    character_physics_support()->in_Init();
    material().reinit();

    m_pUsableObject = nullptr;
    memory().reinit();

    set_input_external_handler(0);
    m_time_lock_accel = 0;
}

void CActor::reload(LPCSTR section)
{
    CEntityAlive::reload(section);
    CInventoryOwner::reload(section);
    material().reload(section);
    CStepManager::reload(section);
    memory().reload(section);
    m_location_manager->reload(section);
}
void set_box(LPCSTR section, CPHMovementControl& mc, u32 box_num)
{
    Fbox bb;
    Fvector vBOX_center, vBOX_size;
    // m_PhysicMovementControl: BOX
    string64 buff, buff1;
    xr_strconcat(buff, "ph_box", _itoa(box_num, buff1, 10), "_center");
    vBOX_center = pSettings->r_fvector3(section, buff);
    xr_strconcat(buff, "ph_box", _itoa(box_num, buff1, 10), "_size");
    vBOX_size = pSettings->r_fvector3(section, buff);
    vBOX_size.y += cammera_into_collision_shift / 2.f;
    bb.set(vBOX_center, vBOX_center);
    bb.grow(vBOX_size);
    mc.SetBox(box_num, bb);
}
void CActor::Load(LPCSTR section)
{
    // Msg						("Loading actor: %s",section);
    inherited::Load(section);
    material().Load(section);
    CInventoryOwner::Load(section);
    m_location_manager->Load(section);

    OnDifficultyChanged();
    //////////////////////////////////////////////////////////////////////////
    ISpatial* self = smart_cast<ISpatial*>(this);
    if (self)
    {
        self->spatial.type |= STYPE_VISIBLEFORAI;
        self->spatial.type &= ~STYPE_REACTTOSOUND;
    }
    //////////////////////////////////////////////////////////////////////////

    // m_PhysicMovementControl: General
    // m_PhysicMovementControl->SetParent		(this);

    /*
    Fbox	bb;Fvector	vBOX_center,vBOX_size;
    // m_PhysicMovementControl: BOX
    vBOX_center= pSettings->r_fvector3	(section,"ph_box2_center"	);
    vBOX_size	= pSettings->r_fvector3	(section,"ph_box2_size"		);
    bb.set	(vBOX_center,vBOX_center); bb.grow(vBOX_size);
    character_physics_support()->movement()->SetBox		(2,bb);

    // m_PhysicMovementControl: BOX
    vBOX_center= pSettings->r_fvector3	(section,"ph_box1_center"	);
    vBOX_size	= pSettings->r_fvector3	(section,"ph_box1_size"		);
    bb.set	(vBOX_center,vBOX_center); bb.grow(vBOX_size);
    character_physics_support()->movement()->SetBox		(1,bb);

    // m_PhysicMovementControl: BOX
    vBOX_center= pSettings->r_fvector3	(section,"ph_box0_center"	);
    vBOX_size	= pSettings->r_fvector3	(section,"ph_box0_size"		);
    bb.set	(vBOX_center,vBOX_center); bb.grow(vBOX_size);
    character_physics_support()->movement()->SetBox		(0,bb);
    */

    //// m_PhysicMovementControl: Foots
    // Fvector	vFOOT_center= pSettings->r_fvector3	(section,"ph_foot_center"	);
    // Fvector	vFOOT_size	= pSettings->r_fvector3	(section,"ph_foot_size"		);
    // bb.set	(vFOOT_center,vFOOT_center); bb.grow(vFOOT_size);
    ////m_PhysicMovementControl->SetFoots	(vFOOT_center,vFOOT_size);

    // m_PhysicMovementControl: Crash speed and mass
    float cs_min = pSettings->r_float(section, "ph_crash_speed_min");
    float cs_max = pSettings->r_float(section, "ph_crash_speed_max");
    float mass = pSettings->r_float(section, "ph_mass");
    character_physics_support()->movement()->SetCrashSpeeds(cs_min, cs_max);
    character_physics_support()->movement()->SetMass(mass);
    if (pSettings->line_exist(section, "stalker_restrictor_radius"))
        character_physics_support()->movement()->SetActorRestrictorRadius(rtStalker, pSettings->r_float(section, "stalker_restrictor_radius"));
    if (pSettings->line_exist(section, "stalker_small_restrictor_radius"))
        character_physics_support()->movement()->SetActorRestrictorRadius(rtStalkerSmall, pSettings->r_float(section, "stalker_small_restrictor_radius"));
    if (pSettings->line_exist(section, "medium_monster_restrictor_radius"))
        character_physics_support()->movement()->SetActorRestrictorRadius(rtMonsterMedium, pSettings->r_float(section, "medium_monster_restrictor_radius"));
    character_physics_support()->movement()->Load(section);

    set_box(section, *character_physics_support()->movement(), 2);
    set_box(section, *character_physics_support()->movement(), 1);
    set_box(section, *character_physics_support()->movement(), 0);

    m_fWalkAccel = pSettings->r_float(section, "walk_accel");
    m_fJumpSpeed = pSettings->r_float(section, "jump_speed");
    m_fRunFactor = pSettings->r_float(section, "run_coef");
    m_fRunBackFactor = pSettings->r_float(section, "run_back_coef");
    m_fWalkBackFactor = pSettings->r_float(section, "walk_back_coef");
    m_fCrouchFactor = pSettings->r_float(section, "crouch_coef");
    m_fClimbFactor = pSettings->r_float(section, "climb_coef");
    m_fSprintFactor = pSettings->r_float(section, "sprint_koef");

    m_fWalk_StrafeFactor = READ_IF_EXISTS(pSettings, r_float, section, "walk_strafe_coef", 1.0f);
    m_fRun_StrafeFactor = READ_IF_EXISTS(pSettings, r_float, section, "run_strafe_coef", 1.0f);

    m_fCamHeightFactor = pSettings->r_float(section, "camera_height_factor");
    character_physics_support()->movement()->SetJumpUpVelocity(m_fJumpSpeed);
    float AirControlParam = pSettings->r_float(section, "air_control_param");
    character_physics_support()->movement()->SetAirControlParam(AirControlParam);

    pPickup->SetPickupRadius(pSettings->r_float(section, "pickup_info_radius"));

    m_fFeelGrenadeRadius = pSettings->r_float(section, "feel_grenade_radius");
    m_fFeelGrenadeTime = pSettings->r_float(section, "feel_grenade_time");
    m_fFeelGrenadeTime *= 1000.0f;

    character_physics_support()->in_Load(section);

    LPCSTR hit_snd_sect = pSettings->r_string(section, "hit_sounds");
    for (int hit_type = 0; hit_type < (int)ALife::eHitTypeMax; ++hit_type)
    {
        LPCSTR hit_name = ALife::g_cafHitType2String((ALife::EHitType)hit_type);
        LPCSTR hit_snds = READ_IF_EXISTS(pSettings, r_string, hit_snd_sect, hit_name, "");
        int cnt = _GetItemCount(hit_snds);
        string128 tmp;
        VERIFY(cnt != 0);
        for (int i = 0; i < cnt; ++i)
        {
            sndHit[hit_type].emplace_back().create(_GetItem(hit_snds, i, tmp), st_Effect, sg_SourceType);
        }
        char buf[256];

        ::Sound->create(sndDie[0], xr_strconcat(buf, *cName(), "\\die0"), st_Effect, SOUND_TYPE_MONSTER_DYING);
        ::Sound->create(sndDie[1], xr_strconcat(buf, *cName(), "\\die1"), st_Effect, SOUND_TYPE_MONSTER_DYING);
        ::Sound->create(sndDie[2], xr_strconcat(buf, *cName(), "\\die2"), st_Effect, SOUND_TYPE_MONSTER_DYING);
        ::Sound->create(sndDie[3], xr_strconcat(buf, *cName(), "\\die3"), st_Effect, SOUND_TYPE_MONSTER_DYING);

        m_HeavyBreathSnd.create(pSettings->r_string(section, "heavy_breath_snd"), st_Effect, SOUND_TYPE_MONSTER_INJURING);
        m_BloodSnd.create(pSettings->r_string(section, "heavy_blood_snd"), st_Effect, SOUND_TYPE_MONSTER_INJURING);
        m_DangerSnd.create(pSettings->r_string(section, "heavy_danger_snd"), st_Effect, SOUND_TYPE_MONSTER_INJURING);
    }

    // SIMP: это, мне кажется, лишнее.
    //if (psActorFlags.test(AF_PSP))
    //    cam_Set(eacLookAt);
    //else
        cam_Set(eacFirstEye);

    // sheduler
    shedule.t_min = shedule.t_max = 1;

    // настройки дисперсии стрельбы
    m_fDispBase = pSettings->r_float(section, "disp_base");
    m_fDispBase = deg2rad(m_fDispBase);

    m_fDispAim = pSettings->r_float(section, "disp_aim");
    m_fDispAim = deg2rad(m_fDispAim);

    m_fDispVelFactor = pSettings->r_float(section, "disp_vel_factor");
    m_fDispAccelFactor = pSettings->r_float(section, "disp_accel_factor");
    m_fDispCrouchFactor = pSettings->r_float(section, "disp_crouch_factor");
    m_fDispCrouchNoAccelFactor = pSettings->r_float(section, "disp_crouch_no_acc_factor");

    LPCSTR default_outfit = READ_IF_EXISTS(pSettings, r_string, section, "default_outfit", 0);
    SetDefaultVisualOutfit(default_outfit);

    invincibility_fire_shield_1st = READ_IF_EXISTS(pSettings, r_string, section, "Invincibility_Shield_1st", 0);
    invincibility_fire_shield_3rd = READ_IF_EXISTS(pSettings, r_string, section, "Invincibility_Shield_3rd", 0);
    //-----------------------------------------
    m_AutoPickUp_AABB = READ_IF_EXISTS(pSettings, r_fvector3, section, "AutoPickUp_AABB", Fvector().set(0.02f, 0.02f, 0.02f));
    m_AutoPickUp_AABB_Offset = READ_IF_EXISTS(pSettings, r_fvector3, section, "AutoPickUp_AABB_offs", Fvector().set(0, 0, 0));

    CStringTable string_table;
    m_sCharacterUseAction = "character_use";
    m_sDeadCharacterUseAction = "dead_character_use";
    m_sDeadCharacterUseOrDragAction = "dead_character_use_or_drag";
    m_sDeadCharacterDontUseAction = "dead_character_dont_use";
    m_sCarCharacterUseAction = "car_character_use";
    m_sInventoryItemUseAction = "inventory_item_use";
    m_sInventoryBoxUseAction = "inventory_box_use";
    //---------------------------------------------------------------------
    m_sHeadShotParticle = READ_IF_EXISTS(pSettings, r_string, section, "HeadShotParticle", 0);

    CurrentHeight = CameraHeight();
}

void CActor::PHHit(SHit& H) { m_pPhysics_support->in_Hit(H, false); }

struct playing_pred
{
    IC bool operator()(ref_sound& s) { return (nullptr != s._feedback()); }
};

void CActor::Hit(SHit* pHDS)
{
    bool b_initiated = pHDS->aim_bullet; // physics strike by poltergeist

    pHDS->aim_bullet = false;

    SHit& HDS = *pHDS;
    if (HDS.hit_type < ALife::eHitTypeBurn || HDS.hit_type >= ALife::eHitTypeMax)
    {
        string256 err;
        xr_sprintf(err, "Unknown/unregistered hit type [%d]", HDS.hit_type);
        R_ASSERT2(0, err);
    }
#ifdef DEBUG
    if (ph_dbg_draw_mask.test(phDbgCharacterControl))
    {
        DBG_OpenCashedDraw();
        Fvector to;
        to.add(Position(), Fvector().mul(HDS.dir, HDS.phys_impulse()));
        DBG_DrawLine(Position(), to, color_xrgb(124, 124, 0));
        DBG_ClosedCashedDraw(500);
    }
#endif // DEBUG

    bool bPlaySound = true;
    if (!g_Alive())
        bPlaySound = false;

    if (!sndHit[HDS.hit_type].empty() && conditions().PlayHitSound(pHDS))
    {
        ref_sound& S = sndHit[HDS.hit_type][Random.randI((u32)sndHit[HDS.hit_type].size())];
        bool b_snd_hit_playing = sndHit[HDS.hit_type].end() != std::find_if(sndHit[HDS.hit_type].begin(), sndHit[HDS.hit_type].end(), playing_pred());

        if (ALife::eHitTypeExplosion == HDS.hit_type)
        {
            if (this == Level().CurrentControlEntity())
            {
                S.set_volume(10.0f);
                if (!m_sndShockEffector)
                {
                    m_sndShockEffector = xr_new<SndShockEffector>();
                    m_sndShockEffector->Start(this, float(S.get_length_sec() * 1000.0f), HDS.damage());
                }
            }
            else
                bPlaySound = false;
        }
        if (bPlaySound && !b_snd_hit_playing)
        {
            Fvector point = Position();
            point.y += CameraHeight();
            S.play_at_pos(this, point);
        }
    }

    // slow actor, only when he gets hit
    m_hit_slowmo = conditions().HitSlowmo(pHDS);

    //---------------------------------------------------------------
    if ((Level().CurrentViewEntity() == this) && (HDS.hit_type == ALife::eHitTypeFireWound))
    {
        CObject* pLastHitter = Level().Objects.net_Find(m_iLastHitterID);
        CObject* pLastHittingWeapon = Level().Objects.net_Find(m_iLastHittingWeaponID);
        HitSector(pLastHitter, pLastHittingWeapon);
    }

    if ((mstate_real & mcSprint) && Level().CurrentControlEntity() == this && conditions().DisableSprint(pHDS))
    {
        bool const is_special_burn_hit_2_self =
            (pHDS->who == this) && (pHDS->boneID == BI_NONE) && ((pHDS->hit_type == ALife::eHitTypeBurn) || (pHDS->hit_type == ALife::eHitTypeLightBurn));
        if (!is_special_burn_hit_2_self)
        {
            mstate_wishful &= ~mcSprint;
        }
    }
    if (!m_disabled_hitmarks)
    {
        bool b_fireWound = (pHDS->hit_type == ALife::eHitTypeFireWound || pHDS->hit_type == ALife::eHitTypeWound_2);
        b_initiated = b_initiated && (pHDS->hit_type == ALife::eHitTypeStrike);

        if (b_fireWound || b_initiated)
            HitMark(HDS.damage(), HDS.dir, HDS.who, HDS.bone(), HDS.p_in_bone_space, HDS.impulse, HDS.hit_type);
    }

    float hit_power = HitArtefactsOnBelt(HDS.damage(), HDS.hit_type);

    if (GodMode())
    {
        HDS.power = 0.0f;
        inherited::Hit(&HDS);
        return;
    }
    else
    {
        HDS.power = hit_power;
        HDS.add_wound = true;
        inherited::Hit(&HDS);
    }
}

void CActor::HitMark(float P, Fvector dir, CObject* who_object, s16 element, Fvector position_in_bone_space, float impulse, ALife::EHitType hit_type_)
{
    // hit marker
    if (/*(hit_type==ALife::eHitTypeFireWound||hit_type==ALife::eHitTypeWound_2) && */
        g_Alive() && Local() && (Level().CurrentEntity() == this))
    {
        HUD().HitMarked(0, P, dir);

        CEffectorCam* ce = Cameras().GetCamEffector((ECamEffectorType)effFireHit);
        if (ce)
            return;

        int id = -1;
        Fvector cam_pos, cam_dir, cam_norm;
        cam_Active()->Get(cam_pos, cam_dir, cam_norm);
        cam_dir.normalize_safe();
        dir.normalize_safe();

        float ang_diff = angle_difference(cam_dir.getH(), dir.getH());
        Fvector cp;
        cp.crossproduct(cam_dir, dir);
        bool bUp = (cp.y > 0.0f);

        Fvector cross;
        cross.crossproduct(cam_dir, dir);
        VERIFY(ang_diff >= 0.0f && ang_diff <= PI);

        float _s1 = PI_DIV_8;
        float _s2 = _s1 + PI_DIV_4;
        float _s3 = _s2 + PI_DIV_4;
        float _s4 = _s3 + PI_DIV_4;

        if (ang_diff <= _s1)
        {
            id = 2;
        }
        else if (ang_diff > _s1 && ang_diff <= _s2)
        {
            id = (bUp) ? 5 : 7;
        }
        else if (ang_diff > _s2 && ang_diff <= _s3)
        {
            id = (bUp) ? 3 : 1;
        }
        else if (ang_diff > _s3 && ang_diff <= _s4)
        {
            id = (bUp) ? 4 : 6;
        }
        else if (ang_diff > _s4)
        {
            id = 0;
        }
        else
        {
            VERIFY(0);
        }

        string64 sect_name;
        xr_sprintf(sect_name, "effector_fire_hit_%d", id);
        AddEffector(this, effFireHit, sect_name, P * 0.001f);

    } // if hit_type
}

void CActor::HitSignal(float perc, Fvector& vLocalDir, CObject* who, s16 element)
{
    if (g_Alive())
    {
        // check damage bone
        Fvector D;
        XFORM().transform_dir(D, vLocalDir);

        float yaw, pitch;
        D.getHP(yaw, pitch);
        IRenderVisual* pV = Visual();
        auto* tpKinematics = smart_cast<IKinematicsAnimated*>(pV);
        auto* pK = smart_cast<IKinematics*>(pV);
        VERIFY(tpKinematics);
#pragma todo("Dima to Dima : forward-back bone impulse direction has been determined incorrectly!")
        MotionID motion_ID =
            m_anims->m_normal.m_damage[iFloor(pK->LL_GetBoneInstance(element).get_param(1) + (angle_difference(r_model_yaw + r_model_yaw_delta, yaw) <= PI_DIV_2 ? 0 : 1))];
        float power_factor = perc / 100.f;
        clamp(power_factor, 0.f, 1.f);
        VERIFY(motion_ID.valid());
        tpKinematics->PlayFX(motion_ID, power_factor);
    }
}
void start_tutorial(LPCSTR name);
void CActor::Die(CObject* who)
{
#ifdef DEBUG
    Msg("--- Actor [%s] dies !", this->Name());
#endif // #ifdef DEBUG
    inherited::Die(who);

    u16 I = inventory().FirstSlot();
    u16 E = inventory().LastSlot();

    for (; I <= E; ++I)
    {
        PIItem item_in_slot = inventory().ItemFromSlot(I);
        if (I == inventory().GetActiveSlot())
        {
            if (item_in_slot)
            {
                CGrenade* grenade = smart_cast<CGrenade*>(item_in_slot);
                if (grenade)
                    grenade->DropGrenade();
                else
                    item_in_slot->SetDropManual(TRUE);
            };
            continue;
        }
        else
        {
            auto* pOutfit = smart_cast<CCustomOutfit*>(item_in_slot);
            if (pOutfit)
                continue;
        };
        if (item_in_slot)
            inventory().Ruck(item_in_slot);
    };

    ///!!! чистка пояса
    TIItemContainer& l_blist = inventory().m_belt;
    while (!l_blist.empty())
        inventory().Ruck(l_blist.front());

    ::Sound->play_at_pos(sndDie[Random.randI(SND_DIE_COUNT)], this, Position());

    m_HeavyBreathSnd.stop();
    m_BloodSnd.stop();
    m_DangerSnd.stop();

    cam_Set(eacFreeLook);
    CurrentGameUI()->HideShownDialogs();
    start_tutorial("game_over");

    mstate_wishful &= ~mcAnyMove;
    mstate_real &= ~mcAnyMove;

    xr_delete(m_sndShockEffector);
}

void CActor::SwitchOutBorder(bool new_border_state)
{
    if (new_border_state)
        callback(GameObject::eExitLevelBorder)(lua_game_object());
    else
        callback(GameObject::eEnterLevelBorder)(lua_game_object());

    m_bOutBorder = new_border_state;
}

void CActor::g_Physics(Fvector& _accel, float jump, float dt)
{
    // Correct accel
    Fvector accel;
    accel.set(_accel);
    m_hit_slowmo -= dt;
    if (m_hit_slowmo < 0)
        m_hit_slowmo = 0.f;

    accel.mul(1.f - m_hit_slowmo);

    if (g_Alive())
    {
        if (mstate_real & mcClimb && !cameras[eacFirstEye]->bClampYaw)
            accel.set(0.f, 0.f, 0.f);
        character_physics_support()->movement()->Calculate(accel, cameras[cam_active]->vDirection, 0, jump, dt, false);
        bool new_border_state = character_physics_support()->movement()->isOutBorder();
        if (m_bOutBorder != new_border_state && Level().CurrentControlEntity() == this)
        {
            SwitchOutBorder(new_border_state);
        }
#ifdef DEBUG
        if (!psActorFlags.test(AF_NO_CLIP))
            character_physics_support()->movement()->GetPosition(Position());
#else // DEBUG
        character_physics_support()->movement()->GetPosition(Position());
#endif // DEBUG
        character_physics_support()->movement()->bSleep = false;
    }

    if (Local() && g_Alive())
    {
        if (character_physics_support()->movement()->gcontact_Was)
            Cameras().AddCamEffector(xr_new<CEffectorFall>(character_physics_support()->movement()->gcontact_Power));

        if (!fis_zero(character_physics_support()->movement()->gcontact_HealthLost))
        {
            VERIFY(character_physics_support());
            VERIFY(character_physics_support()->movement());
            ICollisionDamageInfo* di = character_physics_support()->movement()->CollisionDamageInfo();
            VERIFY(di);
            bool b_hit_initiated = di->GetAndResetInitiated();
            Fvector hdir;
            di->HitDir(hdir);
            SetHitInfo(this, nullptr, 0, Fvector().set(0, 0, 0), hdir);
            if (Level().CurrentControlEntity() == this)
            {
                SHit HDS = SHit(character_physics_support()->movement()->gcontact_HealthLost,
                                hdir, di->DamageInitiator(), character_physics_support()->movement()->ContactBone(), di->HitPos(), 0.f, di->HitType(), 0.0f, b_hit_initiated);

                NET_Packet l_P;
                HDS.GenHeader(GE_HIT, ID());
                HDS.whoID = di->DamageInitiator()->ID();
                HDS.weaponID = di->DamageInitiator()->ID();
                HDS.Write_Packet(l_P);

                u_EventSend(l_P);
            }
        }
    }
}

float g_fov = 75.0f;

#pragma todo("Добавить огсе систему зума? вроде б нужна для того чтоб кратность прицелов не зависила то ли от фова то ли от худфова, но надо под нее перенастраивать все прицелы. Пока наверное не надо  https://github.com/search?q=repo%3AOGSR%2FOGSR_Engine_private+ogse_wpn_zoom_system&type=code")

float CActor::currentFOV()
{
    const auto pWeapon = smart_cast<CWeapon*>(inventory().ActiveItem());

    if (eacFreeLook != cam_active && pWeapon && pWeapon->IsZoomed() && (!pWeapon->UseScopeTexture() || (!pWeapon->IsRotatingToZoom() && pWeapon->UseScopeTexture())))
    {
        return pWeapon->GetZoomFactor() * (0.75f);
    }
    else
    {
        return g_fov;
    }
}

bool Is3dssZoomed{};

void CActor::UpdateCL()
{
    UpdateInventoryOwner(Device.dwTimeDelta);
    UpdateCarUse();

    if (m_feel_touch_characters > 0)
    {
        for (auto & it : feel_touch)
        {
            auto* sh = smart_cast<CPhysicsShellHolder*>(it);
            if (sh && sh->character_physics_support())
            {
                sh->character_physics_support()->movement()->UpdateObjectBox(character_physics_support()->movement()->PHCharacter());
            }
        }
    }

    m_snd_noise -= 0.3f * Device.fTimeDelta;

    VERIFY2(_valid(renderable.xform), *cName());
    inherited::UpdateCL();
    VERIFY2(_valid(renderable.xform), *cName());
    m_pPhysics_support->in_UpdateCL();
    VERIFY2(_valid(renderable.xform), *cName());

    Visual()->dcast_PKinematics()->CalculateBones(TRUE);

    if (g_Alive())
        PickupModeUpdate();

    PickupModeUpdate_COD();

    if (Level().CurrentEntity() && this->ID() == Level().CurrentEntity()->ID())
    {
        psHUD_Flags.set(HUD_CROSSHAIR_RT2, true);
        psHUD_Flags.set(HUD_DRAW_RT, true);
    }

    SetZoomAimingMode(false);

    Is3dssZoomed = false;

    if (CWeapon* pWeapon = smart_cast<CWeapon*>(inventory().ActiveItem()))
    {
        if (pWeapon->IsZoomed())
        {
            float full_fire_disp = pWeapon->GetFireDispersion(true);

            auto* S = smart_cast<CEffectorZoomInertion*>(Cameras().GetCamEffector(eCEZoom));
            if (S)
                S->SetParams(full_fire_disp);

            SetZoomAimingMode(true);

            Is3dssZoomed = !pWeapon->IsRotatingToZoom() && pWeapon->Is3dssEnabled();
        }

        if (Level().CurrentEntity() && this->ID() == Level().CurrentEntity()->ID())
        {
            float fire_disp_full = pWeapon->GetFireDispersion(true, true);
            m_fdisp_controller.SetDispertion(fire_disp_full);

            fire_disp_full = m_fdisp_controller.GetCurrentDispertion();

            HUD().SetCrosshairDisp(fire_disp_full, 0.02f);
            HUD().ShowCrosshair(pWeapon->use_crosshair());
#ifdef DEBUG
            HUD().SetFirstBulletCrosshairDisp(pWeapon->GetFirstBulletDisp());
#endif

            psHUD_Flags.set(HUD_CROSSHAIR_RT2, pWeapon->show_crosshair());
            psHUD_Flags.set(HUD_DRAW_RT, pWeapon->show_indicators());

            // Обновляем информацию об оружии в шейдерах
#pragma todo("SIMP: Если будет странно работать, заменить 4 параметр на дедов вариант")
            shader_exports.set_hud_params(Fvector4{pWeapon->GetZRotatingFactor(), pWeapon->CurrentZoomFactor(), pWeapon->GetLastHudFov(), pWeapon->CurrentZoomFactor()});
        }
    }
    else
    {
        if (Level().CurrentEntity() && this->ID() == Level().CurrentEntity()->ID())
        {
            HUD().SetCrosshairDisp(0.f);
            HUD().ShowCrosshair(false);

            // Очищаем информацию об оружии в шейдерах
            shader_exports.set_hud_params({});
        }
    }

    UpdateDof();

    UpdateDefferedMessages();

    if (g_Alive())
        CStepManager::update(this == Level().CurrentViewEntity());

    spatial.type |= STYPE_REACTTOSOUND;

    if (m_sndShockEffector)
    {
        if (this == Level().CurrentViewEntity())
        {
            m_sndShockEffector->Update();

            if (!m_sndShockEffector->InWork() || !g_Alive())
                xr_delete(m_sndShockEffector);
        }
        else
            xr_delete(m_sndShockEffector);
    }
    Fmatrix trans;
    if (cam_Active() == cam_FirstEye())
    {
        Cameras().hud_camera_Matrix(trans);
    }
    else
        Cameras().camera_Matrix(trans);

    if (IsFocused())
    {
        trans.c.sub(Device.vCameraPosition);
        g_player_hud->update(trans);
    }

    {
        float outfit_cond{-1.f}, wpn_cond{-1.f};
        if (auto outfit = inventory().ItemFromSlot(OUTFIT_SLOT))
            outfit_cond = outfit->GetCondition();
        if (auto wpn = inventory().ActiveItem())
            wpn_cond = wpn->GetCondition();
        shader_exports.set_actor_params(Fvector{this->conditions().GetHealth(), outfit_cond, wpn_cond});
    }

    // Обновление позиции актора для коллизии с травой/кустами
    // Не знаю что лучше использовать - позицию камеры или актора. Вроде для травы с позицией актора получше выглядит. Для кустов - не понятно, что лучше.
    g_pGamePersistent->GrassBendersSetActor(ps_ssfx_grass_interactive.x > 0.f ? &Position() : nullptr);
}

void CActor::UpdateDof()
{
    bool want_zoom{}, want_reload{};

    const bool is_view_entity = this == Level().CurrentViewEntity();
    if (is_view_entity && g_Alive() && !Holder() && active_cam() == eacFirstEye)
    {
        // Берём только активное оружие в руках актора. Как только оно пропало из рук (выкинули, удалили, убрали в слот,
        // взяли другое) - желания пропадают и эффект гаснет с последними запомненными параметрами.
        if (auto* wpn = smart_cast<CWeapon*>(inventory().ActiveItem()); wpn && wpn->H_Parent() == this)
        {
            m_dof_zoom_params = wpn->GetDofZoomParams();
            m_dof_reload_params = wpn->GetDofReloadParams();
            m_dof_transition_time = std::max(wpn->GetDofTransitionTime(), EPS_L);

            want_zoom = psActorFlags.test(AF_DOF_ZOOM) && wpn->IsZoomed() && !wpn->UseScopeTexture();
            want_reload = psActorFlags.test(AF_DOF_RELOAD) && wpn->GetState() == CWeapon::eReload;
        }
    }

    if (!m_dof_active && !want_zoom && !want_reload)
        return; // ничего не включено - не трогаем shader_exports (их могут выставлять скрипты через level.set_dof_params)

    const float step = Device.fTimeDelta / m_dof_transition_time;
    m_dof_zoom_effect = std::clamp(m_dof_zoom_effect + (want_zoom ? step : -step), 0.f, 1.f);
    m_dof_reload_effect = std::clamp(m_dof_reload_effect + (want_reload ? step : -step), 0.f, 1.f);

    if (fis_zero(m_dof_zoom_effect) && fis_zero(m_dof_reload_effect) && !want_zoom && !want_reload)
    {
        ResetDof();
        return;
    }

    Fvector4 zoom, reload;
    zoom.mul(m_dof_zoom_params, m_dof_zoom_effect);
    reload.mul(m_dof_reload_params, m_dof_reload_effect);
    shader_exports.set_dof_params(std::max(zoom.x, reload.x), std::max(zoom.y, reload.y), std::max(zoom.z, reload.z), std::max(zoom.w, reload.w));
    m_dof_active = true;
}

void CActor::ResetDof()
{
    m_dof_zoom_effect = 0.f;
    m_dof_reload_effect = 0.f;

    if (m_dof_active)
    {
        shader_exports.set_dof_params(0.f, 0.f, 0.f, 0.f);
        m_dof_active = false;
    }
}

float NET_Jump = 0;
void CActor::set_state_box(u32 mstate)
{
    if (mstate & mcCrouch)
    {
        if (isActorAccelerated(mstate_real, IsZoomAimingMode()))
            character_physics_support()->movement()->ActivateBox(1, true);
        else
            character_physics_support()->movement()->ActivateBox(2, true);
    }
    else
        character_physics_support()->movement()->ActivateBox(0, true);
}

void CActor::shedule_Update(u32 DT)
{
    setSVU(true);

    //if (IsFocused())
    {
        BOOL bHudView = HUDview();
        if (bHudView)
        {
            CInventoryItem* pInvItem = inventory().ActiveItem();
            if (pInvItem)
            {
                CHudItem* pHudItem = smart_cast<CHudItem*>(pInvItem);
                if (pHudItem)
                {
                    if (pHudItem->IsHidden())
                    {
                        g_player_hud->detach_item(pHudItem);
                    }
                    else
                    {
                        g_player_hud->attach_item(pHudItem);
                    }
                }
            }
            else
            {
                g_player_hud->detach_item_idx(0);
                // Msg("---No active item in inventory(), item 0 detached.");
            }
        }
        else
        {
            g_player_hud->detach_all_items();
            // Msg("---No hud view found, all items detached.");
        }
    }

    if (/*m_holder ||*/ !getEnabled() || !Ready())
    {
        m_sDefaultObjAction = nullptr;
        inherited::shedule_Update(DT);
        return;
    }

    if (m_holder)
        m_holder->UpdateEx(currentFOV());

    Device.Statistic->cam_Update.Begin();
    cam_Update(float(Device.dwTimeDelta) / 1000.0f, currentFOV());
    Device.Statistic->cam_Update.End();

    Device.OnCameraUpdated(true);

    //
    clamp(DT, 0u, 100u);
    float dt = float(DT) / 1000.f;

    // Check controls, create accel, prelimitary setup "mstate_real"

    if (Level().CurrentControlEntity() == this && !m_holder)
    {
        g_cl_CheckControls(mstate_wishful, NET_SavedAccel, NET_Jump, dt);
        g_cl_Orientate(mstate_real, dt);
        g_Orientate(mstate_real, dt);

        g_Physics(NET_SavedAccel, NET_Jump, dt);

        g_cl_ValidateMState(dt, mstate_wishful);
        g_SetAnimation(mstate_real);

        // Check for game-contacts
        Fvector C;
        float R;
        // m_PhysicMovementControl->GetBoundingSphere	(C,R);

        Center(C);
        R = Radius();
        feel_touch_update(C, R);
        Feel_Grenade_Update(m_fFeelGrenadeRadius);

        // Dropping
        if (b_DropActivated)
        {
            f_DropPower += dt * 0.1f;
            clamp(f_DropPower, 0.f, 1.f);
        }
        else
        {
            f_DropPower = 0.f;
        }

        mstate_wishful &= ~mcAccel;
        mstate_wishful &= ~mcLStrafe;
        mstate_wishful &= ~mcRStrafe;
        mstate_wishful &= ~mcLLookout;
        mstate_wishful &= ~mcRLookout;
        mstate_wishful &= ~mcFwd;
        mstate_wishful &= ~mcBack;
        if (!psActorFlags.test(AF_CROUCH_TOGGLE))
            mstate_wishful &= ~mcCrouch;
    }
    else if (!m_holder)
    {
        // Этот код не должен быть взван
        R_ASSERT(0);
    }
    /*
        if (this == Level().CurrentViewEntity() && !m_holder)
        {
            UpdateMotionIcon		(mstate_real);
        };
    */
    NET_Jump = 0;

    inherited::shedule_Update(DT);

    // эффектор включаемый при ходьбе
    if (!m_holder)
    {
        if (!pCamBobbing)
        {
            pCamBobbing = xr_new<CEffectorBobbing>();
            Cameras().AddCamEffector(pCamBobbing);
        }
        pCamBobbing->SetState(mstate_real, conditions().IsLimping(), IsZoomAimingMode());
    }

    // звук тяжелого дыхания при уталости и хромании
    if (this == Level().CurrentControlEntity())
    {
        if (conditions().IsLimping() && g_Alive() && !psActorFlags.test(AF_GODMODE_RT))
        {
            if (!m_HeavyBreathSnd._feedback())
            {
                m_HeavyBreathSnd.play_at_pos(this, Fvector().set(0, ACTOR_HEIGHT, 0), sm_Looped | sm_2D);
            }
            else
            {
                m_HeavyBreathSnd.set_position(Fvector().set(0, ACTOR_HEIGHT, 0));
            }
        }
        else if (m_HeavyBreathSnd._feedback())
        {
            m_HeavyBreathSnd.stop();
        }

        // -------------------------------
        float bs = conditions().BleedingSpeed();
        if (bs > 0.6f)
        {
            Fvector snd_pos;
            snd_pos.set(0, ACTOR_HEIGHT, 0);
            if (!m_BloodSnd._feedback())
                m_BloodSnd.play_at_pos(this, snd_pos, sm_Looped | sm_2D);
            else
                m_BloodSnd.set_position(snd_pos);

            float v = bs + 0.25f;

            m_BloodSnd.set_volume(v);
        }
        else
        {
            if (m_BloodSnd._feedback())
                m_BloodSnd.stop();
        }

        if (!g_Alive() && m_BloodSnd._feedback())
            m_BloodSnd.stop();
        // -------------------------------
        bs = conditions().GetZoneDanger();
        if (bs > 0.1f)
        {
            Fvector snd_pos;
            snd_pos.set(0, ACTOR_HEIGHT, 0);
            if (!m_DangerSnd._feedback())
                m_DangerSnd.play_at_pos(this, snd_pos, sm_Looped | sm_2D);
            else
                m_DangerSnd.set_position(snd_pos);

            float v = bs + 0.25f;
            //			Msg( "bs            = %.2f", bs );

            m_DangerSnd.set_volume(v);
        }
        else
        {
            if (m_DangerSnd._feedback())
                m_DangerSnd.stop();
        }

        if (!g_Alive() && m_DangerSnd._feedback())
            m_DangerSnd.stop();
    }

    // если в режиме HUD, то сама модель актера не рисуется
    // in a car with a driver seat the body stays visible in first person too (the hands on the wheel), only the head is hidden: the camera is in it
    CCar* car = smart_cast<CCar*>(m_holder);
    const bool body_in_car = car && car->HasDriverPlace() && psActorFlags.test(AF_CAR_DRIVER_HANDS);
    const bool hud_view = body_in_car ? false : (m_holder ? m_holder->HUDView() : cam_active == eacFirstEye);
    setVisible(!character_physics_support()->IsRemoved() && !hud_view);
    SetHeadHidden(body_in_car && car->HUDView());

    // что актер видит перед собой
    collide::rq_result& RQ = HUD().GetCurrentRayQuery();
    // auto active_hud = smart_cast<CHudItem*>(inventory().ActiveItem());
    const bool can_use = true; //! active_hud || active_hud->GetState() == CHudItem::eIdle || !Core.Features.test(xrCore::Feature::busy_actor_restrictions);

    if (can_use && !input_external_handler_installed() && !m_holder && RQ.O && RQ.O->getVisible() && RQ.range < 2.0f)
    {
        m_pObjectWeLookingAt = smart_cast<CGameObject*>(RQ.O);

        CGameObject* game_object = smart_cast<CGameObject*>(RQ.O);
        m_pUsableObject = smart_cast<CUsableScriptObject*>(game_object);
        m_pInvBoxWeLookingAt = smart_cast<CInventoryBox*>(game_object); // stashes only: a car opens its trunk in CCar::Use
        m_pPersonWeLookingAt = smart_cast<CInventoryOwner*>(game_object);
        m_pVehicleWeLookingAt = smart_cast<CHolderCustom*>(game_object);
        CEntityAlive* pEntityAlive = smart_cast<CEntityAlive*>(game_object);

        {
            if (m_pUsableObject && m_pUsableObject->tip_text())
            {
                m_sDefaultObjAction = CStringTable().translate(m_pUsableObject->tip_text());
            }
            else
            {
                if (m_pPersonWeLookingAt && pEntityAlive->g_Alive() && m_pPersonWeLookingAt->IsTalkEnabled())
                {
                    m_sDefaultObjAction = m_sCharacterUseAction;
                }
                else if (pEntityAlive && !pEntityAlive->g_Alive())
                {
                    if (m_pPersonWeLookingAt && m_pPersonWeLookingAt->deadbody_closed_status())
                    {
                        m_sDefaultObjAction = m_sDeadCharacterDontUseAction;
                    }
                    else
                    {
                        bool b_allow_drag = !!pSettings->line_exist("ph_capture_visuals", pEntityAlive->cNameVisual());
                        if (b_allow_drag)
                        {
                            m_sDefaultObjAction = m_sDeadCharacterUseOrDragAction;
                        }
                        else if (pEntityAlive->cast_inventory_owner())
                        {
                            m_sDefaultObjAction = m_sDeadCharacterUseAction;
                        }
                    } // m_pPersonWeLookingAt
                }
                else if (m_pVehicleWeLookingAt)
                {
                    // a car: the door, hood or trunk looked at (a tap of use), getting in (holding it)
                    CCar* car = smart_cast<CCar*>(m_pVehicleWeLookingAt);
                    m_sDefaultObjAction = car ? car->UseTip(car->RayBone(Device.vCameraPosition, Device.vCameraDirection, 3.f), Position()) : *m_sCarCharacterUseAction;
                }
                else if (m_pObjectWeLookingAt && m_pObjectWeLookingAt->cast_inventory_item() && m_pObjectWeLookingAt->cast_inventory_item()->CanTake())
                {
                    m_sDefaultObjAction = m_sInventoryItemUseAction;
                }
                else
                {
                    m_sDefaultObjAction = nullptr;
                }
            }
        }
    }
    else
    {
        m_pPersonWeLookingAt = nullptr;
        m_sDefaultObjAction = nullptr;
        m_pUsableObject = nullptr;
        m_pObjectWeLookingAt = nullptr;
        m_pVehicleWeLookingAt = nullptr;
        m_pInvBoxWeLookingAt = nullptr;
    }

    //	UpdateSleep									();

    // для свойст артефактов, находящихся на поясе
    UpdateArtefactsOnBeltAndOutfit();
    if (!m_holder)
        m_pPhysics_support->in_shedule_Update(DT);
}

void CActor::renderable_Render(u32 context_id, IRenderable* root)
{
    // in a car in first person the body is drawn with the near projection, as the car (CCar::renderable_Render): with the normal one the
    // cabin's compressed depth hid it all (only its shadow showed) and the normal near plane cut the shoulders when the head turned
    CCar* car = smart_cast<CCar*>(m_holder);
    root->renderable_ForceNearProjection(car && car->HasDriverPlace() && psActorFlags.test(AF_CAR_DRIVER_HANDS) && car->HUDView());

    inherited::renderable_Render(context_id, root);

    if (!m_holder && !character_physics_support()->IsRemoved())
    {
        CInventoryOwner::renderable_Render(context_id, root);
    }
}

BOOL CActor::renderable_ShadowReceive()
{
    if (m_holder || character_physics_support()->IsRemoved())
        return FALSE;

    return TRUE;
}

void CActor::g_PerformDrop()
{
    b_DropActivated = FALSE;

    PIItem pItem = inventory().ActiveItem();
    if (!pItem || pItem->IsQuestItem())
        return;

    u16 s = inventory().GetActiveSlot();
    if (inventory().SlotIsPersistent(s))
        return;

    pItem->SetDropManual(TRUE);
}

bool CActor::use_default_throw_force()
{
    if (!g_Alive())
        return false;

    return true;
}

float CActor::missile_throw_force() { return 0.f; }

void CActor::initFPCam()
{
    if (!m_FPCam)
    {
        m_FPCam = xr_new<CFPCamEffector>();
        Cameras().AddCamEffector(m_FPCam);
    }
}

void CActor::removeFPCam()
{
    if (m_FPCam)
    {
        if (m_pActorEffector)
            Cameras().RemoveCamEffector(m_FPCam);
        else
            xr_delete(m_FPCam);
        m_FPCam = nullptr;
    }
}

#ifdef DEBUG
extern BOOL g_ShowAnimationInfo;
#endif // DEBUG
// HUD

void CActor::OnHUDDraw(CCustomHUD* hud, u32 context_id, IRenderable* root)
{
    // R_ASSERT(IsFocused());
    if (!m_FPCam || m_FPCam->hudEnabled)
        g_player_hud->render_hud(context_id, root);

#if 0 // ndef NDEBUG
	if (Level().CurrentControlEntity() == this && g_ShowAnimationInfo)
	{
		string128 buf;
		UI().Font().pFontStat->SetColor	(0xffffffff);
		UI().Font().pFontStat->OutSet		(170,530);
		UI().Font().pFontStat->OutNext	("Position:      [%3.2f, %3.2f, %3.2f]",VPUSH(Position()));
		UI().Font().pFontStat->OutNext	("Velocity:      [%3.2f, %3.2f, %3.2f]",VPUSH(m_PhysicMovementControl->GetVelocity()));
		UI().Font().pFontStat->OutNext	("Vel Magnitude: [%3.2f]",m_PhysicMovementControl->GetVelocityMagnitude());
		UI().Font().pFontStat->OutNext	("Vel Actual:    [%3.2f]",m_PhysicMovementControl->GetVelocityActual());
		switch (m_PhysicMovementControl->Environment())
		{
		case CPHMovementControl::peOnGround:	xr_strcpy(buf,"ground");			break;
		case CPHMovementControl::peInAir:		xr_strcpy(buf,"air");				break;
		case CPHMovementControl::peAtWall:		xr_strcpy(buf,"wall");				break;
		}
		UI().Font().pFontStat->OutNext	(buf);

		if (IReceived != 0)
		{
			float Size = 0;
			Size = UI().Font().pFontStat->GetSize();
			UI().Font().pFontStat->SetSize(Size*2);
			UI().Font().pFontStat->SetColor	(0xffff0000);
			UI().Font().pFontStat->OutNext ("Input :		[%3.2f]", ICoincidenced/IReceived * 100.0f);
			UI().Font().pFontStat->SetSize(Size);
		};
	};
#endif
}

void CActor::RenderIndicator(Fvector dpos, float r1, float r2, const ui_shader& IndShader)
{
    if (!g_Alive())
        return;

    UIRender->StartPrimitive(4, IUIRender::ptTriStrip, IUIRender::pttLIT);

    CBoneInstance& BI = smart_cast<IKinematics*>(Visual())->LL_GetBoneInstance(u16(m_head));
    Fmatrix M;
    smart_cast<IKinematics*>(Visual())->CalculateBones();
    M.mul(XFORM(), BI.mTransform);

    Fvector pos = M.c;
    pos.add(dpos);
    const Fvector& T = Device.vCameraTop;
    const Fvector& R = Device.vCameraRight;
    Fvector Vr, Vt;
    Vr.x = R.x * r1;
    Vr.y = R.y * r1;
    Vr.z = R.z * r1;
    Vt.x = T.x * r2;
    Vt.y = T.y * r2;
    Vt.z = T.z * r2;

    Fvector a, b, c, d;
    a.sub(Vt, Vr);
    b.add(Vt, Vr);
    c.invert(a);
    d.invert(b);

    UIRender->PushPoint(d.x + pos.x, d.y + pos.y, d.z + pos.z, 0xffffffff, 0.f, 1.f);
    UIRender->PushPoint(a.x + pos.x, a.y + pos.y, a.z + pos.z, 0xffffffff, 0.f, 0.f);
    UIRender->PushPoint(c.x + pos.x, c.y + pos.y, c.z + pos.z, 0xffffffff, 1.f, 1.f);
    UIRender->PushPoint(b.x + pos.x, b.y + pos.y, b.z + pos.z, 0xffffffff, 1.f, 0.f);
    // pv->set         (d.x+pos.x,d.y+pos.y,d.z+pos.z, 0xffffffff, 0.f,1.f);        pv++;
    // pv->set         (a.x+pos.x,a.y+pos.y,a.z+pos.z, 0xffffffff, 0.f,0.f);        pv++;
    // pv->set         (c.x+pos.x,c.y+pos.y,c.z+pos.z, 0xffffffff, 1.f,1.f);        pv++;
    // pv->set         (b.x+pos.x,b.y+pos.y,b.z+pos.z, 0xffffffff, 1.f,0.f);        pv++;
    //  render
    // dwCount 				= u32(pv-pv_start);
    // RCache.Vertex.Unlock	(dwCount,hFriendlyIndicator->vb_stride);

    UIRender->CacheSetXformWorld(Fidentity);
    // RCache.set_xform_world		(Fidentity);
    UIRender->SetShader(*IndShader);
    // RCache.set_Shader			(IndShader);
    // RCache.set_Geometry			(hFriendlyIndicator);
    // RCache.Render	   			(D3DPT_TRIANGLESTRIP,dwOffset,0, dwCount, 0, 2);
    UIRender->FlushPrimitive();
};

static float mid_size = 0.097f;
static float fontsize = 15.0f;
static float upsize = 0.33f;
void CActor::RenderText(LPCSTR Text, Fvector dpos, float* pdup, u32 color)
{
    if (!g_Alive())
        return;

    CBoneInstance& BI = smart_cast<IKinematics*>(Visual())->LL_GetBoneInstance(u16(m_head));
    Fmatrix M;
    smart_cast<IKinematics*>(Visual())->CalculateBones();
    M.mul(XFORM(), BI.mTransform);
    //------------------------------------------------
    Fvector v0, v1;
    v0.set(M.c);
    v1.set(M.c);
    Fvector T = Device.vCameraTop;
    v1.add(T);

    Fvector v0r, v1r;
    Device.mFullTransform.transform(v0r, v0);
    Device.mFullTransform.transform(v1r, v1);
    float size = v1r.distance_to(v0r);
    CGameFont* pFont = UI().Font().pFontArial14;
    if (!pFont)
        return;
    //	float OldFontSize = pFont->GetHeight	();
    float delta_up = 0.0f;
    if (size < mid_size)
        delta_up = upsize;
    else
        delta_up = upsize * (mid_size / size);
    dpos.y += delta_up;
    if (size > mid_size)
        size = mid_size;
    //	float NewFontSize = size/mid_size * fontsize;
    //------------------------------------------------
    M.c.y += dpos.y;

    Fvector4 v_res;
    Device.mFullTransform.transform(v_res, M.c);

    if (v_res.z < 0 || v_res.w < 0)
        return;
    if (v_res.x < -1.f || v_res.x > 1.f || v_res.y < -1.f || v_res.y > 1.f)
        return;

    float x = (1.f + v_res.x) / 2.f * (Device.dwWidth);
    float y = (1.f - v_res.y) / 2.f * (Device.dwHeight);

    pFont->SetAligment(CGameFont::alCenter);
    pFont->SetColor(color);
    //	pFont->SetHeight	(NewFontSize);
    pFont->Out(x, y, Text);
    //-------------------------------------------------
    //	pFont->SetHeight(OldFontSize);
    *pdup = delta_up;
};

void CActor::SetPhPosition(const Fmatrix& transform)
{
    if (!m_pPhysicsShell)
    {
        character_physics_support()->movement()->SetPosition(transform.c);
    }
    // else m_phSkeleton->S
}

void CActor::ForceTransform(const Fmatrix& m)
{
    Fvector xyz;
    m.getHPB(xyz);
    cam_Active()->Set(-xyz.x, -xyz.y, -xyz.z);
    character_physics_support()->ForceTransform(m);
}

void CActor::ForceTransformAndDirection(const Fmatrix& m)
{
    Fvector xyz;
    m.getHPB(xyz);

    ForceTransform(m);
    cam_Active()->Set(-xyz.x, -xyz.y, -xyz.z);
}

float CActor::Radius() const
{
    float R = inherited::Radius();
    CWeapon* W = smart_cast<CWeapon*>(inventory().ActiveItem());
    if (W)
        R += W->Radius();
    return R;
}

bool CActor::use_bolts() const { return CInventoryOwner::use_bolts(); };

int g_iCorpseRemove = 1;

bool CActor::NeedToDestroyObject() const { return false; }

ALife::_TIME_ID CActor::TimePassedAfterDeath() const
{
    if (!g_Alive())
        return Level().timeServer() - GetLevelDeathTime();
    else
        return 0;
}

void CActor::OnItemTake(CInventoryItem* inventory_item)
{
    CInventoryOwner::OnItemTake(inventory_item);
}

void CActor::OnItemDrop(CInventoryItem* inventory_item, bool just_before_destroy)
{
    CInventoryOwner::OnItemDrop(inventory_item, just_before_destroy);

    CWeapon* weapon = smart_cast<CWeapon*>(inventory_item);
    CCustomOutfit* outfit = smart_cast<CCustomOutfit*>(inventory_item);

    if (outfit && inventory_item->m_ItemCurrPlace.type == eItemPlaceSlot)
    {
        outfit->ApplySkinModel(this, false, false);
    }

    if (weapon && inventory_item->m_ItemCurrPlace.type == eItemPlaceSlot)
    {
        weapon->OnZoomOut();

        if (weapon->GetRememberActorNVisnStatus())
            weapon->EnableActorNVisnAfterZoom();
    }

    if (!just_before_destroy && inventory_item->BaseSlot() == GRENADE_SLOT && nullptr == inventory().ItemFromSlot(GRENADE_SLOT))
    {
        PIItem grenade = inventory().SameSlot(GRENADE_SLOT, inventory_item, true);

        if (grenade)
            inventory().Slot(GRENADE_SLOT, grenade, true, true);
    }
}

void CActor::OnItemDropUpdate()
{
    CInventoryOwner::OnItemDropUpdate();

    for (auto* item : inventory().m_all)
    {
        if (item && !item->IsInvalid() && !attached(item))
            attach(item);
    }
}

void CActor::OnItemRuck(CInventoryItem* inventory_item, const SInvItemPlace& previous_place) { CInventoryOwner::OnItemRuck(inventory_item, previous_place); }

void CActor::OnItemBelt(CInventoryItem* inventory_item, const SInvItemPlace& previous_place) { CInventoryOwner::OnItemBelt(inventory_item, previous_place); }

#define ARTEFACTS_UPDATE_TIME 0.100f

void CActor::UpdateArtefactsOnBeltAndOutfit()
{
    // Pilot: вместо переменных update_time, f_update_time сделаем одну статическую
    static float accumulated_time = 0.0f;

    // апдейтим таймер
    accumulated_time += conditions().fdelta_time();
    if (accumulated_time < ARTEFACTS_UPDATE_TIME)
        return;

    const float dt = accumulated_time;
    accumulated_time = 0.0f;

    // Арты на поясе
    for (auto* item : inventory().m_belt)
    {
        auto* artefact = smart_cast<CArtefact*>(item);
        if (!artefact)
            continue;

        auto& cond = conditions();
        cond.ChangeBleeding(artefact->m_fBleedingRestoreSpeed * dt);
        cond.ChangeHealth(artefact->m_fHealthRestoreSpeed * dt);
        cond.ChangePower(artefact->m_fPowerRestoreSpeed * dt);
        cond.ChangeSatiety(artefact->m_fSatietyRestoreSpeed * dt);
        cond.ChangeThirst(artefact->m_fThirstRestoreSpeed * dt);

        const float base_rad = artefact->m_fRadiationRestoreSpeed;
        if (base_rad > 0.0f)
        {
            float val = base_rad - cond.GetBoostRadiationImmunity();
            val = std::max(val, 0.0f);
            cond.ChangeRadiation(val * dt);
        }
        else
        {
            cond.ChangeRadiation(base_rad * dt);
        }
    }

    // Костюм
    if (CCustomOutfit* outfit = GetOutfit())
    {
        auto& cond = conditions();
        cond.ChangeBleeding(outfit->m_fBleedingRestoreSpeed * dt);
        cond.ChangeHealth(outfit->m_fHealthRestoreSpeed * dt);
        cond.ChangePower(outfit->m_fPowerRestoreSpeed * dt);
        cond.ChangeSatiety(outfit->m_fSatietyRestoreSpeed * dt);
        cond.ChangeThirst(outfit->m_fThirstRestoreSpeed * dt);
        cond.ChangeRadiation(outfit->m_fRadiationRestoreSpeed * dt);
        return; // есть костюм — выходим
    }

    // Нет костюма — проверяем шлем и ПНВ
    if (CHelmet* helmet = smart_cast<CHelmet*>(inventory().ItemFromSlot(HELMET_SLOT)))
        return;

    if (CTorch* torch = smart_cast<CTorch*>(inventory().ItemFromSlot(TORCH_SLOT)))
    {
        if (torch->GetNightVisionStatus())
            torch->SwitchNightVision(false);
    }
}

float CActor::HitArtefactsOnBelt(float hit_power, ALife::EHitType hit_type)
{
    for (auto* item : inventory().m_belt)
    {
        if (auto* artefact = smart_cast<CArtefact*>(item))
            hit_power -= artefact->m_ArtefactHitImmunities.AffectHit(1.0f, hit_type);
    }

    return std::clamp(hit_power, 0.0f, flt_max);
}

float CActor::GetProtection_ArtefactsOnBelt(ALife::EHitType hit_type)
{
    float protection_sum = 0.0f;

    for (auto* item : inventory().m_belt)
    {
        if (auto* artefact = smart_cast<CArtefact*>(item))
            protection_sum += artefact->m_ArtefactHitImmunities.AffectHit(1.0f, hit_type);
    }

    return protection_sum;
}

void CActor::SetZoomRndSeed(s32 seed) { m_ZoomRndSeed = (seed != 0) ? seed : s32(Level().timeServer_Async()); }

void CActor::SetShotRndSeed(s32 seed) { m_ShotRndSeed = (seed != 0) ? seed : s32(Level().timeServer_Async()); }

void CActor::spawn_supplies()
{
    inherited::spawn_supplies();
    CInventoryOwner::spawn_supplies();
}

void CActor::AnimTorsoPlayCallBack(CBlend* B)
{
    CActor* actor = (CActor*)B->CallbackParam;
    actor->m_bAnimTorsoPlayed = FALSE;
}

CPHDestroyable* CActor::ph_destroyable() { return smart_cast<CPHDestroyable*>(character_physics_support()); }

CEntityConditionSimple* CActor::create_entity_condition(CEntityConditionSimple* ec)
{
    if (!ec)
        m_entity_condition = xr_new<CActorCondition>(this);
    else
        m_entity_condition = smart_cast<CActorCondition*>(ec);

    return (inherited::create_entity_condition(m_entity_condition));
}

DLL_Pure* CActor::_construct()
{
    m_pPhysics_support = xr_new<CCharacterPhysicsSupport>(CCharacterPhysicsSupport::etActor, this);
    CEntityAlive::_construct();
    CInventoryOwner::_construct();
    CStepManager::_construct();

    return (this);
}

bool CActor::use_center_to_aim() const { return (!!(mstate_real & mcCrouch)); }

bool CActor::can_attach(const CInventoryItem* inventory_item) const
{
    const CAttachableItem* item = smart_cast<const CAttachableItem*>(inventory_item);
    if (!item || /*!item->enabled() ||*/ !item->can_be_attached())
        return (false);

    // можно ли присоединять объекты такого типа
    if (m_attach_item_sections.end() == std::find(m_attach_item_sections.begin(), m_attach_item_sections.end(), inventory_item->object().cNameSect()))
        return false;

    // если уже есть присоединненый объет такого типа
    if (attached(inventory_item->object().cNameSect()))
        return false;

    return true;
}

void CActor::OnDifficultyChanged()
{
    // immunities
    VERIFY(g_SingleGameDifficulty >= egdNovice && g_SingleGameDifficulty <= egdMaster);
    LPCSTR diff_name = get_token_name(difficulty_type_token, g_SingleGameDifficulty);
    string128 tmp;
    xr_strconcat(tmp, "actor_immunities_", diff_name);
    conditions().LoadImmunities(tmp, pSettings);
    // hit probability
    xr_strconcat(tmp, "hit_probability_", diff_name);
    m_hit_probability = pSettings->r_float(*cNameSect(), tmp);
    // two hits death parameters
    xr_strconcat(tmp, "actor_thd_", diff_name);
    conditions().LoadTwoHitsDeathParams(tmp);
}

CVisualMemoryManager* CActor::visual_memory() const { return (&memory().visual()); }

float CActor::GetMass() { return g_Alive() ? character_physics_support()->movement()->GetMass() : m_pPhysicsShell ? m_pPhysicsShell->getMass() : 0; }

bool CActor::is_on_ground() { return (character_physics_support()->movement()->Environment() != CPHMovementControl::peInAir); }

bool CActor::is_ai_obstacle() const
{
    return (false); // true);
}

float CActor::GetRestoreSpeed(ALife::EConditionRestoreType const& type)
{
    float res = 0.0f;
    switch (type)
    {
    case ALife::eHealthRestoreSpeed: {
        res = conditions().change_v().m_fV_HealthRestore;
        res += conditions().V_SatietyHealth() * ((conditions().GetSatiety() > 0.0f) ? 1.0f : -1.0f);

        TIItemContainer::iterator itb = inventory().m_belt.begin();
        TIItemContainer::iterator ite = inventory().m_belt.end();
        for (; itb != ite; ++itb)
        {
            CArtefact* artefact = smart_cast<CArtefact*>(*itb);
            if (artefact)
            {
                res += artefact->m_fHealthRestoreSpeed;
            }
        }
        CCustomOutfit* outfit = GetOutfit();
        if (outfit)
        {
            res += outfit->m_fHealthRestoreSpeed;
        }
        break;
    }
    case ALife::eRadiationRestoreSpeed: {
        TIItemContainer::iterator itb = inventory().m_belt.begin();
        TIItemContainer::iterator ite = inventory().m_belt.end();
        for (; itb != ite; ++itb)
        {
            CArtefact* artefact = smart_cast<CArtefact*>(*itb);
            if (artefact)
            {
                res += artefact->m_fRadiationRestoreSpeed;
            }
        }
        CCustomOutfit* outfit = GetOutfit();
        if (outfit)
        {
            res += outfit->m_fRadiationRestoreSpeed;
        }
        break;
    }
    case ALife::eSatietyRestoreSpeed: {
        res = conditions().V_Satiety();

        TIItemContainer::iterator itb = inventory().m_belt.begin();
        TIItemContainer::iterator ite = inventory().m_belt.end();
        for (; itb != ite; ++itb)
        {
            CArtefact* artefact = smart_cast<CArtefact*>(*itb);
            if (artefact)
            {
                res += artefact->m_fSatietyRestoreSpeed;
            }
        }
        CCustomOutfit* outfit = GetOutfit();
        if (outfit)
        {
            res += outfit->m_fSatietyRestoreSpeed;
        }
        break;
    }
    case ALife::eThirstRestoreSpeed: {
        res = conditions().V_Thirst();

        TIItemContainer::iterator itb = inventory().m_belt.begin();
        TIItemContainer::iterator ite = inventory().m_belt.end();
        for (; itb != ite; ++itb)
        {
            CArtefact* artefact = smart_cast<CArtefact*>(*itb);
            if (artefact)
            {
                res += artefact->m_fThirstRestoreSpeed;
            }
        }
        CCustomOutfit* outfit = GetOutfit();
        if (outfit)
            res += outfit->m_fThirstRestoreSpeed;
        break;
    }
    case ALife::ePowerRestoreSpeed: {
        res = conditions().GetSatietyPower();

        TIItemContainer::iterator itb = inventory().m_belt.begin();
        TIItemContainer::iterator ite = inventory().m_belt.end();
        for (; itb != ite; ++itb)
        {
            CArtefact* artefact = smart_cast<CArtefact*>(*itb);
            if (artefact)
            {
                res += artefact->m_fPowerRestoreSpeed;
            }
        }
        CCustomOutfit* outfit = GetOutfit();
        if (outfit)
        {
            res += outfit->m_fPowerRestoreSpeed;
            VERIFY(outfit->m_fPowerLoss != 0.0f);
            res /= outfit->m_fPowerLoss;
        }
        else
            res /= 0.5f;
        break;
    }
    case ALife::eBleedingRestoreSpeed: {
        res = conditions().change_v().m_fV_WoundIncarnation;

        TIItemContainer::iterator itb = inventory().m_belt.begin();
        TIItemContainer::iterator ite = inventory().m_belt.end();
        for (; itb != ite; ++itb)
        {
            CArtefact* artefact = smart_cast<CArtefact*>(*itb);
            if (artefact)
            {
                res += artefact->m_fBleedingRestoreSpeed;
            }
        }
        CCustomOutfit* outfit = GetOutfit();
        if (outfit)
        {
            res += outfit->m_fBleedingRestoreSpeed;
        }
        break;
    }
    } // switch

    return res;
}

void CActor::On_SetEntity()
{
    CCustomOutfit* pOutfit = GetOutfit();
    if (!pOutfit)
        g_player_hud->load_default();
    else
        pOutfit->ApplySkinModel(this, true, true);
}

bool CActor::unlimited_ammo() { return !!psActorFlags.test(AF_UNLIMITEDAMMO); }

void CActor::block_action(EGameActions cmd)
{
    if (m_blocked_actions.find(cmd) == m_blocked_actions.end())
    {
        m_blocked_actions[cmd] = true;
    }
}

void CActor::unblock_action(EGameActions cmd)
{
    auto iter = m_blocked_actions.find(cmd);
    if (iter != m_blocked_actions.end())
    {
        m_blocked_actions.erase(iter);
    }
}

bool CActor::is_actor_normal() { return mstate_real & (mcAnyAction | mcLookout | mcCrouch | mcClimb | mcSprint) ? false : true; }

bool CActor::is_actor_crouch() { return mstate_real & (mcAnyAction | mcAccel | mcClimb | mcSprint) ? false : mstate_real & mcCrouch ? true : false; }

bool CActor::is_actor_creep() { return mstate_real & (mcAnyAction | mcClimb | mcSprint) ? false : (mstate_real & mcCrouch && mstate_real & mcAccel) ? true : false; }

bool CActor::is_actor_climb() { return mstate_real & (mcAnyAction | mcCrouch | mcSprint) ? false : mstate_real & mcClimb ? true : false; }

bool CActor::is_actor_walking()
{
    bool run = false;
    if (mstate_real & mcAccel)
        run = /* psActorFlags.test(AF_ALWAYSRUN) ? false : */ true;
    else
        run = /* psActorFlags.test(AF_ALWAYSRUN) ? true : */ false;
    return ((mstate_real & (mcJump | mcFall | mcLanding | mcLanding2 | mcCrouch | mcClimb | mcSprint)) || run) ? false : mstate_real & mcAnyMove ? true : false;
}

bool CActor::is_actor_running()
{
    bool run = false;
    if (mstate_real & mcAccel)
        run = /* psActorFlags.test(AF_ALWAYSRUN) ? false : */ true;
    else
        run = /* psActorFlags.test(AF_ALWAYSRUN) ? true : */ false;
    return mstate_real & (mcJump | mcFall | mcLanding | mcLanding2 | mcLookout | mcCrouch | mcClimb | mcSprint) ? false : (mstate_real & mcAnyMove && run) ? true : false;
}

bool CActor::is_actor_sprinting()
{
    return mstate_real & (mcJump | mcFall | mcLanding | mcLanding2 | mcLookout | mcCrouch | mcAccel | mcClimb) ? false :
        (mstate_real & (mcFwd | mcLStrafe | mcRStrafe) && mstate_real & mcSprint)                              ? true :
                                                                                                                 false;
}

bool CActor::is_actor_crouching()
{
    return mstate_real & (mcJump | mcFall | mcLanding | mcLanding2 | mcAccel | mcClimb) ? false : (mstate_real & mcAnyMove && mstate_real & mcCrouch) ? true : false;
}

bool CActor::is_actor_creeping()
{
    return mstate_real & (mcJump | mcFall | mcLanding | mcLanding2 | mcClimb) ? false : (mstate_real & mcAnyMove && mstate_real & mcCrouch && mstate_real & mcAccel) ? true : false;
}

bool CActor::is_actor_climbing() { return mstate_real & (mcJump | mcFall | mcLanding | mcLanding2) ? false : (mstate_real & mcAnyMove && mstate_real & mcClimb) ? true : false; }

bool CActor::is_actor_moving() { return mstate_real & mcAnyAction ? true : false; }

void CActor::RepackAmmo()
{
    xr_vector<CWeaponAmmo*> _ammo;
    // заполняем массив неполными пачками
    for (PIItem& _pIItem : inventory().m_ruck)
    {
        CWeaponAmmo* pAmmo = smart_cast<CWeaponAmmo*>(_pIItem);
        if (pAmmo && pAmmo->m_boxCurr < pAmmo->m_boxSize)
            _ammo.push_back(pAmmo);
    }
    while (!_ammo.empty())
    {
        shared_str asect = _ammo[0]->cNameSect(); // текущая секция
        u16 box_size = _ammo[0]->m_boxSize; // размер пачки
        u32 cnt = 0;
        u16 cart_cnt = 0;
        // считаем кол=во патронов текущей секции
        for (CWeaponAmmo* ammo : _ammo)
        {
            if (asect == ammo->cNameSect())
            {
                cnt = cnt + ammo->m_boxCurr;
                cart_cnt++;
            }
        }
        // если больше одной неполной пачки, то перепаковываем
        if (cart_cnt > 1)
        {
            for (CWeaponAmmo* ammo : _ammo)
            {
                if (asect == ammo->cNameSect())
                {
                    if (cnt > 0)
                    {
                        if (cnt > box_size)
                        {
                            ammo->m_boxCurr = box_size;
                            cnt = cnt - box_size;
                        }
                        else
                        {
                            ammo->m_boxCurr = (u16)cnt;
                            cnt = 0;
                        }
                    }
                    else
                    {
                        ammo->DestroyObject();
                    }
                }
            }
        }
        //чистим массив от обработанных пачек
        _ammo.erase(std::remove_if(_ammo.begin(), _ammo.end(), [asect](CWeaponAmmo* a) { return a->cNameSect() == asect; }), _ammo.end());
    }
}

void CActor::PickupModeOn() { pPickup->SetPickupMode(true); }

void CActor::PickupModeOff() { pPickup->SetPickupMode(false); }
