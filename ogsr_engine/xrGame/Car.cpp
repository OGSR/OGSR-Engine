#include "stdafx.h"
#include "Car.h"
// #if 0

#include "ParticlesObject.h"
// #include "Physics.h"

#ifdef DEBUG
#include "../xr_3da/StatGraph.h"
#include "PHDebug.h"
#endif // DEBUG

// #include "hit.h"
#include "PHDestroyable.h"

#include "cameralook.h"
#include "CameraFirstEye.h"
#include "Actor.h"
#include "ActorEffector.h"
#include "math.h"
#include "script_entity_action.h"
#include "Inventory.h"
#include "xrserver_objects_alife_items.h"
#include "../Include/xrRender/Kinematics.h"
#include "Level.h"
#include "ui/UIMainIngameWnd.h"
#include "CarWeapon.h"
#include "game_object_space.h"
#include "../xr_3da/GameMtlLib.h"
#include "car_memory.h"
#include "../xrPhysics/IPHWorld.h"
#include "../xrPhysics/iActivationShape.h"
#include "CharacterPhysicsSupport.h"
#include "hudmanager.h"
#include "WeaponAmmo.h"
#include "UIGameSP.h"
#include "string_table.h"

BONE_P_MAP CCar::bone_map = BONE_P_MAP();

int g_car_manual_gearbox = 0;

namespace
{
// CCar::PhDataUpdate: below this linear (m/s) and angular (rad/s) speed of the body its vertical and angular velocity decay by the factor
// every physics step
constexpr float rest_damping_speed = 0.2f;
constexpr float rest_damping_factor = 0.9f;
} // namespace

bool CCar::AutoTransmission() const { return b_auto_switch_transmission && !g_car_manual_gearbox; }

// extern CPHWorld*	ph_world;

CCar::CCar()
{
    m_memory = nullptr;
    m_driver_anim_type = 0;
    m_bone_steer = BI_NONE;
    active_camera = 0;
    camera[ectFirst] = xr_new<CCameraFirstEye>(this, CCameraBase::flRelativeLink | CCameraBase::flPositionRigid);
    camera[ectFirst]->tag = ectFirst;
    camera[ectFirst]->Load("car_firsteye_cam");

    camera[ectChase] = xr_new<CCameraLook>(this);
    camera[ectChase]->tag = ectChase;
    camera[ectChase]->Load("car_look_cam");
    m_chase_yaw_speed = READ_IF_EXISTS(pSettings, r_float, "car_look_cam", "follow_yaw_speed", 3.f);
    m_chase_height_speed = READ_IF_EXISTS(pSettings, r_float, "car_look_cam", "follow_height_speed", 5.f);

    camera[ectFree] = xr_new<CCameraLook>(this);
    camera[ectFree]->tag = ectFree;
    camera[ectFree]->Load("car_free_cam");
    OnCameraChange(ectFirst);

    m_repairing = false;

    ///////////////////////////////
    //////////////////////////////
    /////////////////////////////
    b_wheels_limited = false;
    b_engine_on = false;
    e_state_steer = idle;
    e_state_drive = neutral;
    m_current_gear_ratio = phInfinity;
    rsp = false;
    lsp = false;
    fwp = false;
    bkp = false;
    brp = false;
    ///////////////////////////////
    //////////////////////////////
    /////////////////////////////
    m_exhaust_particles = "vehiclefx\\exhaust_1";
    m_car_sound = xr_new<SCarSound>(this);

    m_doors_torque_factor = 2.f;
    m_power_increment_factor = 0.5f;
    m_rpm_increment_factor = 0.5f;
    m_power_decrement_factor = 0.5f;
    m_rpm_decrement_factor = 0.5f;
    b_breaks = false;
    m_break_start = 0.f;
    m_break_time = 1.;
    m_breaks_to_back_rate = 1.f;

    b_exploded = false;
    m_car_weapon = nullptr;
    m_power_neutral_factor = 0.25f;
    m_steer_angle = 0.f;
    m_current_rpm = 0.f;
    m_current_engine_power = 0.f;
    m_dwStartTime = 0;
    async_calls.zero(); // garbage bits: the first ASCUpdate ran whatever calls they named
#ifdef DEBUG
    InitDebug();
#endif
}

CCar::~CCar(void)
{
    xr_delete(camera[0]);
    xr_delete(camera[1]);
    xr_delete(camera[2]);
    xr_delete(m_car_sound);
    ClearExhausts();
    xr_delete(m_car_weapon);
    xr_delete(m_memory);
    //	xr_delete			(l_tpEntityAction);
}

void CCar::reinit()
{
    CEntity::reinit();
    CScriptEntity::reinit();
    if (m_memory)
        m_memory->reinit();
}

void CCar::reload(LPCSTR section)
{
    CEntity::reload(section);
    if (m_memory)
        m_memory->reload(section);
}

void CCar::cb_Steer(CBoneInstance* B)
{
    VERIFY2(fsimilar(DET(B->mTransform), 1.f, DET_CHECK_EPS), "Bones receive returns 0 matrix");
    CCar* C = static_cast<CCar*>(B->callback_param());
    Fmatrix m;

    m.rotateZ(C->m_steer_angle);

    B->mTransform.mulB_43(m);
#ifdef DEBUG
    if (!fsimilar(DET(B->mTransform), 1.f, DET_CHECK_EPS))
    {
        Msg("RotatingZ angle=", C->m_steer_angle);
        VERIFY2(0, "Bones callback returns BAD!!! matrix");
    }
#endif
}

// Core events
void CCar::Load(LPCSTR section)
{
    inherited::Load(section);
    // CPHSkeleton::Load(section);
    ISpatial* self = smart_cast<ISpatial*>(this);
    if (self)
        self->spatial.type |= STYPE_VISIBLEFORAI;
}

BOOL CCar::net_Spawn(CSE_Abstract* DC)
{
#ifdef DEBUG
    InitDebug();
#endif
    CSE_Abstract* e = (CSE_Abstract*)(DC);
    CSE_ALifeCar* co = smart_cast<CSE_ALifeCar*>(e);
    ASSERT_FMT(co, "car [%s]: the server object is not a CSE_ALifeCar", e->name_replace());
    BOOL R = inherited::net_Spawn(DC);

    PKinematics(Visual())->CalculateBones_Invalidate();
    PKinematics(Visual())->CalculateBones();

    CPHSkeleton::Spawn(e);
    PartsSpawn(co);
    FuelSpawn(co);
    setEnabled(TRUE);
    setVisible(TRUE);
    PKinematics(Visual())->CalculateBones_Invalidate();
    PKinematics(Visual())->CalculateBones();
    m_fSaveMaxRPM = m_max_rpm;
    SetfHealth(co->health);

    if (!g_Alive())
        b_exploded = true;
    else
        b_exploded = false;

    CDamagableItem::RestoreEffect();

    CInifile* pUserData = PKinematics(Visual())->LL_UserData();
    if (pUserData->section_exist("destroyed"))
        CPHDestroyable::Load(pUserData, "destroyed");
    if (pUserData->section_exist("mounted_weapon_definition"))
    {
        m_car_weapon = xr_new<CCarWeapon>(this);
        // without a trunk there is nowhere to load ammo from: unlimited
        if (HasTrunk())
            m_car_weapon->m_take_round = [this](LPCSTR ammo_sections, CCartridge& cartridge) { return TakeTurretRound(ammo_sections, cartridge); };

        m_gunner_cam_bone = BI_NONE;
        m_gunner_pivot_bone = BI_NONE;
        if (pUserData->line_exist("mounted_weapon_definition", "cam_bone"))
        {
            IKinematics* K = PKinematics(Visual());
            LPCSTR bone = pUserData->r_string("mounted_weapon_definition", "cam_bone");
            m_gunner_cam_bone = K->LL_BoneID(bone);
            m_gunner_pivot_bone = K->LL_BoneID(pUserData->r_string("mounted_weapon_definition", "rotate_y_bone"));
            if (m_gunner_cam_bone == BI_NONE || m_gunner_pivot_bone == BI_NONE)
            {
                Msg("! car [%s]: no gunner cam_bone [%s] or rotate_y_bone in the visual [%s]", cName().c_str(), bone, cNameVisual().c_str());
                m_gunner_cam_bone = BI_NONE;
            }
            else
            {
                // with the gun at rest (pointing along the hull), in the hull frame: from the pivot to cam_bone, plus cam_pos_rel, which is in
                // cam_bone's own axes (the same as the hull's on the uaz, turned on the brdm: added in hull axes it put the camera in the cabin)
                K->CalculateBones_Invalidate();
                K->CalculateBones();
                const Fmatrix& cam = K->LL_GetTransform(m_gunner_cam_bone);
                Fvector rel = READ_IF_EXISTS(pUserData, r_fvector3, "mounted_weapon_definition", "cam_pos_rel", Fvector().set(0.f, 0.f, 0.f));
                cam.transform_dir(rel);
                m_gunner_cam_offset.sub(cam.c, K->LL_GetTransform(m_gunner_pivot_bone).c);
                m_gunner_cam_offset.add(rel);
            }
        }
    }

    if (pUserData->section_exist("visual_memory_definition"))
    {
        m_memory = xr_new<car_memory>(this);
        m_memory->reload(pUserData->r_string("visual_memory_definition", "section"));
    }

    renderable.visual->ignore_optimization = true;

    const BOOL result = CScriptEntity::net_Spawn(DC) && R;

    m_lights.ResetOff();

    return result;
}

void CCar::ActorObstacleCallback(bool& do_colide, bool bo1, dContact& c, SGameMtl* material_1, SGameMtl* material_2)
{
    if (!do_colide)
    {
        if (material_1 && material_1->Flags.test(SGameMtl::flActorObstacle))
            do_colide = true;
        if (material_2 && material_2->Flags.test(SGameMtl::flActorObstacle))
            do_colide = true;
    }
}

void CCar::SpawnInitPhysics(CSE_Abstract* D)
{
    CSE_PHSkeleton* so = smart_cast<CSE_PHSkeleton*>(D);
    R_ASSERT(so);
    ParseDefinitions(); // parse ini filling in m_driving_wheels,m_steering_wheels,m_breaking_wheels
    CreateSkeleton(D); // creates m_pPhysicsShell & fill in bone_map
    IKinematics* K = smart_cast<IKinematics*>(Visual());
    K->CalculateBones_Invalidate(); // this need to call callbacks
    K->CalculateBones();
    Init(); // inits m_driving_wheels,m_steering_wheels,m_breaking_wheels values using recieved in ParceDefinitions & from bone_map
    // PPhysicsShell()->add_ObjectContactCallback(ActorObstacleCallback);
    SetDefaultNetState(so);
    CPHUpdateObject::Activate();
}

void CCar::net_Destroy()
{
    if (OwnerActor())
        vehicle_cabin.active = false;
#ifdef DEBUG
    DBgClearPlots();
#endif
    IKinematics* pKinematics = smart_cast<IKinematics*>(Visual());
    if (m_bone_steer != BI_NONE)
    {
        pKinematics->LL_GetBoneInstance(m_bone_steer).reset_callback();
        m_bone_steer = BI_NONE;
    }
    m_dashboard.clear(pKinematics);
    ClearSuspensionBones(pKinematics);
    // created in net_Spawn: its bone callbacks and the processing it holds; a second net_Spawn leaked it
    if (m_car_weapon)
    {
        m_car_weapon->ResetBoneCallbacks();
        xr_delete(m_car_weapon);
        processing_deactivate();
    }
    // also created in net_Spawn (the memory) and ParseDefinitions (the lights and their render lights)
    xr_delete(m_memory);
    m_lights.Clear();
    CScriptEntity::net_Destroy();
    inherited::net_Destroy();
    CExplosive::net_Destroy();
    if (m_pPhysicsShell)
    {
        m_pPhysicsShell->Deactivate();
        m_pPhysicsShell->ZeroCallbacks();
        xr_delete(m_pPhysicsShell);
    }
    CHolderCustom::detach_Actor();
    ClearExhausts();
    m_wheels_map.clear();
    m_steering_wheels.clear();
    m_driving_wheels.clear();
    m_exhausts.clear();
    m_breaking_wheels.clear();
    for (auto& it : m_doors)
        it.second.Destroy();
    m_doors.clear();
    m_doors_update.clear(); // raw pointers into m_doors
    m_gear_ratious.clear();
    m_car_sound->Destroy();
    CPHUpdateObject::Deactivate();
    CPHSkeleton::RespawnInit();
    m_damage_particles.Clear();
    CPHDestroyable::RespawnInit();
    CPHCollisionDamageReceiver::Clear();
    b_breaks = false;
}

void CCar::net_Save(NET_Packet& P)
{
    inherited::net_Save(P);
    SaveNetState(P);
}

BOOL CCar::net_SaveRelevant()
{
    return TRUE;
    // return !m_explosion_flags.test(CExplosive::flExploding)&&!CExplosive::IsExploded()&&!CPHDestroyable::Destroyed()&&!b_exploded;
}

void CCar::SaveNetState(NET_Packet& P)
{
    CPHSkeleton::SaveNetState(P);
    SyncNetState();
}

bool CCar::IsLightsOn() { return m_lights.IsOn(); }
bool CCar::IsEngineOn() { return b_engine_on; }
void CCar::SwitchLights()
{
    if (IsLightsOn() || HasPower()) // no battery: they don't come on
        m_lights.SwitchHeadLights();
}

void CCar::RestoreNetState(CSE_PHSkeleton* /*po*/)
{
    auto obj = PPhysicsShellHolder();
    if (!obj)
        return;
    auto se_obj = obj->alife_object();
    if (!se_obj)
        return;

    auto po = smart_cast<CSE_PHSkeleton*>(se_obj);
    ASSERT_FMT(po, "[%s]: %s is not CSE_PHSkeleton", __FUNCTION__, obj->Name_script());
    if (!po->_flags.test(CSE_PHSkeleton::flSavedData))
        return;

    // The shell's object-in-root form is set by the first bones callback after its activation (CPHElement::BonesCallBack, flActivating),
    // after this. Until then GetGlobalTransformDynamic gave the root bone's frame instead of the object's, 0.6-1.9 m above it on every car,
    // and the placement below moved the restored shell that far down: the wheels in the ground threw the car up on every load. The shell
    // is still in its spawn pose at XFORM here: the form is taken from it
    {
        Fmatrix root_form;
        PPhysicsShell()->get_ElementByStoreOrder(0)->GetGlobalTransformDynamic(&root_form);
        Fmatrix object_in_root;
        object_in_root.invert(root_form);
        object_in_root.mulB_43(XFORM());
        PPhysicsShell()->ObjectInRoot().set(object_in_root);
    }

    CPHSkeleton::RestoreNetState(po);

    CSE_ALifeCar* co = smart_cast<CSE_ALifeCar*>(se_obj);
    ASSERT_FMT(co, "[%s]: %s is not CSE_ALifeCar", __FUNCTION__, obj->Name_script());
    if (co->door_states.size() == m_doors.size())
    {
            int i = 0;
            for ( auto& it : m_doors ) {
              const auto& ds = co->door_states.at( i++ );
              it.second.RestoreNetState( ds );
            }
    }
    else
    {
        // the doors stayed as Init leaves them ("opened", their elements active); closed as on a new car instead
        Msg("~ [%s]: [%s] has different state in m_doors[%u] door_states[%u] Visual[%s], doors closed", __FUNCTION__, obj->Name_script(), m_doors.size(), co->door_states.size(),
            obj->cNameVisual().c_str());
        for (auto& it : m_doors)
            it.second.SetDefaultNetState();
    }
    //co->door_states.clear();

    if (co->wheel_states.size() == m_wheels_map.size())
    {
            int i = 0;
            for ( auto& it : m_wheels_map ) {
              const auto& ws = co->wheel_states.at( i++ );
              it.second.RestoreNetState( ws );
            }

    }
    else
        Msg("~ [%s]: [%s] has different state in m_wheels_map[%u] wheel_states[%u] Visual[%s]", __FUNCTION__, obj->Name_script(), m_wheels_map.size(), co->wheel_states.size(),
            obj->cNameVisual().c_str());
    //co->wheel_states.clear();

	// as later may kill diable/enable state save it;
    bool enable = PPhysicsShell()->isEnabled();

    Fmatrix restored_form;
    m_pPhysicsShell->GetGlobalTransformDynamic(&restored_form);

    Fmatrix inv, replace, sof;
    sof.setXYZ(co->o_Angle.x, co->o_Angle.y, co->o_Angle.z);
    sof.c.set(co->o_Position);
    inv.set(restored_form);
    inv.invert();
    replace.mul(sof, inv);

    PKinematics(Visual())->CalculateBones_Invalidate();
    PKinematics(Visual())->CalculateBones(TRUE);
    m_pPhysicsShell->DisableCollision();

    Fvector center;
    Center(center);
    Fvector obj_size;
    BoundingBox().getsize(obj_size);

    get_box(m_pPhysicsShell, restored_form, obj_size, center);

    Fvector ap = Fvector().set(0, 0, 0);

    ActivateShapePhysShellHolder(this, XFORM(), obj_size, center, ap);

    m_pPhysicsShell->EnableCollision();

    replace.mul(sof, inv);
    m_pPhysicsShell->TransformPosition(replace, mh_clear);

    if (enable)
        m_pPhysicsShell->Enable();
    else
        m_pPhysicsShell->Disable();

    m_pPhysicsShell->GetGlobalTransformDynamic(&XFORM());

    // хз почему но фикс в CreateSkeleton пашет не всегда. нужно именно пулять импульс после загруки состояния костей
    PPhysicsShell()->applyImpulse(Fvector().set(0, -1.f, 0), 0.1); // хит по физ. оболочке, чтобы не висела в воздухе

}
void CCar::SetDefaultNetState(CSE_PHSkeleton* po)
{
    if (po->_flags.test(CSE_PHSkeleton::flSavedData))
        return;
    xr_map<u16, SDoor>::iterator i, e;
    i = m_doors.begin();
    e = m_doors.end();
    for (; i != e; ++i)
    {
        i->second.SetDefaultNetState();
    }
}
void CCar::shedule_Update(u32 dt)
{
    inherited::shedule_Update(dt);
    if (CPHDestroyable::Destroyed())
        CPHDestroyable::SheduleUpdate(dt);
    else
        CPHSkeleton::Update(dt);

    if (CDelayedActionFuse::isActive() && CDelayedActionFuse::Update(GetfHealth()))
    {
        // CarExplode();
    }
    if (b_exploded && !m_explosion_flags.test(flExploding) && !getEnabled()) //! m_bExploding
        setEnabled(TRUE);
    // a sleeping shell turns the car's processing off (CPHShell::vis_update_deactivate), and UpdateCL with it: queued script actions (a door
    // command after another) and the light / turret switches queued in the physics step (reverse lights of a stalled car put in reverse)
    // waited until something woke the car. Advanced here at the schedule rate meanwhile
    if (!processing_enabled())
    {
        ASCUpdate();
        if (!Owner() && GetScriptControl())
            ProcessScripts();
        for (auto& it : m_doors) // a door that closed while the car fell asleep: its sound
            it.second.UpdateSounds();
        UpdateIndoorLights();
    }
#ifdef DEBUG
    DbgSheduleUpdate();
#endif
}

void CCar::UpdateEx(float fov)
{
#ifdef DEBUG
    DbgUbdateCl();
#endif

    //	Log("UpdateCL",Device.dwFrame);
    // XFORM().set(m_pPhysicsShell->mXFORM);
    VisualUpdate(fov);
    if (OwnerActor() && OwnerActor()->IsMyCamera())
    {
        cam_Update(Device.fTimeDelta, fov);
        OwnerActor()->Cameras().UpdateFromCamera(Camera());
        OwnerActor()->Cameras().ApplyDevice();
        UpdateVehicleCabin();
    }
}

// the render draws no grass and rain splashes inside the box of the car the actor drives (they showed through the floor and the cabin)
void CCar::UpdateVehicleCabin()
{
    const Fbox& box = Visual()->getVisData().box;
    Fvector c;
    box.getcenter(c);
    box.getradius(vehicle_cabin.half);
    vehicle_cabin.half.add(0.05f);

    Fmatrix box_to_world;
    box_to_world.mul_43(XFORM(), Fmatrix().translate(c));
    vehicle_cabin.world_to_box.invert(box_to_world);
    vehicle_cabin.center.set(box_to_world.c);
    vehicle_cabin.radius = vehicle_cabin.half.magnitude();
    vehicle_cabin.active = true;
}

BOOL CCar::AlwaysTheCrow() { return (m_car_weapon && m_car_weapon->IsActive()); }

void CCar::UpdateCL()
{
    inherited::UpdateCL();
    CExplosive::UpdateCL();
    if (m_car_weapon)
    {
        m_car_weapon->UpdateCL();
        if (m_memory)
            m_memory->set_camera(m_car_weapon->ViewCameraPos(), m_car_weapon->ViewCameraDir(), m_car_weapon->ViewCameraNorm());

        if (OwnerActor() && HasWeapon() && m_car_weapon->IsActive())
        {
            // the point under the crosshair, the car itself ignored: the HUD ray hit the car from a gunner camera behind the gun, and the
            // barrel aimed at itself (shook, didn't turn)
            CCameraBase* C = active_camera;
            collide::rq_result RQ;
            const float range = Level().ObjectSpace.RayPick(C->vPosition, C->vDirection, 500.f, collide::rqtBoth, RQ, this) ? RQ.range : 500.f;
            Fvector target;
            target.mad(C->vPosition, C->vDirection, std::max(range, 5.f));
            m_car_weapon->SetParam(CCarWeapon::eWpnDesiredPos, target);
        }
    }
    ASCUpdate();
    PartsUpdate(Device.fTimeDelta);
    if (Owner())
        return;

    VisualUpdate(90);
    if (GetScriptControl())
        ProcessScripts();
}

void CCar::VisualUpdate(float fov)
{
    m_pPhysicsShell->InterpolateGlobalTransform(&XFORM());

    Fvector lin_vel;
    m_pPhysicsShell->get_LinearVel(lin_vel);
    // Sound
    Fvector C, V;
    Center(C);
    V.set(lin_vel);

    m_car_sound->Update();
    if (Owner())
    {
        if (m_pPhysicsShell->isEnabled())
        {
            Owner()->XFORM().mul_43(XFORM(), m_sits_transforms);
        }
    }
    UpdateDashboard();
    if (!m_suspension_bones.empty())
        UpdateSuspensionBones(*smart_cast<IKinematics*>(Visual()));

    UpdateExhausts();
    m_lights.Update();
    for (auto& it : m_doors)
        it.second.UpdateSounds();
    UpdateIndoorLights();
}

void CCar::renderable_Render(u32 context_id, IRenderable* root)
{
    // only for the view from the cabin (the body would be cut by the camera's near plane): the compressed depth also gives the deferred
    // lights wrong positions on the car, so the small lights inside its lamps (stop / reverse lights) lit nothing from a chase camera
    root->renderable_ForceNearProjection(Engaged() && HUDView());

    inherited::renderable_Render(context_id, root);
    if (m_car_weapon)
        m_car_weapon->Render_internal();
}

void CCar::net_Export(NET_Packet& P)
{
    inherited::net_Export(P);
    //	P.w_u32 (Level().timeServer());
    //	P.w_u16 (0);
}

void CCar::net_Import(NET_Packet& P)
{
    inherited::net_Import(P);
    //	u32 TimeStamp = 0;
    //	P.w_u32 (TimeStamp);
    //	u16 NumItems = 0;
    //	P.w_u32 (NumItems);
}

void CCar::OnHUDDraw(CCustomHUD* hud, u32 context_id, IRenderable* root)
{
#ifdef DEBUG
    Fvector velocity;
    m_pPhysicsShell->get_LinearVel(velocity);
    UI().Font().pFontStat->SetColor(0xffffffff);
    UI().Font().pFontStat->OutSet(120, 530);
    UI().Font().pFontStat->OutNext("Position:      [%3.2f, %3.2f, %3.2f]", VPUSH(Position()));
    UI().Font().pFontStat->OutNext("Velocity:      [%3.2f]", velocity.magnitude());

#endif
}

// void CCar::Hit(float P,Fvector &dir,CObject * who,s16 element,Fvector p_in_object_space, float impulse, ALife::EHitType hit_type)
void CCar::Hit(SHit* pHDS)
{
    SHit HDS = *pHDS;
    // if(CDelayedActionFuse::isActive()||Initiator()==u16(-1)&&HDS.hit_type==ALife::eHitTypeStrike)
    //{
    //	HDS.power=0.f;
    // }

    // if(HDS.who->ID()!=ID())
    //{
    //	CExplosive::SetInitiator(HDS.who->ID());
    // }
    WheelHit(HDS.damage(), HDS.bone(), HDS.hit_type);
    DoorHit(HDS.damage(), HDS.bone(), HDS.hit_type);
    PartsHit(HDS);
    float hitScale = 1.f, woundScale = 1.f;
    if (HDS.hit_type != ALife::eHitTypeStrike)
        CDamageManager::HitScale(HDS.bone(), hitScale, woundScale);
    HDS.power *= GetHitImmunity(HDS.hit_type) * hitScale;

    inherited::Hit(&HDS);
    if (!CDelayedActionFuse::isActive())
    {
        CDelayedActionFuse::CheckCondition(GetfHealth());
    }
    CDamagableItem::HitEffect();
    //	if(Owner()&&Owner()->ID()==Level().CurrentEntity()->ID())
    //		CurrentGameUI()->UIMainIngameWnd->CarPanel().SetCarHealth(GetfHealth());
}

void CCar::ChangeCondition(float fDeltaCondition)
{
    CEntity::CalcCondition(-fDeltaCondition);
    CDamagableItem::HitEffect();
    if (Local() && !g_Alive() && !AlreadyDie())
        KillEntity(Initiator());
    //	if(Owner()&&Owner()->ID()==Level().CurrentEntity()->ID())
    //		CurrentGameUI()->UIMainIngameWnd->CarPanel().SetCarHealth(GetfHealth());
}

void CCar::PHHit(SHit& H)
{
    if (!m_pPhysicsShell)
        return;
    if (m_bone_steer == H.bone())
        return;
    if (CPHUpdateObject::IsActive())
    {
        Fvector vimpulse;
        vimpulse.set(H.direction());
        vimpulse.mul(H.phys_impulse());
        vimpulse.y *= GravityFactorImpulse();
        float mag = vimpulse.magnitude();
        if (!fis_zero(mag))
        {
            vimpulse.mul(1.f / mag);
            m_pPhysicsShell->applyHit(H.bone_space_position(), vimpulse, mag, H.bone(), H.type());
        }
    }
    else
    {
        m_pPhysicsShell->applyHit(H.bone_space_position(), H.direction(), H.phys_impulse(), H.bone(), H.type());
    }
}

void CCar::ApplyDamage(u16 level)
{
    CDamagableItem::ApplyDamage(level);
    switch (level)
    {
    case 1: m_damage_particles.Play1(this); break;
    case 2: {
        if (!CDelayedActionFuse::isActive())
        {
            CDelayedActionFuse::CheckCondition(GetfHealth());
        }
        m_damage_particles.Play2(this);
    }
    break;
    case 3: m_fuel = 0.f;
    }
}
void CCar::detach_Actor()
{
    if (!Owner())
        return;
    vehicle_cabin.active = false; // the grass and rain inside the car are drawn again
    // the needles and the engine shake go on while the engine runs, UpdateDashboard detaches them after it stops
    Owner()->setVisible(1);
    CHolderCustom::detach_Actor();
    PPhysicsShell()->remove_ObjectContactCallback(ActorObstacleCallback);
    NeutralDrive();
    Unclutch();
    ResetKeys();
    m_current_rpm = m_min_rpm;
    //	CurrentGameUI()->UIMainIngameWnd->CarPanel().Show(false);
    /// Break();
    // H_SetParent(nullptr);
    // leaving while braking kept b_breaks (the next brake press skipped StartBreaking: no stop lights, the full brake at once) and brp
    if (b_breaks)
        StopBreaking();
    brp = false;
    HandBreak();
    m_parked = true;

    if (HasWeapon())
        m_car_weapon->Action(CCarWeapon::eWpnFire, 0);
    SwitchWeapon(false); // switched by the driver (key wpn_1), not by the engine
    m_car_sound->HornStop();

    SwitchStopLights(false);
    SwitchReverseLights(false);

    processing_deactivate();
#ifdef DEBUG
    DBgClearPlots();
#endif
}

bool CCar::attach_Actor(CGameObject* actor)
{
    if (Owner() || CPHDestroyable::Destroyed())
        return false;
    CHolderCustom::attach_Actor(actor);

    IKinematics* K = smart_cast<IKinematics*>(Visual());
    CInifile* ini = K->LL_UserData();
    int id;
    if (ini->line_exist("car_definition", "driver_place"))
    {
        LPCSTR bone = ini->r_string("car_definition", "driver_place");
        id = K->LL_BoneID(bone);
        ASSERT_FMT(id != BI_NONE, "car [%s]: no driver_place bone [%s] in the visual [%s]", cName().c_str(), bone, cNameVisual().c_str());
    }
    else
    {
        Owner()->setVisible(0);
        id = K->LL_GetBoneRoot();
    }
    // the seat in the model's bind pose: the bone instance's mTransform is not calculated yet for a car loaded from a save with the
    // actor inside (the actor sat turned sideways)
    xr_vector<Fmatrix> bind_transforms;
    K->LL_GetBindTransform(bind_transforms);
    m_sits_transforms.set(bind_transforms[u16(id)]);
    // driver_place_offset (car axes: x right, y up, z forward): the actor's driving animation is the same for every car, this fits the body
    // to a model's seat and wheel
    m_sits_transforms.c.add(READ_IF_EXISTS(ini, r_fvector3, "car_definition", "driver_place_offset", Fvector().set(0.f, 0.f, 0.f)));
    actor->XFORM().mul_43(XFORM(), m_sits_transforms);

    OnCameraChange(ectFirst);
    PPhysicsShell()->Enable();
    PPhysicsShell()->add_ObjectContactCallback(ActorObstacleCallback);
    //	VisualUpdate();
    processing_activate();
    ReleaseBreaks(); // also clears the parking hold (m_parked)
    m_dashboard.attach(*K);
    //	CurrentGameUI()->UIMainIngameWnd->CarPanel().Show(true);
    //	CurrentGameUI()->UIMainIngameWnd->CarPanel().SetCarHealth(fEntityHealth/100.f);
    // CurrentGameUI()->UIMainIngameWnd.ShowBattery(true);
    // CBoneData&	bone_data=K->LL_GetData(id);
    // Fmatrix driver_pos_tranform;
    // driver_pos_tranform.setHPB(bone_data.bind_hpb.x,bone_data.bind_hpb.y,bone_data.bind_hpb.z);
    // driver_pos_tranform.c.set(bone_data.bind_translate);
    // m_sits_transforms.push_back(driver_pos_tranform);
    // H_SetParent(actor);

    return true;
}

bool CCar::is_Door(u16 id, xr_map<u16, SDoor>::iterator& i)
{
    i = m_doors.find(id);
    if (i == m_doors.end())
    {
        return false;
    }
    else
    {
        if (i->second.joint) // temp for fake doors
            return true;
        else
            return false;
    }
}
bool CCar::is_Door(u16 id)
{
    xr_map<u16, SDoor>::iterator i;
    i = m_doors.find(id);
    if (i == m_doors.end())
    {
        return false;
    }
    return true;
}

bool CCar::Enter(const Fvector& pos, const Fvector& dir, const Fvector& foot_pos)
{
    xr_map<u16, SDoor>::iterator i, e;

    i = m_doors.begin();
    e = m_doors.end();
    Fvector enter_pos;
    enter_pos.add(pos, foot_pos);
    enter_pos.mul(0.5f);
    for (; i != e; ++i)
    {
        if (i->second.CanEnter(pos, dir, enter_pos))
            return true;
    }
    return false;
}

bool CCar::Exit(const Fvector& pos, const Fvector& dir)
{
    xr_map<u16, SDoor>::iterator i, e;

    i = m_doors.begin();
    e = m_doors.end();
    for (; i != e; ++i)
    {
        if (i->second.CanExit(pos, dir))
        {
            i->second.GetExitPosition(m_exit_position);
            return true;
        }
    }
    return false;
}

void CCar::ParseDefinitions()
{
    bone_map.clear();

    IKinematics* pKinematics = smart_cast<IKinematics*>(Visual());
    bone_map.insert(std::make_pair(pKinematics->LL_GetBoneRoot(), physicsBone()));
    CInifile* ini = pKinematics->LL_UserData();
    R_ASSERT2(ini, "Car has no description !!! See ActorEditor Object - UserData");
    CExplosive::Load(ini, "explosion");
    // CExplosive::SetInitiator(ID());
    if (ini->line_exist("car_definition", "camera_pos_firsteye"))
    {
        m_camera_position_firsteye = ini->r_fvector3("car_definition", "camera_pos_firsteye");
        m_camera_position_lookat = READ_IF_EXISTS(ini, r_fvector3, "car_definition", "camera_pos_lookat", m_camera_position_firsteye);
        m_camera_position_free = READ_IF_EXISTS(ini, r_fvector3, "car_definition", "camera_pos_free", m_camera_position_firsteye);
    }
    else
        m_camera_position_free = m_camera_position_lookat = m_camera_position_firsteye = ini->r_fvector3("car_definition", "camera_pos");
    ///////////////////////////car definition///////////////////////////////////////////////////
    fill_wheel_vector(ini->r_string("car_definition", "driving_wheels"), m_driving_wheels);
    fill_wheel_vector(ini->r_string("car_definition", "steering_wheels"), m_steering_wheels);
    fill_wheel_vector(ini->r_string("car_definition", "breaking_wheels"), m_breaking_wheels);
    fill_exhaust_vector(ini->r_string("car_definition", "exhausts"), m_exhausts);
    fill_doors_map(ini->r_string("car_definition", "doors"), m_doors);
    m_has_driver_place = ini->line_exist("car_definition", "driver_place");

    // the trunk: looking at this bone and pressing use opens it (and opens it as a door when the bone is one of the doors)
    m_trunk_bone = BI_NONE;
    if (ini->line_exist("car_definition", "trunk_bone"))
    {
        LPCSTR bone = ini->r_string("car_definition", "trunk_bone");
        m_trunk_bone = pKinematics->LL_BoneID(bone);
        if (m_trunk_bone == BI_NONE)
            Msg("! car [%s]: no trunk_bone [%s] in the visual [%s]", cName().c_str(), bone, cNameVisual().c_str());
        // a hinged trunk lid that isn't listed in the doors opens and closes as one too (Init drops it again without a joint)
        m_trunk_auto_door = m_trunk_bone != BI_NONE && m_doors.find(m_trunk_bone) == m_doors.end() && m_wheels_map.find(m_trunk_bone) == m_wheels_map.end();
        if (m_trunk_auto_door)
            fill_doors_map(bone, m_doors);
    }

    // bones listed by name: doors_use_recursive (the halves of a tailgate) and the doors that switch the indoor lights
    const auto read_bones = [pKinematics, ini](LPCSTR sect, LPCSTR key, xr_vector<u16>& bones) {
        bones.clear();
        if (!ini->line_exist(sect, key))
            return;
        LPCSTR list = ini->r_string(sect, key);
        string64 name;
        for (int i = 0, n = _GetItemCount(list); i < n; ++i)
        {
            const u16 id = pKinematics->LL_BoneID(_GetItem(list, i, name));
            if (id != BI_NONE)
                bones.push_back(id);
        }
    };
    read_bones("car_definition", "doors_use_recursive", m_doors_together);
    read_bones("lights", "indoorlightdoors", m_indoor_light_doors);

    // the doors to get in by (holding use next to one of them while it's open): enter_doors, else the side doors of the doors list
    // ("left" / "right" in the name: not the hood, a tailgate half or a window frame), not the trunk
    read_bones("car_definition", "enter_doors", m_enter_doors);
    if (m_enter_doors.empty())
    {
        LPCSTR list = ini->r_string("car_definition", "doors");
        string64 name;
        for (int i = 0, n = _GetItemCount(list); i < n; ++i)
        {
            _GetItem(list, i, name);
            const u16 id = pKinematics->LL_BoneID(name);
            const bool side = strstr(name, "left") || strstr(name, "right");
            const bool tailgate = std::find(m_doors_together.begin(), m_doors_together.end(), id) != m_doors_together.end();
            if (id != BI_NONE && side && !tailgate && !IsTrunkBone(id))
                m_enter_doors.push_back(id);
        }
        // no side doors: any door but the trunk
        if (m_enter_doors.empty())
            for (const auto& [id, door] : m_doors)
                if (!IsTrunkBone(id))
                    m_enter_doors.push_back(id);
    }

    ///////////////////////////car properties///////////////////////////////

    m_max_power = ini->r_float("car_definition", "engine_power");
    m_max_power *= (0.8f * 1000.f);

    m_max_rpm = ini->r_float("car_definition", "max_engine_rpm");
    m_max_rpm *= (1.f / 60.f * 2.f * M_PI);

    m_min_rpm = ini->r_float("car_definition", "idling_engine_rpm");
    m_min_rpm *= (1.f / 60.f * 2.f * M_PI);

    m_power_rpm = ini->r_float("car_definition", "max_power_rpm");
    m_power_rpm *= (1.f / 60.f * 2.f * M_PI); //

    m_torque_rpm = ini->r_float("car_definition", "max_torque_rpm");
    m_torque_rpm *= (1.f / 60.f * 2.f * M_PI); //

    m_power_increment_factor = READ_IF_EXISTS(ini, r_float, "car_definition", "power_increment_factor", m_power_increment_factor);
    m_rpm_increment_factor = READ_IF_EXISTS(ini, r_float, "car_definition", "rpm_increment_factor", m_rpm_increment_factor);
    m_power_decrement_factor = READ_IF_EXISTS(ini, r_float, "car_definition", "power_decrement_factor", m_power_increment_factor);
    m_rpm_decrement_factor = READ_IF_EXISTS(ini, r_float, "car_definition", "rpm_decrement_factor", m_rpm_increment_factor);
    m_power_neutral_factor = READ_IF_EXISTS(ini, r_float, "car_definition", "power_neutral_factor", m_power_neutral_factor);
    R_ASSERT2(m_power_neutral_factor > 0.1f && m_power_neutral_factor < 1.f, "power_neutral_factor must be 0 - 1 !!");
    if (ini->line_exist("car_definition", "exhaust_particles"))
    {
        m_exhaust_particles = ini->r_string("car_definition", "exhaust_particles");
    }

    b_auto_switch_transmission = !!ini->r_bool("car_definition", "auto_transmission");

    InitParabola();

    m_axle_friction = ini->r_float("car_definition", "axle_friction");
    m_steering_speed = ini->r_float("car_definition", "steering_speed");

    if (ini->line_exist("car_definition", "break_time"))
    {
        m_break_time = ini->r_float("car_definition", "break_time");
    }
    /////////////////////////transmission////////////////////////////////////////////////////////////////////////
    float main_gear_ratio = ini->r_float("car_definition", "main_gear_ratio");

    R_ASSERT2(ini->section_exist("transmission_gear_ratio"), "no section transmission_gear_ratio");
    m_gear_ratious.push_back(ini->r_fvector3("transmission_gear_ratio", "R"));
    m_gear_ratious[0][0] = -m_gear_ratious[0][0] * main_gear_ratio;
    string32 rat_num;
    for (int i = 1; true; ++i)
    {
        xr_sprintf(rat_num, "N%d", i);
        if (!ini->line_exist("transmission_gear_ratio", rat_num))
            break;
        Fvector gear_rat = ini->r_fvector3("transmission_gear_ratio", rat_num);
        gear_rat[0] *= main_gear_ratio;
        gear_rat[1] *= (1.f / 60.f * 2.f * M_PI);
        gear_rat[2] *= (1.f / 60.f * 2.f * M_PI);
        m_gear_ratious.push_back(gear_rat);
    }

    ///////////////////////////////sound///////////////////////////////////////////////////////
    m_car_sound->Init();
    ///////////////////////////////fuel///////////////////////////////////////////////////
    m_fuel_tank = ini->r_float("car_definition", "fuel_tank");
    m_fuel = m_fuel_tank;
    m_fuel_consumption = ini->r_float("car_definition", "fuel_consumption");
    m_fuel_consumption /= 100000.f;
    FuelLoad();
    ///////////////////////////////lights///////////////////////////////////////////////////
    m_lights.Init(this);
    m_lights.ParseDefinitions();

    if (ini->section_exist("animations"))
    {
        m_driver_anim_type = ini->r_u16("animations", "driver_animation_type");
        clamp(m_driver_anim_type, (u16)0, (u16)1);
    }

    if (ini->section_exist("doors"))
    {
        m_doors_torque_factor = ini->r_float("doors", "open_torque_factor"); // r_u16 truncated 2.5 to 2
    }

    m_damage_particles.Init(this);
}

void CCar::CreateSkeleton(CSE_Abstract* po)
{
    if (m_pPhysicsShell)
        return;
    if (!Visual())
        return;
    IRenderVisual* pVis = Visual();
    IKinematics* pK = smart_cast<IKinematics*>(pVis);
    IKinematicsAnimated* pKA = smart_cast<IKinematicsAnimated*>(pVis);
    if (pKA)
    {
        pKA->PlayCycle("idle");
        pK->CalculateBones(/*TRUE*/); // у нас нету тут true
    }
    phys_shell_verify_object_model(*this);
    m_pPhysicsShell = P_build_Shell(this, true, &bone_map);
    m_pPhysicsShell->SetPrefereExactIntegration();

    m_pPhysicsShell->Enable(); // Чтобы машины не висели в воздухе после спавна.

    ApplySpawnIniToPhysicShell(&po->spawn_ini(), m_pPhysicsShell, false);
    ApplySpawnIniToPhysicShell(pK->LL_UserData(), m_pPhysicsShell, false);
}

void CCar::Init()
{
    CPHCollisionDamageReceiver::Init();

    // get reference wheel radius
    IKinematics* pKinematics = smart_cast<IKinematics*>(Visual());
    CInifile* ini = pKinematics->LL_UserData();
    R_ASSERT2(ini, "Car has no description !!! See ActorEditor Object - UserData");
    /// SWheel& ref_wheel=m_wheels_map.find(pKinematics->LL_BoneID(ini->r_string("car_definition","reference_wheel")))->second;

    if (ini->section_exist("air_resistance"))
    {
        PPhysicsShell()->SetAirResistance(default_k_l * ini->r_float("air_resistance", "linear_factor"), default_k_w * ini->r_float("air_resistance", "angular_factor"));
    }
    if (ini->line_exist("car_definition", "steer"))
    {
        LPCSTR bone = ini->r_string("car_definition", "steer");
        m_bone_steer = pKinematics->LL_BoneID(bone);
        ASSERT_FMT(m_bone_steer != BI_NONE, "car [%s]: no steer bone [%s] in the visual [%s]", cName().c_str(), bone, cNameVisual().c_str());
        VERIFY2(fsimilar(DET(pKinematics->LL_GetTransform(m_bone_steer)), 1.f, EPS_L), "BBADD MTX");
        pKinematics->LL_GetBoneInstance(m_bone_steer).set_callback(bctPhysics, cb_Steer, this);
    }
    m_dashboard.load(*pKinematics, *ini);
    LoadSuspensionBones(*pKinematics, *ini);
    m_steer_angle = 0.f;
    // ref_wheel.Init();
    m_ref_radius = ini->r_float("car_definition", "reference_radius"); // ref_wheel.radius;
    b_exploded = false;
    b_engine_on = false;
    b_clutch = false;
    b_starting = false;
    b_stalling = false;
    b_transmission_switching = false;
    // the root bone in the model's space (CarDoors multiplies it by XFORM()): the element's mXFORM is in world space for a car loaded from a save
    pKinematics->CalculateBones(TRUE);
    m_root_transform.set(pKinematics->LL_GetTransform(pKinematics->LL_GetBoneRoot()));
    m_current_transmission_num = 0;
    m_pPhysicsShell->set_DynamicScales(1.f, 1.f);
    CDamagableItem::Init(GetfHealth(), 3);
    float l_time_to_explosion = READ_IF_EXISTS(ini, r_float, "car_definition", "time_to_explosion", 120.f);
    CDelayedActionFuse::Initialize(l_time_to_explosion, CDamagableItem::DamageLevelToHealth(2));
    {
        xr_map<u16, SWheel>::iterator i, e;
        i = m_wheels_map.begin();
        e = m_wheels_map.end();
        for (; i != e; ++i)
        {
            i->second.Init();
            i->second.CDamagableHealthItem::Init(100.f, 2);
        }
    }

    {
        xr_vector<SWheelDrive>::iterator i, e;
        i = m_driving_wheels.begin();
        e = m_driving_wheels.end();
        for (; i != e; ++i)
            i->Init();
    }

    {
        xr_vector<SWheelBreak>::iterator i, e;
        i = m_breaking_wheels.begin();
        e = m_breaking_wheels.end();
        for (; i != e; ++i)
            i->Init();
    }

    {
        xr_vector<SWheelSteer>::iterator i, e;
        i = m_steering_wheels.begin();
        e = m_steering_wheels.end();
        for (; i != e; ++i)
            i->Init();
    }

    {
        xr_vector<SExhaust>::iterator i, e;
        i = m_exhausts.begin();
        e = m_exhausts.end();
        for (; i != e; ++i)
            i->Init();
    }

    {
        xr_map<u16, SDoor>::iterator i, e;
        i = m_doors.begin();
        e = m_doors.end();
        for (; i != e; ++i)
        {
            i->second.Init();
            i->second.CDamagableHealthItem::Init(100, 1);
        }

        // a trunk bone without a hinge is no door (it would count as an always open one for getting in and out)
        if (m_trunk_auto_door)
        {
            const auto t = m_doors.find(m_trunk_bone);
            if (t != m_doors.end() && !t->second.joint)
            {
                t->second.Destroy();
                m_doors.erase(t);
            }
        }
    }

    if (ini->section_exist("damage_items"))
    {
        const auto& data = ini->r_section("damage_items");
        for (const auto& [key, val] : data.Ordered_Data)
        {
            u16 index = pKinematics->LL_BoneID(key);
            R_ASSERT3(index != BI_NONE, "Wrong bone name", key.c_str());
            auto i = m_wheels_map.find(index);

            if (i != m_wheels_map.end())
                i->second.CDamagableHealthItem::Init(float(atof(val.c_str())), 2);
            else
            {
                auto i = m_doors.find(index);
                if (i != m_doors.end())
                {
                    i->second.CDamagableHealthItem::Init(float(atof(val.c_str())), 1);
                }
            }
        }
    }

    if (ini->section_exist("immunities"))
    {
        LoadImmunities("immunities", ini);
    }

    CDamageManager::reload("car_definition", "damage", ini);

    PartsInit();

    HandBreak();
    m_parked = true;
    Transmission(1);
}

void CCar::Revert() { m_pPhysicsShell->applyForce(0, 1.5f * EffectiveGravity() * m_pPhysicsShell->getMass(), 0); }

void CCar::NeutralDrive()
{
    xr_vector<SWheelDrive>::iterator i, e;
    i = m_driving_wheels.begin();
    e = m_driving_wheels.end();
    for (; i != e; ++i)
        i->Neutral();
    e_state_drive = neutral;
}
void CCar::ReleaseHandBreak()
{
    xr_vector<SWheelBreak>::iterator i, e;
    i = m_breaking_wheels.begin();
    e = m_breaking_wheels.end();
    for (; i != e; ++i)
        i->Neutral();
    if (e_state_drive == drive)
        Drive();
}
void CCar::Drive()
{
    if (!b_clutch || !b_engine_on)
        return;
    m_pPhysicsShell->Enable();
    m_current_rpm = EngineDriveSpeed();
    m_current_engine_power = EnginePower();
    xr_vector<SWheelDrive>::iterator i, e;
    i = m_driving_wheels.begin();
    e = m_driving_wheels.end();
    for (; i != e; ++i)
        i->Drive();
    e_state_drive = drive;
}

void CCar::StartEngine()
{
    if (b_engine_on)
        return;
    if (m_fuel < EPS)
    {
        m_last_start_result = srNoFuel;
        return;
    }
    if (!PartsTryStart())
        return;
    m_last_start_result = srOk;
    PlayExhausts();
    m_car_sound->Start();
    b_engine_on = true;
    m_current_rpm = 0.f;
    m_current_engine_power = 0.f;
    Starter(); // b_starting with m_dwStartTime of the last DriveForward (or 0): the starting window could end at once
}
void CCar::StopEngine()
{
    if (!b_engine_on)
        return;
    // m_car_sound->Stop();
    // StopExhausts();
    AscCall(ascSndStall);
    AscCall(ascExhoustStop);
    NeutralDrive(); // set zero speed
    b_engine_on = false;
    UpdatePower(); // set engine friction;
    m_current_rpm = 0.f;
}

void CCar::Stall()
{
    // m_car_sound->Stall();
    // StopExhausts();
    AscCall(ascSndStall);
    AscCall(ascExhoustStop);
    NeutralDrive(); // set zero speed
    b_engine_on = false;
    UpdatePower(); // set engine friction;
    m_current_rpm = 0.f;
}
void CCar::ReleasePedals()
{
    Clutch();
    NeutralDrive(); // set zero speed
    UpdatePower(); // set engine friction;
}

void CCar::SwitchEngine()
{
    if (b_engine_on)
        StopEngine();
    else
        StartEngine();
}
void CCar::Clutch() { b_clutch = true; }

void CCar::Unclutch() { b_clutch = false; }

void CCar::Starter()
{
    b_starting = true;
    m_dwStartTime = Device.dwTimeGlobal;
}
void CCar::UpdatePower()
{
    m_current_rpm = EngineDriveSpeed();
    m_current_engine_power = EnginePower();
    if (AutoTransmission() && !b_transmission_switching)
    {
        VERIFY2(CurrentTransmission() < m_gear_ratious.size(), "wrong transmission");
        if (m_current_rpm < m_gear_ratious[CurrentTransmission()][1])
            TransmissionDown();
        if (m_current_rpm > m_gear_ratious[CurrentTransmission()][2])
            TransmissionUp();
    }

    xr_vector<SWheelDrive>::iterator i, e;
    i = m_driving_wheels.begin();
    e = m_driving_wheels.end();
    for (; i != e; ++i)
        i->UpdatePower();
}

void CCar::SteerRight()
{
    b_wheels_limited = true; // no need to limit wheels when stiring
    m_pPhysicsShell->Enable();
    xr_vector<SWheelSteer>::iterator i, e;
    i = m_steering_wheels.begin();
    e = m_steering_wheels.end();
    for (; i != e; ++i)
        i->SteerRight();
    e_state_steer = right;
}
void CCar::SteerLeft()
{
    b_wheels_limited = true; // no need to limit wheels when stiring
    m_pPhysicsShell->Enable();
    xr_vector<SWheelSteer>::iterator i, e;
    i = m_steering_wheels.begin();
    e = m_steering_wheels.end();
    for (; i != e; ++i)
        i->SteerLeft();
    e_state_steer = left;
}

void CCar::SteerIdle()
{
    b_wheels_limited = false;
    m_pPhysicsShell->Enable();
    xr_vector<SWheelSteer>::iterator i, e;
    i = m_steering_wheels.begin();
    e = m_steering_wheels.end();
    for (; i != e; ++i)
        i->SteerIdle();
    e_state_steer = idle;
}

void CCar::LimitWheels()
{
    if (b_wheels_limited)
        return;
    b_wheels_limited = true;
    xr_vector<SWheelSteer>::iterator i, e;
    i = m_steering_wheels.begin();
    e = m_steering_wheels.end();
    for (; i != e; ++i)
        i->Limit();
}
void CCar::HandBreak()
{
    xr_vector<SWheelBreak>::iterator i, e;
    i = m_breaking_wheels.begin();
    e = m_breaking_wheels.end();
    for (; i != e; ++i)
        i->HandBreak();
}

void CCar::StartBreaking()
{
    if (!b_breaks)
    {
        b_breaks = true;
        m_break_start = Device.fTimeGlobal;
        SwitchStopLights(true);
    }
}
void CCar::StopBreaking()
{
    xr_vector<SWheelBreak>::iterator i, e;
    i = m_breaking_wheels.begin();
    e = m_breaking_wheels.end();
    for (; i != e; ++i)
        i->Neutral();
    if (e_state_drive == drive)
        Drive();
    b_breaks = false;
    SwitchStopLights(false);
}
void CCar::PressRight()
{
    if (lsp)
    {
        if (!fwp)
            SteerIdle();
    }
    else
        SteerRight();
    rsp = true;
}
void CCar::PressLeft()
{
    if (rsp)
    {
        if (!fwp)
            SteerIdle();
    }
    else
        SteerLeft();
    lsp = true;
}
void CCar::PressForward()
{
    if (bkp)
    {
        Unclutch();
        NeutralDrive();
    }
    else
    {
        DriveForward();
    }
    fwp = true;
}
void CCar::PressBack()
{
    if (fwp)
    {
        Unclutch();
        NeutralDrive();
    }
    else
    {
        // DriveBack();
        Unclutch();
        NeutralDrive();
        StartBreaking();
    }
    bkp = true;
}
void CCar::PressBreaks()
{
    HandBreak();
    brp = true;
}

void CCar::DriveBack()
{
    Clutch();
    Transmission(0);
    if (1 == CurrentTransmission() || 0 == CurrentTransmission())
        Starter();
    Drive();
}
void CCar::DriveForward()
{
    Clutch();
    if (0 == CurrentTransmission())
        Transmission(1);
    if (1 == CurrentTransmission() || 0 == CurrentTransmission())
        Starter();
    Drive();
}
void CCar::ReleaseRight()
{
    if (lsp)
        SteerLeft();
    else
        SteerIdle();
    rsp = false;
}
void CCar::ReleaseLeft()
{
    if (rsp)
        SteerRight();
    else
        SteerIdle();
    lsp = false;
}
void CCar::ReleaseForward()
{
    if (bkp)
    {
        Clutch();
        Transmission(0);
        if (1 == CurrentTransmission() || 0 == CurrentTransmission())
            Starter();
        Drive();
    }
    else
    {
        Unclutch();
        NeutralDrive();
    }

    fwp = false;
}
void CCar::ReleaseBack()
{
    if (b_breaks)
    {
        StopBreaking();
    }
    if (fwp)
    {
        Clutch();
        if (0 == CurrentTransmission())
            Transmission(1);
        if (1 == CurrentTransmission() || 0 == CurrentTransmission())
            Starter();
        Drive();
    }
    else
    {
        Unclutch();
        NeutralDrive();
    }
    bkp = false;
}

void CCar::ReleaseBreaks()
{
    ReleaseHandBreak();
    brp = false;
    m_parked = false;
}

void CCar::Transmission(size_t num)
{
    if (num < m_gear_ratious.size())
    {
        if (CurrentTransmission() != num)
        {
            // m_car_sound					->TransmissionSwitch()		;
            // only when entering or leaving reverse: every switch recomputes the bones
            if (num == 0 || CurrentTransmission() == 0)
                SwitchReverseLights(num == 0);
            AscCall(ascSndTransmission);
            m_current_transmission_num = num;
            m_current_gear_ratio = m_gear_ratious[num][0];
            b_transmission_switching = true;
            Drive();
        }
    }
#ifdef DEBUG
    // Log("Transmission switch %d",(u32)num);
#endif
}
void CCar::CircleSwitchTransmission()
{
    if (0 == CurrentTransmission())
        return;
    size_t transmission = 1 + CurrentTransmission();
    transmission = transmission % m_gear_ratious.size();
    0 == transmission ? transmission++ : transmission;
    Transmission(transmission);
}

void CCar::TransmissionUp()
{
    if (0 == CurrentTransmission())
        return;
    size_t transmission = 1 + CurrentTransmission();
    size_t max_transmition_num = m_gear_ratious.size() - 1;
    transmission > max_transmition_num ? transmission = max_transmition_num : transmission;
    Transmission(transmission);
}

void CCar::TransmissionDown()
{
    if (0 == CurrentTransmission())
        return;
    size_t transmission = CurrentTransmission() - 1;
    transmission < 1 ? transmission = 1 : transmission;
    Transmission(transmission);
}

void CCar::PhTune(float step)
{
    for (u16 i = PPhysicsShell()->get_ElementsNumber(); i != 0; i--)
    {
        CPhysicsElement* e = PPhysicsShell()->get_ElementByStoreOrder(i - 1);
        if (e->isActive() && e->isEnabled())
            e->applyForce(0, e->getMass() * AntiGravityAccel(), 0);
        // dBodyAddForce(e->get_body(),0,e->getMass()*AntiGravityAccel(),0);
    }
}
float CCar::EffectiveGravity()
{
    float g = physics_world()->Gravity();
    if (CPHUpdateObject::IsActive())
        g *= 0.5f;
    return g;
}
float CCar::AntiGravityAccel() { return physics_world()->Gravity() - EffectiveGravity(); }
float CCar::GravityFactorImpulse() { return _sqrt(EffectiveGravity() / physics_world()->Gravity()); }
void CCar::UpdateBack()
{
    if (b_breaks)
    {
        float k = 1.f;
        float time = (Device.fTimeGlobal - m_break_start);
        if (time < m_break_time)
        {
            k *= (time / m_break_time);
        }
        xr_vector<SWheelBreak>::iterator i, e;
        i = m_breaking_wheels.begin();
        e = m_breaking_wheels.end();
        for (; i != e; ++i)
            i->Break(k);
        Fvector v;
        m_pPhysicsShell->get_LinearVel(v);
        // if(DriveWheelsMeanAngleRate()<m_breaks_to_back_rate)
        if (v.dotproduct(XFORM().k) < EPS)
        {
            StopBreaking();
            DriveBack();
        }
    }
    // else
    //{
    //	UpdatePower();
    //	if(b_engine_on&&!b_starting && m_current_rpm<m_min_rpm)Stall();
    // }
}

void CCar::PlayExhausts()
{
    xr_vector<SExhaust>::iterator i, e;
    i = m_exhausts.begin();
    e = m_exhausts.end();
    for (; i != e; ++i)
        i->Play();
}

void CCar::StopExhausts()
{
    xr_vector<SExhaust>::iterator i, e;
    i = m_exhausts.begin();
    e = m_exhausts.end();
    for (; i != e; ++i)
        i->Stop();
}

void CCar::UpdateExhausts()
{
    if (!b_engine_on)
        return;
    xr_vector<SExhaust>::iterator i, e;
    i = m_exhausts.begin();
    e = m_exhausts.end();
    for (; i != e; ++i)
        i->Update();
}

void CCar::ClearExhausts()
{
    xr_vector<SExhaust>::iterator i, e;
    i = m_exhausts.begin();
    e = m_exhausts.end();
    for (; i != e; ++i)
        i->Clear();
}

// holding the use key (DayZ style, CActor::UpdateCarUse): get in next to an open entrance door, get out at the door looked at when it's
// open, else at the driver's side
bool CCar::Use(const Fvector& pos, const Fvector& dir, const Fvector& foot_pos)
{
    if (!Owner())
    {
        // checked again here: an attach event from anywhere else still needs the open door
        if (!Actor() || !CanEnterNow(Actor()->Position()))
            return false;
        Actor()->StopAnyMove();
        return true;
    }

    if (!Exit(UseRayStart(pos), dir))
        PrepareExitPosition();
    return true;
}

// the look ray from inside starts at the driver's eyes: the third-person camera is outside behind the car, its ray met the near side's door
// first (looking at the right door opened the left one)
Fvector CCar::UseRayStart(const Fvector& camera_pos)
{
    if (!Owner())
        return camera_pos;
    Fvector eye;
    XFORM().transform_tiny(eye, m_camera_position_firsteye);
    return eye;
}

// the door or trunk a bone is part of (the bone itself or a parent: glass, handles, a lock are bones of their own under the door), else
// the bone itself
u16 CCar::UseBoneOwner(u16 bone)
{
    IKinematics* K = smart_cast<IKinematics*>(Visual());
    for (u16 id = bone; id != BI_NONE && id < K->LL_BoneCount(); id = K->LL_GetData(id).GetParentID())
    {
        if (IsTrunkBone(id) || m_doors.find(id) != m_doors.end())
            return id;
        if (id == K->LL_GetBoneRoot())
            break;
    }
    return bone;
}

// the nearest hit of the mesh of a bone (its own faces), flt_max without one
static float NearestBoneMeshHit(IKinematics* K, const Fmatrix& xform, const Fvector& pos, const Fvector& dir, float range, u16 bone)
{
    float best = flt_max;
    IKinematics::pick_result r;
    // PickBone returns the first face hit closer than the limit: closing the limit in finds the nearest
    for (float limit = range; limit > 0.f && K->PickBone(xform, r, limit, pos, dir, bone); limit = r.dist - EPS_L)
        best = r.dist;
    return best;
}

// the car's bone under the ray for the use key, BI_NONE without a hit. By the visible mesh: the collision shapes (bone boxes) cover a door
// only partly and the body's box is in front of it, a hit of them alone gave the door at one spot of it only
u16 CCar::RayBone(const Fvector& pos, const Fvector& dir, float range, bool mesh_only)
{
    const collide::ray_defs Q(pos, dir, range, CDB::OPT_CULL, collide::rqtObject);
    RQR.r_clear();
    if (collidable.model)
        collidable.model->RayQuery(RQR, Q);

    u16 shape_bone = BI_NONE;
    float shape_range = flt_max;
    for (const collide::rq_result* it = RQR.r_begin(); it != RQR.r_end(); ++it)
        if (it->range < shape_range)
        {
            shape_range = it->range;
            shape_bone = u16(it->element);
        }

    IKinematics* K = smart_cast<IKinematics*>(Visual());
    if (!K)
        return shape_bone == BI_NONE ? BI_NONE : UseBoneOwner(shape_bone);

    // the bones to test the mesh of: every one the ray passes the shape of, and every bone of the doors and the trunk
    xr_vector<u16> bones;
    for (const collide::rq_result* it = RQR.r_begin(); it != RQR.r_end(); ++it)
        bones.push_back(u16(it->element));
    const u16 count = K->LL_BoneCount();
    for (u16 id = 0; id < count; ++id)
    {
        const u16 owner = UseBoneOwner(id);
        if (IsTrunkBone(owner) || m_doors.find(owner) != m_doors.end())
            bones.push_back(id);
    }
    std::sort(bones.begin(), bones.end());
    bones.erase(std::unique(bones.begin(), bones.end()), bones.end());

    u16 mesh_bone = BI_NONE;
    float mesh_range = range;
    for (const u16 id : bones)
    {
        if (!K->LL_GetBoneVisible(id)) // a part taken off (CarParts), a broken lamp
            continue;
        const float d = NearestBoneMeshHit(K, XFORM(), pos, dir, mesh_range, id);
        if (d < mesh_range)
        {
            mesh_range = d;
            mesh_bone = id;
        }
    }

    // mesh_only (from the cabin): the eye is inside the bone boxes or next to them, the shape hit at range 0 was the near side's door
    const u16 bone = mesh_bone != BI_NONE ? mesh_bone : (mesh_only ? BI_NONE : shape_bone);
    return bone == BI_NONE ? BI_NONE : UseBoneOwner(bone);
}

// a tap of the use key: the trunk (lid and menu, from outside), or opens / closes the door, hood or tailgate looked at
bool CCar::UseDoor(const Fvector& camera_pos, const Fvector& dir)
{
    const u16 bone = UseDoorBone(camera_pos, dir);
    if (bone == BI_NONE)
        return false;

    if (!Owner() && IsTrunkBone(bone))
    {
        OpenTrunkDoor();
        ShowTrunk();
        return true;
    }

    xr_map<u16, SDoor>::iterator i;
    if (is_Door(bone, i) && i->second.state != SDoor::broken)
    {
        i->second.Use();
        return true;
    }
    return false;
}

u16 CCar::UseDoorBone(const Fvector& camera_pos, const Fvector& dir)
{
    const Fvector pos = UseRayStart(camera_pos);
    const bool inside = !!Owner();
    u16 bone = RayBone(pos, dir, 3.f, inside);
    if (inside && !is_Door(bone))
    {
        // from the cabin a door is often only its outer shell, the faces turned away from the eye are culled: the same ray back from
        // outside the car hits the door looked at from its outer side
        constexpr float range = 3.f;
        Fvector far_pos, back;
        far_pos.mad(pos, dir, range);
        back.invert(dir);
        const u16 outer = RayBone(far_pos, back, range, true);
        if (is_Door(outer))
            bone = outer;
    }
    return bone;
}

bool CCar::CanEnterNow(const Fvector& actor_pos)
{
    if (m_enter_doors.empty())
        return true;
    for (const u16 id : m_enter_doors)
    {
        const auto i = m_doors.find(id);
        if (i == m_doors.end())
            continue;
        const SDoor& door = i->second;
        const bool open = !door.joint || door.state == SDoor::opened || door.state == SDoor::opening || door.state == SDoor::broken;
        if (!open)
            continue;
        Fvector doorway;
        door.DoorwayPosition(doorway);
        if (doorway.distance_to_xz(actor_pos) < 1.6f) // the door bone is at the hinge, about a metre above the feet
            return true;
    }
    return false;
}

// the actor's tip for the bone he looks at from outside (nullptr: none)
LPCSTR CCar::UseTip(u16 bone, const Fvector& actor_pos)
{
    const bool enter = CanEnterNow(actor_pos);
    if (IsTrunkBone(bone))
        return "car_trunk_use";
    xr_map<u16, SDoor>::iterator i;
    if (is_Door(bone, i) && i->second.joint && i->second.state != SDoor::broken)
    {
        if (i->second.state == SDoor::opened || i->second.state == SDoor::opening)
            return enter ? "car_door_close_enter" : "car_door_close";
        return "car_door_open";
    }
    return enter ? "car_enter_hold" : nullptr;
}
bool CCar::DoorUse(u16 id)
{
    xr_map<u16, SDoor>::iterator i;
    if (is_Door(id, i))
    {
        i->second.Use();
        return true;
    }
    else
    {
        return false;
    }
}

bool CCar::DoorSwitch(u16 id)
{
    xr_map<u16, SDoor>::iterator i;
    if (is_Door(id, i))
    {
        i->second.Switch();
        return true;
    }
    else
    {
        return false;
    }
}
bool CCar::DoorClose(u16 id)
{
    xr_map<u16, SDoor>::iterator i;
    if (is_Door(id, i))
    {
        i->second.Close();
        return true;
    }
    else
    {
        return false;
    }
}

bool CCar::DoorOpen(u16 id)
{
    xr_map<u16, SDoor>::iterator i;
    if (is_Door(id, i))
    {
        i->second.Open();
        return true;
    }
    else
    {
        return false;
    }
}
void CCar::InitParabola()
{
    // float t1=(m_power_rpm-m_torque_rpm);
    // float t2=m_max_power/m_power_rpm;
    // m_c = t2* (3.f*m_power_rpm - 4.f*m_torque_rpm)/t1/2.f;
    // t2/=m_power_rpm;
    // m_a = -t2/t1/2.f;
    // m_b = t2*m_torque_rpm/t1;

    // m_c = m_max_power* (3.f*m_power_rpm - 4.f*m_torque_rpm)/(m_power_rpm-m_torque_rpm)/2.f/m_power_rpm;
    // m_a = -m_max_power/(m_power_rpm-m_torque_rpm)/m_power_rpm/m_power_rpm/2.f;
    // m_b = m_max_power*m_torque_rpm/(m_power_rpm-m_torque_rpm)/m_power_rpm/m_power_rpm;

    m_a = expf((m_power_rpm - m_torque_rpm) / (2.f * m_power_rpm)) * m_max_power / m_power_rpm;
    m_b = m_torque_rpm;
    m_c = _sqrt(2.f * m_power_rpm * (m_power_rpm - m_torque_rpm));
}
float CCar::Parabola(float rpm)
{
    // float rpm_2=rpm*rpm;
    // float value=(m_a*rpm_2*rpm_2*rpm_2+m_b*rpm_2+m_c)*rpm_2;
    float ex = (rpm - m_b) / m_c;
    float value = m_a * expf(-ex * ex) * rpm;
    if (value < 0.f)
        return 0.f;
    if (e_state_drive == neutral)
        value *= m_power_neutral_factor;
    return value;
}

float CCar::EnginePower()
{
    float value;
    value = Parabola(m_current_rpm);
    if (b_starting)
    {
        if (m_current_rpm < m_min_rpm)
        {
            value = Parabola(m_min_rpm);
        }
        else if (Device.dwTimeGlobal - m_dwStartTime > 1000)
            b_starting = false;
    }
    if (value > m_current_engine_power)
        return value * m_power_increment_factor + m_current_engine_power * (1.f - m_power_increment_factor);
    else
        return value * m_power_decrement_factor + m_current_engine_power * (1.f - m_power_decrement_factor);
}
float CCar::DriveWheelsMeanAngleRate()
{
    xr_vector<SWheelDrive>::iterator i, e;
    i = m_driving_wheels.begin();
    e = m_driving_wheels.end();
    float drive_speed = 0.f;
    u32 count = 0;
    for (; i != e; ++i)
    {
        // removed wheel spins freely in the air - don't let it drive rpm
        if (IsWheelMissing(i->pwheel))
            continue;
        drive_speed += i->ASpeed();
        ++count;
        // if(wheel_speed<drive_speed)drive_speed=wheel_speed;
    }
    return count ? drive_speed / count : 0.f;
}
float CCar::EngineDriveSpeed()
{
    // float wheel_speed,drive_speed=phInfinity;
    float calc_rpm = 0.f;
    if (b_transmission_switching)
    {
        calc_rpm = m_max_rpm;
        if (m_current_rpm > m_power_rpm)
        {
            b_transmission_switching = false;
        }
    }
    else
    {
        calc_rpm = EngineRpmFromWheels();

        // idle only while the engine runs (an engine-off car showed and pushed with idle rpm, StopEngine's rpm 0 lasted one step)
        if (!b_clutch && b_engine_on && calc_rpm < m_min_rpm)
        {
            calc_rpm = m_min_rpm;
        }
        limit_above(calc_rpm, m_max_rpm);
    }
    if (calc_rpm > m_current_rpm)
        return (1.f - m_rpm_increment_factor) * m_current_rpm + m_rpm_increment_factor * calc_rpm;
    else
        return (1.f - m_rpm_decrement_factor) * m_current_rpm + m_rpm_decrement_factor * calc_rpm;

    // if(drive_speed<phInfinity) return dFabs(drive_speed*m_current_gear_ratio);
    // else					  return 0.f;
}

void CCar::UpdateFuel(float time_delta)
{
    if (!b_engine_on)
        return;
    if (m_fuel_per_meter >= 0.f)
    {
        // расход по пройденному пути + холостой ход
        Fvector vel;
        m_pPhysicsShell->get_LinearVel(vel);
        m_fuel -= time_delta * (vel.magnitude() * m_fuel_per_meter + m_fuel_idle_rate);
        if (m_fuel < EPS)
        {
            m_fuel = 0.f;
            StopEngine();
        }
        return;
    }
    if (m_current_rpm > m_min_rpm)
        m_fuel -= time_delta * (m_current_rpm - m_min_rpm) * m_fuel_consumption;
    else
        m_fuel -= time_delta * m_min_rpm * m_fuel_consumption;
    if (m_fuel < EPS)
    {
        m_fuel = std::max(m_fuel, 0.f); // don't save a negative value: the spawn took negative fuel for "never saved"
        StopEngine();
    }
}

float CCar::AddFuel(float ammount)
{
    float free_space = m_fuel_tank - m_fuel;
    if (ammount < free_space)
    {
        m_fuel += ammount;
        return ammount;
    }
    else
    {
        m_fuel = m_fuel_tank;
        return free_space;
    }
}

void CCar::ResetKeys()
{
    bkp = false;
    fwp = false;
    lsp = false;
    rsp = false;
    m_script_keys = 0; // the next scripted feed presses its keys again
}

#undef _USE_MATH_DEFINES

void CCar::OnEvent(NET_Packet& P, u16 type)
{
    inherited::OnEvent(P, type);
    CExplosive::OnEvent(P, type);

    // the trunk: items put in / taken out (also how the items saved in the car come back on load)
    ProcessEvent(this, P, type);
}

// the gauges and moving parts are driven while the actor is in, and while the engine runs (the engine shakes and the fan spins with
// nobody in); a car left with the engine off rests in the bind pose once the shake has faded
void CCar::UpdateDashboard()
{
    IKinematics* K = smart_cast<IKinematics*>(Visual());
    if (Owner() || b_engine_on)
    {
        m_dashboard_release_time = Device.fTimeGlobal + 2.f;
        if (!m_dashboard.attached())
            m_dashboard.attach(*K);
    }
    else if (m_dashboard.attached() && Device.fTimeGlobal > m_dashboard_release_time)
        m_dashboard.detach(*K);
    if (!m_dashboard.attached())
        return;
    Fvector lin_vel{};
    if (m_pPhysicsShell)
        m_pPhysicsShell->get_LinearVel(lin_vel);
    car_gauges::car_state state;
    state.speed_kmh = lin_vel.magnitude() * 3.6f;
    state.rpm = m_current_rpm * 60.f / (2.f * PI);
    state.fuel = m_fuel_tank > 0.f ? m_fuel / m_fuel_tank : 0.f;
    state.engine_on = b_engine_on;
    state.gear = static_cast<u32>(m_current_transmission_num);
    state.gear_count = m_gear_ratious.empty() ? 0 : static_cast<u32>(m_gear_ratious.size() - 1);
    state.idle_rpm = m_min_rpm * 60.f / (2.f * PI);
    state.braking = b_breaks || brp;
    state.day_time_sec = Level().GetGameDayTimeSec();
    state.time = Device.fTimeGlobal;
    state.dt = Device.fTimeDelta;
    m_dashboard.update(*smart_cast<IKinematics*>(Visual()), state);
}

void CCar::ShowTrunk()
{
    CUIGameSP* game_sp = smart_cast<CUIGameSP*>(CurrentGameUI());
    if (game_sp && Actor())
        game_sp->StartCarBody(Actor(), this);
}

void CCar::OpenTrunkDoor()
{
    if (m_trunk_bone != BI_NONE)
        DoorOpen(m_trunk_bone);
}

void CCar::CloseTrunkDoor()
{
    if (m_trunk_bone != BI_NONE)
        DoorClose(m_trunk_bone);
}

void CCar::DoorsFollow(u16 bone, bool open)
{
    if (std::find(m_doors_together.begin(), m_doors_together.end(), bone) == m_doors_together.end())
        return;
    for (const u16 id : m_doors_together)
    {
        // Open / Close do nothing for a door already on its way, so the others calling back here end it
        xr_map<u16, SDoor>::iterator i;
        if (id != bone && is_Door(id, i))
            open ? i->second.Open() : i->second.Close();
    }
}

void CCar::UpdateIndoorLights()
{
    bool open = false;
    for (const u16 id : m_indoor_light_doors)
    {
        const auto i = m_doors.find(id);
        if (i != m_doors.end() && i->second.joint && (i->second.state == SDoor::opened || i->second.state == SDoor::opening))
        {
            open = true;
            break;
        }
    }
    m_lights.SwitchIndoorLights(open && HasPower());
}

// the actor menu closed the trunk
void CCar::OnInUse(bool status)
{
    if (!status)
        CloseTrunkDoor();
}

bool CCar::TakeTurretRound(LPCSTR ammo_sections, CCartridge& cartridge)
{
    string128 sect;
    const int count = _GetItemCount(ammo_sections);
    for (const u16 id : m_items)
    {
        CWeaponAmmo* ammo = smart_cast<CWeaponAmmo*>(Level().Objects.net_Find(id));
        if (!ammo || !ammo->m_boxCurr)
            continue;
        for (int i = 0; i < count; ++i)
        {
            if (ammo->cNameSect() != _GetItem(ammo_sections, i, sect))
                continue;
            if (!ammo->Get(cartridge))
                break;
            if (!ammo->m_boxCurr)
                ammo->DestroyObject(); // the server rejects it from the trunk first (ProcessEvent)
            return true;
        }
    }
    return false;
}

bool CCar::GetTurretBriefInfo(II_BriefInfo& info)
{
    if (!HasWeapon() || !m_car_weapon->IsActive())
        return false;

    LPCSTR sections = m_car_weapon->AmmoSections();
    string128 sect;
    _GetItem(sections, 0, sect);
    shared_str icon = sect; // the first ammo type in the trunk, else the first one fed
    string32 str;

    info.clear();
    if (m_car_weapon->UnlimitedAmmo())
    {
        info.cur_ammo._set("--");
        info.fmj_ammo._set("--");
        info.full_ammo._set("--");
    }
    else
    {
        u32 total = 0;
        const int count = _GetItemCount(sections);
        for (const u16 id : m_items)
        {
            const CWeaponAmmo* ammo = smart_cast<CWeaponAmmo*>(Level().Objects.net_Find(id));
            if (!ammo)
                continue;
            for (int i = 0; i < count; ++i)
            {
                if (ammo->cNameSect() != _GetItem(sections, i, sect))
                    continue;
                if (!total && ammo->m_boxCurr)
                    icon = ammo->cNameSect();
                total += ammo->m_boxCurr;
                break;
            }
        }
        xr_sprintf(str, "%u", total);
        info.cur_ammo._set(str);
        info.fmj_ammo._set(str);
        info.full_ammo._set(str);
    }
    info.bag_ammo._set("");
    info.ap_ammo._set("");
    // the turret's weapon number when it has several (wpn_func switches them)
    if (m_car_weapon->ChannelsCount() > 1)
    {
        xr_sprintf(str, "%u", m_car_weapon->Channel() + 1);
        info.fire_mode._set(str);
    }
    else
        info.fire_mode._set("");
    info.grenade._set("");
    if (pSettings->section_exist(icon))
    {
        info.icon = icon;
        info.name._set(CStringTable().translate(READ_IF_EXISTS(pSettings, r_string, icon, "inv_name_short", "")));
    }
    return true;
}

void CCar::ResetScriptData(void* P) { CScriptEntity::ResetScriptData(P); }

void CCar::PhDataUpdate(float step)
{
    if (m_repairing)
        Revert();
    LimitWheels();
    UpdateFuel(step);

    // if(fwp)
    {
        UpdatePower();
        if (b_engine_on && !b_starting && m_current_rpm < m_min_rpm)
            Stall();
    }

    if (bkp)
    {
        UpdateBack();
    }

    // UpdatePower replaced the parked hand brake on the driving wheels with the engine torque every step: a parked car rolled like one in neutral
    if (brp || m_parked)
        HandBreak();

    // the drive is an ODE joint motor (not a body force, not a CPHJoint motor), so Disabling() takes a car pulling away from rest for one at
    // rest: Drive()'s Enable lasted one step and the car stood with the throttle held. Re-enabled here, after the step's Disabling() and
    // before the next step's collision pass
    if (e_state_drive == drive && b_clutch && b_engine_on)
        m_pPhysicsShell->Enable();
    //////////////////////////////////////////////////////////
    for (int k = 0; k < (int)m_doors_update.size(); ++k)
    {
        SDoor* D = m_doors_update[k];
        if (!D->update)
        {
            m_doors_update.erase(m_doors_update.begin() + k);
            --k;
        }
        else
        {
            D->Update();
            // the door drive is a hinge joint motor as well: ApplyOpen/CloseTorque's body Enable doesn't clear the latched Disabling()
            // state, so a door swinging slowly froze half way once the shell fell asleep
            if (D->update && (D->state == SDoor::opening || D->state == SDoor::closing))
                m_pPhysicsShell->Enable();
        }
    }

    // the steering wheel bone follows the first steering wheel (a model without steering wheels has none to follow)
    if (!m_steering_wheels.empty())
        m_steer_angle = m_steering_wheels.begin()->GetSteerAngle() * 0.1f + m_steer_angle * 0.9f;
    VERIFY(_valid(m_steer_angle));

    for (auto& [bone, wheel] : m_wheels_map)
        wheel.UpdateSuspension();

    // a car almost at rest: its vertical and angular velocity decay. The hinge2 suspension keeps a car oscillating around its rest
    // position under the anti-gravity aid and a character's weight, and the shell never falls asleep
    if (m_pPhysicsShell && m_pPhysicsShell->isEnabled())
    {
        if (CPhysicsElement* root = m_pPhysicsShell->get_ElementByStoreOrder(0))
        {
            Fvector vel, avel;
            root->get_LinearVel(vel);
            root->get_AngularVel(avel);
            if (vel.magnitude() < rest_damping_speed && avel.magnitude() < rest_damping_speed)
            {
                vel.y *= rest_damping_factor;
                avel.mul(rest_damping_factor);
                root->set_LinearVel(vel);
                root->set_AngularVel(avel);
            }
        }
    }
}

BOOL CCar::UsedAI_Locations() { return (FALSE); }

u16 CCar::DriverAnimationType() { return m_driver_anim_type; }

void CCar::OnAfterExplosion() {}

void CCar::OnBeforeExplosion() { setEnabled(FALSE); }

// the exit of a door with a joint (the first door's could be a fake one), else the car's position
void CCar::PrepareExitPosition()
{
    for (auto& door : m_doors)
    {
        if (door.second.joint)
        {
            door.second.GetExitPosition(m_exit_position);
            return;
        }
    }
    if (!m_doors.empty())
        m_doors.begin()->second.GetExitPosition(m_exit_position);
    else
        m_exit_position.set(Position());
}

void CCar::CarExplode()
{
    if (b_exploded)
        return;
    CPHSkeleton::SetNotNeedSave();
    if (m_car_weapon)
        m_car_weapon->Action(CCarWeapon::eWpnActivate, 0);
    m_lights.TurnOffHeadLights();
    m_damage_particles.Stop1(this);
    m_damage_particles.Stop2(this);
    b_exploded = true;
    CExplosive::GenExplodeEvent(Position(), Fvector().set(0.f, 1.f, 0.f));

    CActor* A = OwnerActor();
    if (A)
    {
        PrepareExitPosition();
        A->detach_Vehicle();
        if (A->g_Alive() <= 0.f)
            A->character_physics_support()->movement()->DestroyCharacter();
    }

    if (CPHDestroyable::CanDestroy())
        CPHDestroyable::Destroy(ID(), "physic_destroyable_object");
}
// void CCar::object_contactCallbackFun(bool& do_colide,dContact& c,SGameMtl * ,SGameMtl * )
//{
//
//	dxGeomUserData *l_pUD1 = nullptr;
//	dxGeomUserData *l_pUD2 = nullptr;
//	l_pUD1 = PHRetrieveGeomUserData(c.geom.g1);
//	l_pUD2 = PHRetrieveGeomUserData(c.geom.g2);
//
//	if(! l_pUD1) return;
//	if(!l_pUD2) return;
//
//	CEntityAlive* capturer=smart_cast<CEntityAlive*>(l_pUD1->ph_ref_object);
//	if(capturer)
//	{
//		CPHCapture* capture=capturer->m_PhysicMovementControl->PHCapture();
//		if(capture)
//		{
//			if(capture->m_taget_element->PhysicsRefObject()==l_pUD2->ph_ref_object)
//			{
//				do_colide = false;
//				capture->m_taget_element->Enable();
//				if(capture->e_state==CPHCapture::cstReleased) capture->ReleaseInCallBack();
//			}
//
//		}
//
//
//	}
//
//	capturer=smart_cast<CEntityAlive*>(l_pUD2->ph_ref_object);
//	if(capturer)
//	{
//		CPHCapture* capture=capturer->m_PhysicMovementControl->PHCapture();
//		if(capture)
//		{
//			if(capture->m_taget_element->PhysicsRefObject()==l_pUD1->ph_ref_object)
//			{
//				do_colide = false;
//				capture->m_taget_element->Enable();
//				if(capture->e_state==CPHCapture::cstReleased) capture->ReleaseInCallBack();
//			}
//
//		}
//
//	}
// }

template <class T>
IC void CCar::fill_wheel_vector(LPCSTR S, xr_vector<T>& type_wheels)
{
    IKinematics* pKinematics = smart_cast<IKinematics*>(Visual());
    string64 S1;
    int count = _GetItemCount(S);
    for (int i = 0; i < count; ++i)
    {
        _GetItem(S, i, S1);

        u16 bone_id = pKinematics->LL_BoneID(S1);
        ASSERT_FMT(bone_id != BI_NONE, "car [%s]: no wheel bone [%s] in the visual [%s]", cName().c_str(), S1, cNameVisual().c_str());

        type_wheels.push_back(T());
        T& twheel = type_wheels.back();

        BONE_P_PAIR_IT J = bone_map.find(bone_id);
        if (J == bone_map.end())
        {
            bone_map.insert(std::make_pair(bone_id, physicsBone()));

            SWheel& wheel = (m_wheels_map.insert(std::make_pair(bone_id, SWheel(this)))).first->second;
            wheel.bone_id = bone_id;
            twheel.pwheel = &wheel;
            wheel.Load(S1);
            twheel.Load(S1);
        }
        else
        {
            // a bone already in bone_map as something else (the root, a door, an exhaust) has no wheel: find gave end()
            const auto w = m_wheels_map.find(bone_id);
            ASSERT_FMT(w != m_wheels_map.end(), "car [%s]: wheel bone [%s] is already used as a non-wheel bone, visual [%s]", cName().c_str(), S1, cNameVisual().c_str());
            twheel.pwheel = &w->second;
            twheel.Load(S1);
        }
    }
}

IC void CCar::fill_exhaust_vector(LPCSTR S, xr_vector<SExhaust>& exhausts)
{
    IKinematics* pKinematics = smart_cast<IKinematics*>(Visual());
    string64 S1;
    int count = _GetItemCount(S);
    for (int i = 0; i < count; ++i)
    {
        _GetItem(S, i, S1);

        u16 bone_id = pKinematics->LL_BoneID(S1);
        ASSERT_FMT(bone_id != BI_NONE, "car [%s]: no exhaust bone [%s] in the visual [%s]", cName().c_str(), S1, cNameVisual().c_str());

        exhausts.push_back(SExhaust(this));
        SExhaust& exhaust = exhausts.back();
        exhaust.bone_id = bone_id;

        BONE_P_PAIR_IT J = bone_map.find(bone_id);
        if (J == bone_map.end())
        {
            bone_map.insert(std::make_pair(bone_id, physicsBone()));
        }
    }
}

IC void CCar::fill_doors_map(LPCSTR S, xr_map<u16, SDoor>& doors)
{
    IKinematics* pKinematics = smart_cast<IKinematics*>(Visual());
    CInifile* ini = pKinematics->LL_UserData();
    string64 S1;
    int count = _GetItemCount(S);
    for (int i = 0; i < count; ++i)
    {
        _GetItem(S, i, S1);

        u16 bone_id = pKinematics->LL_BoneID(S1);
        ASSERT_FMT(bone_id != BI_NONE, "car [%s]: no door bone [%s] in the visual [%s]", cName().c_str(), S1, cNameVisual().c_str());
        SDoor door(this);
        door.bone_id = bone_id;
        door.pos_open_invert = !!READ_IF_EXISTS(ini, r_bool, S1, "pos_open_invert", false);
        door.no_deactivate = !!READ_IF_EXISTS(ini, r_bool, S1, "no_deactivate", false);

        string128 snd_key;
        xr_strconcat(snd_key, S1, "_open");
        if (ini->line_exist("car_sound", snd_key))
            door.snd_open.create(ini->r_string("car_sound", snd_key), st_Effect, sg_SourceType);
        if (ini->line_exist("car_sound", snd_key) && !door.snd_open._handle())
            Msg("! car [%s]: door sound [%s] not loaded", cName().c_str(), ini->r_string("car_sound", snd_key));
        xr_strconcat(snd_key, S1, "_close");
        if (ini->line_exist("car_sound", snd_key))
            door.snd_close.create(ini->r_string("car_sound", snd_key), st_Effect, sg_SourceType);
        doors.insert(std::make_pair(bone_id, door));
        BONE_P_PAIR_IT J = bone_map.find(bone_id);
        if (J == bone_map.end())
        {
            bone_map.insert(std::make_pair(bone_id, physicsBone()));
        }
    }
}

DLL_Pure* CCar::_construct()
{
    inherited::_construct();
    CScriptEntity::_construct();
    return (this);
}

u16 CCar::Initiator()
{
    if (g_Alive() && Owner())
    {
        return Owner()->ID();
    }
    // else if(CExplosive::Initiator()!=u16(-1))return CExplosive::Initiator();
    else
        return ID();
}

// zero gear ratio: a model with only a reverse gear
float CCar::RefWheelMaxSpeed() { return fis_zero(m_current_gear_ratio) ? 0.f : m_max_rpm / m_current_gear_ratio; }

// the drive target of the reference wheel: max rpm in the gear, capped by a script move action's speed while no one drives
float CCar::RefWheelTargetSpeed()
{
    float w = RefWheelMaxSpeed();
    if (m_script_speed > 0.f && !Owner() && m_ref_radius > 0.f)
    {
        const float cap = m_script_speed / m_ref_radius;
        w = w < 0.f ? std::max(w, -cap) : std::min(w, cap);
    }
    return w;
}

// rpm decays to exact 0 with the engine off while power may still be a denormal: inf / NaN would go into the wheel motor's max force
float CCar::EngineCurTorque() { return fis_zero(m_current_rpm) ? 0.f : m_current_engine_power / m_current_rpm; }
float CCar::RefWheelCurTorque()
{
    if (b_transmission_switching)
        return 0.f;
    return EngineCurTorque() * ((m_current_gear_ratio < 0.f) ? -m_current_gear_ratio : m_current_gear_ratio);
}
void CCar::GetRayExplosionSourcePos(Fvector& pos) { random_point_in_object_box(pos, this); }
void CCar::net_Relcase(CObject* O)
{
    CExplosive::net_Relcase(O);
    inherited::net_Relcase(O);
    if (m_memory)
        m_memory->remove_links(O);
}

void CCar::ASCUpdate()
{
    for (u16 i = 0; i < cAsCallsnum; ++i)
    {
        EAsyncCalls c = EAsyncCalls(1 << i);
        if (async_calls.test(u16(c)))
            ASCUpdate(c);
    }
}

void CCar::ASCUpdate(EAsyncCalls c)
{
    async_calls.set(u16(c), FALSE);
    switch (c)
    {
    case ascSndTransmission: m_car_sound->TransmissionSwitch(); break;
    case ascSndStall: m_car_sound->Stop(); break;
    case ascExhoustStop: StopExhausts(); break;
    case ascStopLightsOn:
        if (HasPower())
            m_lights.TurnOnStopLights();
        break;
    case ascStopLightsOff: m_lights.TurnOffStopLights(); break;
    case ascReverseLightsOn:
        if (HasPower())
            m_lights.TurnOnReverseLights();
        break;
    case ascReverseLightsOff: m_lights.TurnOffReverseLights(); break;
    case ascWeaponOn:
    case ascWeaponOff:
        if (HasWeapon())
            m_car_weapon->Action(CCarWeapon::eWpnActivate, c == ascWeaponOn);
        break;
    default: NODEFAULT;
    }
}

void CCar::AscCall(EAsyncCalls c) { async_calls.set(u16(c), TRUE); }

// the drive code runs both from input (main thread) and from PhDataUpdate (physics step, second thread, parallel with rendering): lights
// and the turret switched from the physics step changed bones and render lights while render tasks used them
void CCar::ASCSwitch(EAsyncCalls on, EAsyncCalls off, bool b)
{
    async_calls.set(u16(b ? off : on), FALSE);
    if (physics_world() && physics_world()->Processing())
        AscCall(b ? on : off);
    else
    {
        async_calls.set(u16(b ? on : off), FALSE);
        ASCUpdate(b ? on : off);
    }
}

void CCar::SwitchStopLights(bool on) { ASCSwitch(ascStopLightsOn, ascStopLightsOff, on); }
void CCar::SwitchReverseLights(bool on) { ASCSwitch(ascReverseLightsOn, ascReverseLightsOff, on); }
void CCar::SwitchWeapon(bool on)
{
    if (HasWeapon())
        ASCSwitch(ascWeaponOn, ascWeaponOff, on);
}

bool CCar::CanRemoveObject() { return CExplosive::IsExploded() && !CExplosive::IsSoundPlaying(); }

void CCar::SetExplodeTime(u32 et) { CDelayedActionFuse::Initialize(float(et) / 1000.f, CDamagableItem::DamageLevelToHealth(2)); }
u32 CCar::ExplodeTime()
{
    if (CDelayedActionFuse::isInitialized())
        return u32(CDelayedActionFuse::Time() * 1000.f); // the fraction of a second was dropped
    else
        return 0;
}

void CCar::Die(CObject* who)
{
    inherited::Die(who);
    CarExplode();
}

Fvector CCar::ExitVelocity()
{
    CPhysicsShell* P = PPhysicsShell();
    if (!P || !P->isActive())
        return Fvector().set(0, 0, 0);
    CPhysicsElement* E = P->get_ElementByStoreOrder(0);
    Fvector v = ExitPosition();
    E->GetPointVel(v, v);
    // dBodyGetPointVel(E->get_body(),v.x,v.y,v.z,cast_fp(v));
    return v;
}

void CCar::SyncNetState()
{
    CPHSkeleton::SyncNetState();

    auto obj = PPhysicsShellHolder();
    if (!obj)
        return;
    auto se_obj = obj->alife_object();
    if (!se_obj)
        return;

    auto co = smart_cast<CSE_ALifeCar*>(se_obj);
    ASSERT_FMT(co, "[%s]: %s is not CSE_ALifeCar", __FUNCTION__, obj->Name_script());

    co->o_Position = Position();
    Fvector Angle;
    XFORM().getXYZ(Angle);
    co->o_Angle = Angle;

    co->door_states.clear();
    for (auto& it : m_doors)
    {
        CSE_ALifeCar::SDoorState ds;
        it.second.SaveNetState(ds);
        co->door_states.push_back(ds);
    }

    co->wheel_states.clear();
    for (auto& it : m_wheels_map)
    {
        CSE_ALifeCar::SWheelState ws;
        it.second.SaveNetState(ws);
        co->wheel_states.push_back(ws);
    }

    PartsSync(co);
    co->fuel = m_fuel;

    co->health = GetfHealth();
}

// repair from scripts: the smoke of damage levels the car is above again stops; doors and wheels get at least the new health (their
// physical damage, bent axes and softened joints, stays)
float CCar::SetfHealth(float value)
{
    const float r = CEntity::SetfHealth(value);

    if (r > DamageLevelToHealth(2))
        m_damage_particles.Stop2(this);
    if (r > DamageLevelToHealth(1))
        m_damage_particles.Stop1(this);

    for (auto& it : m_doors)
        it.second.SetHealth(std::max(it.second.Health(), value));

    for (auto& it : m_wheels_map)
    {
        it.second.SetHealth(std::max(it.second.Health(), value));
        if (it.second.Health() > it.second.DamageLevelToHealth(2))
            m_damage_particles.StopWheel2(this, it.second.bone_id);
        if (it.second.Health() > it.second.DamageLevelToHealth(1))
            m_damage_particles.StopWheel1(this, it.second.bone_id);
    }

    return r;
}
