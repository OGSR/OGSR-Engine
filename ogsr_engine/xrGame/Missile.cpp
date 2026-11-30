#include "StdAfx.h"
#include "Missile.h"
//.#include "WeaponHUD.h"
#include "../xrPhysics/PhysicsShell.h"
#include "Actor.h"
#include "../xr_3da/CameraBase.h"
#include "xrserver_objects_alife.h"
#include "ActorEffector.h"
#include "Level.h"
#include "xr_level_controller.h"
#include "../Include/xrRender/Kinematics.h"
#include "ai_object_location.h"
#include "../xrPhysics/ExtendedGeom.h"
#include "../xrPhysics/MathUtils.h"
#include "CharacterPhysicsSupport.h"
#include "Inventory.h"
#include "../xr_3da/IGame_Persistent.h"
#ifdef DEBUG
#include "phdebug.h"
#endif

#define PLAYING_ANIM_TIME 10000

#include "ui/UIProgressShape.h"
#include "ui/UIXmlInit.h"
#include "PhysicsShellHolder.h"
#include "player_hud.h"
#include "../xr_3da/gamemtllib.h"
//#include "debug_renderer.h"

CUIProgressShape* g_MissileForceShape = NULL;

void create_force_progress()
{
    VERIFY(!g_MissileForceShape);
    CUIXml uiXml;
    uiXml.Load(CONFIG_PATH, UI_PATH, "grenade.xml");

    CUIXmlInit xml_init;
    g_MissileForceShape = xr_new<CUIProgressShape>();
    xml_init.InitProgressShape(uiXml, "progress", 0, g_MissileForceShape);
}

CMissile::CMissile(void) { m_dwStateTime = 0; }

CMissile::~CMissile(void) {}

void CMissile::reinit()
{
    inherited::reinit();
    m_throw = false;
    m_constpower = false;
    m_fThrowForce = 0;
    m_dwDestroyTime = 0xffffffff;
    SetPending(FALSE);
    m_fake_missile = nullptr;
    SetState(eHidden);
}

void CMissile::Load(LPCSTR section)
{
    inherited::Load(section);

    m_fMinForce = pSettings->r_float(section, "force_min");
    m_fConstForce = pSettings->r_float(section, "force_const");
    m_fMaxForce = pSettings->r_float(section, "force_max");
    m_fForceGrowSpeed = pSettings->r_float(section, "force_grow_speed");

    m_dwDestroyTimeMax = pSettings->r_u32(section, "destroy_time");

    m_vThrowPoint = pSettings->r_fvector3(section, "throw_point");
    m_vThrowDir = pSettings->r_fvector3(section, "throw_dir");

    m_ef_weapon_type = READ_IF_EXISTS(pSettings, r_u32, section, "ef_weapon_type", u32(-1));

    m_sThrowPointBoneName = READ_IF_EXISTS(pSettings, r_string, section, "throw_point_bone", "");

    m_bQuickThrow = READ_IF_EXISTS(pSettings, r_bool, section, "quick_throw_use", false);
    if (m_bQuickThrow)
    {
        m_vQuickThrowPoint = READ_IF_EXISTS(pSettings, r_fvector3, section, "quick_throw_point", m_vThrowPoint);
        m_sQuickThrowPointBoneName = READ_IF_EXISTS(pSettings, r_string, section, "quick_throw_point_bone", m_sThrowPointBoneName);
    }
}

BOOL CMissile::net_Spawn(CSE_Abstract* DC)
{
    BOOL l_res = inherited::net_Spawn(DC);

    dwXF_Frame = 0xffffffff;

    m_throw_direction.set(0.0f, 1.0f, 0.0f);
    m_throw_matrix.identity();

    return l_res;
}

void CMissile::net_Destroy()
{
    inherited::net_Destroy();
    m_fake_missile = 0;
    m_dwStateTime = 0;
}

void CMissile::PH_A_CrPr()
{
    if (m_just_after_spawn)
    {
        CPhysicsShellHolder& obj = CInventoryItem::object();
        VERIFY(obj.Visual());
        IKinematics* K = obj.Visual()->dcast_PKinematics();
        VERIFY(K);
        if (!obj.PPhysicsShell())
        {
            Msg("! ERROR: PhysicsShell is NULL, object [%s][%d]", obj.cName().c_str(), obj.ID());
            return;
        }
        if (!obj.PPhysicsShell()->isFullActive())
        {
            K->CalculateBones_Invalidate();
            K->CalculateBones(TRUE);
        }
        obj.PPhysicsShell()->GetGlobalTransformDynamic(&obj.XFORM());
        K->CalculateBones_Invalidate();
        K->CalculateBones(TRUE);
        obj.spatial_move();
        m_just_after_spawn = false;
    }
}

void CMissile::OnActiveItem()
{
    SwitchState(eShowing);
    inherited::OnActiveItem();
    SetState(eIdle);
    SetNextState(eIdle);
}

void CMissile::OnHiddenItem()
{
    //. -Hide
    SwitchState(eHiding);
    //-

    inherited::OnHiddenItem();
    SetState(eHidden);
    SetNextState(eHidden);
}

void CMissile::spawn_fake_missile()
{
    if (!getDestroy())
    {
        CSE_Abstract* object = Level().spawn_item(*cNameSect(), Position(), ai_location().level_vertex_id(), ID(), true);

        CSE_ALifeObject* alife_object = smart_cast<CSE_ALifeObject*>(object);
        VERIFY(alife_object);
        alife_object->m_flags.set(CSE_ALifeObject::flCanSave, FALSE);

        NET_Packet P;
        object->Spawn_Write(P, TRUE);
        Level().Send(P, net_flags(TRUE));
        F_entity_Destroy(object);
    }
}

void CMissile::OnH_A_Chield()
{
    inherited::OnH_A_Chield();

    //	if(!m_fake_missile && !smart_cast<CMissile*>(H_Parent()))
    //		spawn_fake_missile	();
}

void CMissile::OnH_B_Independent(bool just_before_destroy)
{
    inherited::OnH_B_Independent(just_before_destroy);

    if (!just_before_destroy)
    {
        VERIFY(PPhysicsShell());
        PPhysicsShell()->SetAirResistance(0.f, 0.f);
        PPhysicsShell()->set_DynamicScales(1.f, 1.f);

        if (GetState() == eThrow)
        {
            Msg("Throw on reject");
            Throw();
        }
    }

    if (!m_dwDestroyTime && Local())
    {
        DestroyObject();
        return;
    }
}

extern int g_bHudAdjustMode;

void CMissile::UpdateCL()
{
    m_dwStateTime += Device.dwTimeDelta;

    inherited::UpdateCL();

    if (AllowBore())
    {
        CActor* pActor = smart_cast<CActor*>(H_Parent());
        if (pActor && !pActor->AnyMove() && this == pActor->inventory().ActiveItem())
        {
            if (g_bHudAdjustMode == 0 && GetState() == eIdle && (Device.dwTimeGlobal - m_dw_curr_substate_time > 20000))
            {
                SwitchState(eBore);
                ResetSubStateTime();
            }
        }
    }

    if (GetState() == eReady)
    {
        if (m_throw)
        {
            SwitchState(eThrow);
        }
        else
        {
            CActor* actor = smart_cast<CActor*>(H_Parent());
            if (actor)
            {
                m_fThrowForce += (m_fForceGrowSpeed * Device.dwTimeDelta) * .001f;
                clamp(m_fThrowForce, m_fMinForce, m_fMaxForce);
            }
        }
    }
}
void CMissile::shedule_Update(u32 dt)
{
    inherited::shedule_Update(dt);
    if (!H_Parent() && getVisible() && m_pPhysicsShell)
    {
        if (m_dwDestroyTime <= Level().timeServer())
        {
            m_dwDestroyTime = 0xffffffff;
            VERIFY(!m_pInventory);
            Destroy();
            return;
        }
    }
}

void CMissile::State(u32 state, u32 old_state)
{
    if (state == eHiding || state == eShowing || state == eIdle)
    {
        m_bThrowPointUpdated = false;
        m_bQuickThrowProsess = false;
    }

    switch (state)
    {
    case eShowing: {
        SetPending(TRUE);
        PlayHUDMotion("anm_show", false, GetState());
    }
    break;
    case eIdle: {
        SetPending(FALSE);
        PlayAnimIdle();
    }
    break;
    case eHiding: {
        if (H_Parent())
        {
            if (old_state != eHiding)
            {
                SetPending(TRUE);
                PlayHUDMotion("anm_hide", true, GetState());
            }
        }
    }
    break;
    case eHidden: {
        StopCurrentAnimWithoutCallback();

        if (H_Parent())
        {
            setVisible(FALSE);
            setEnabled(FALSE);
        }
        SetPending(FALSE);
    }
    break;
    case eThrowStart: {
        SetPending(TRUE);
        m_fThrowForce = m_fMinForce;
        if (m_bQuickThrowProsess)
            PlayHUDMotion({"anm_throw_quick_begin", "anm_throw_begin_secondary", "anm_throw_begin"}, true, GetState());
        else
            PlayHUDMotion({"anm_throw_begin"}, true, GetState());
    }
    break;
    case eReady: {
        if (m_bQuickThrowProsess)
            PlayHUDMotion({"anm_throw_idle_secondary", "anm_throw_idle"}, true, GetState());
        else
            PlayHUDMotion("anm_throw_idle", true, GetState());
    }
    break;
    case eThrow: {
        SetPending(TRUE);
        m_throw = false;
        if (m_bQuickThrowProsess)
            PlayHUDMotion({"anim_throw_quick_act", "anm_throw_quick", "anm_throw_secondary", "anm_throw"}, true, GetState());
        else
            PlayHUDMotion({"anm_throw"}, true, GetState());
    }
    break;
    case eThrowEnd: {
        if (m_bQuickThrowProsess)
            PlayHUDMotion({"anim_throw_quick_end", "anm_throw_quick_end", "anm_throw_end"}, true, GetState());
        else
            PlayHUDMotion({"anm_throw_end"}, true, GetState());
        SwitchState(eShowing);
    }
    break;
        /*	case eBore:
                {
                    PlaySound			(sndPlaying,Position());
                    PlayHUDMotion		("anm_bore", true, GetState());
                } break;
        */
    }
}

void CMissile::PlayAnimIdle()
{
    if (TryPlayAnimIdle())
        return;

    PlayHUDMotion({"anm_idle"}, true, GetState());
}

void CMissile::OnStateSwitch(u32 S, u32 oldState)
{
    m_dwStateTime = 0;
    inherited::OnStateSwitch(S, oldState);
    State(S, oldState);
}

void CMissile::OnAnimationEnd(u32 state)
{
    if (state == eThrowEnd)
    {
        m_bThrowPointUpdated = false;
        m_bQuickThrowProsess = false;
    }

    switch (state)
    {
    case eHiding: {
        setVisible(FALSE);
        SwitchState(eHidden);
    }
    break;
    case eShowing: {
        setVisible(TRUE);
        SwitchState(eIdle);
    }
    break;
    case eIdle: {
        SwitchState(eIdle);
    }
    break;
    case eThrowStart: {
        if (!m_fake_missile && !smart_cast<CMissile*>(H_Parent()))
            spawn_fake_missile();

        if (m_throw)
            SwitchState(eThrow);
        else
            SwitchState(eReady);
    }
    break;
    case eThrow: {
        SwitchState(eThrowEnd);
    }
    break;
    case eThrowEnd: {
        SwitchState(eShowing);
    }
    break;
    default: inherited::OnAnimationEnd(state);
    }
}

void CMissile::UpdatePosition(const Fmatrix& trans) { XFORM().mul(trans, offset()); }

void CMissile::UpdateXForm()
{
    if (Device.dwFrame != dwXF_Frame)
    {
        dwXF_Frame = Device.dwFrame;

        if (0 == H_Parent())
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

        VERIFY(E);
        IKinematics* V = smart_cast<IKinematics*>(E->Visual());
        VERIFY(V);

        // Get matrices
        int boneL = -1, boneR = -1, boneR2 = -1;
        E->g_WeaponBones(boneL, boneR, boneR2);
        if (boneR == -1)
            return;

        boneL = boneR2;

        V->CalculateBones();
        Fmatrix& mL = V->LL_GetTransform(u16(boneL));
        Fmatrix& mR = V->LL_GetTransform(u16(boneR));

        // Calculate
        Fmatrix mRes;
        Fvector R, D, N;
        D.sub(mL.c, mR.c);
        D.normalize_safe();
        R.crossproduct(mR.j, D);
        R.normalize_safe();
        N.crossproduct(D, R);
        N.normalize_safe();
        mRes.set(R, N, D, mR.c);
        mRes.mulA_43(E->XFORM());
        UpdatePosition(mRes);
    }
}

void CMissile::setup_throw_params()
{
    CEntity* entity = smart_cast<CEntity*>(H_Parent());
    VERIFY(entity);
    CInventoryOwner* inventory_owner = smart_cast<CInventoryOwner*>(H_Parent());
    VERIFY(inventory_owner);
    Fmatrix trans;
    trans.identity();
    Fvector FirePos, FireDir;
    if (this == inventory_owner->inventory().ActiveItem())
    {
#ifdef DEBUG
        CInventoryOwner* io = smart_cast<CInventoryOwner*>(H_Parent());
        if (NULL == io->inventory().ActiveItem())
        {
            Log("current_state", GetState());
            Log("next_state", GetNextState());
            Log("state_time", m_dwStateTime);
            Log("item_sect", cNameSect().c_str());
            Log("H_Parent", H_Parent()->cNameSect().c_str());
        }
#endif
        if (!g_ThrowPointParams(FirePos, FireDir))
            entity->g_fireParams(this, FirePos, FireDir); 
    }
    else
    {
        FirePos = XFORM().c;
        FireDir = XFORM().k;
    }
    trans.k.set(FireDir);
    Fvector::generate_orthonormal_basis(trans.k, trans.j, trans.i);
    trans.c.set(FirePos);
    m_throw_matrix.set(trans);
    m_throw_direction.set(trans.k);
    m_bThrowPointUpdated = true;
}

void CMissile::OnMotionMark(u32 state, const motion_marks& M)
{
    inherited::OnMotionMark(state, M);
    if (state == eThrow && !m_throw)
    {
        if (H_Parent())
            Throw();
    }
}

void CMissile::Throw()
{
    //-- having > 1 motion mark it will be called for each mark
    if (m_bThrowPointUpdated)
        return;

    VERIFY(smart_cast<CEntity*>(H_Parent()));
    setup_throw_params();

    m_fake_missile->m_throw_direction = m_throw_direction;
    m_fake_missile->m_throw_matrix = m_throw_matrix;
    //.	m_fake_missile->m_throw				= true;
    //.	Msg("fm %d",m_fake_missile->ID());

    CInventoryOwner* inventory_owner = smart_cast<CInventoryOwner*>(H_Parent());
    VERIFY(inventory_owner);
    if (inventory_owner->use_default_throw_force())
        m_fake_missile->m_fThrowForce = m_constpower ? m_fConstForce : m_fThrowForce;
    else
        m_fake_missile->m_fThrowForce = inventory_owner->missile_throw_force();

    m_fThrowForce = m_fMinForce;

    if (Local() && H_Parent())
    {
        NET_Packet P;
        u_EventGen(P, GE_OWNERSHIP_REJECT, ID());
        P.w_u16(u16(m_fake_missile->ID()));
        u_EventSend(P);
    }
}

void CMissile::OnEvent(NET_Packet& P, u16 type)
{
    inherited::OnEvent(P, type);
    u16 id;
    switch (type)
    {
    case GE_OWNERSHIP_TAKE: {
        P.r_u16(id);
        CMissile* missile = smart_cast<CMissile*>(Level().Objects.net_Find(id));
        m_fake_missile = missile;
        missile->H_SetParent(this);
        missile->Position().set(Position());
        break;
    }
    case GE_OWNERSHIP_REJECT: {
        P.r_u16(id);
        if (m_fake_missile && (id == m_fake_missile->ID()))
            m_fake_missile = nullptr;

        CMissile* missile = smart_cast<CMissile*>(Level().Objects.net_Find(id));
        if (!missile)
            break;
        missile->H_SetParent(0, !P.r_eof() && P.r_u8());
        break;
    }
    }
}

void CMissile::Destroy()
{
    if (Local())
        DestroyObject();
}

bool CMissile::Action(u16 cmd, u32 flags)
{
    if (inherited::Action(cmd, flags))
        return true;

    switch (cmd)
    {
    case kWPN_FIRE: {
        m_constpower = true;
        if (flags & CMD_START)
        {
            if (GetState() == eIdle)
            {
                m_throw = true;
                SwitchState(eThrowStart);
            }
        }
        return true;
    }
    break;

    case kWPN_ZOOM: {
        m_constpower = false;
        if (m_bQuickThrow && smart_cast<CActor*>(H_Parent()))
        {
            m_fThrowForce = m_fMinForce;
            if (flags & CMD_START)
            {
                if (GetState() == eIdle)
                {
                    m_throw = true;
                    m_bQuickThrowProsess = true;

                    SwitchState(eThrowStart);
                }
            }
            return true;
        }
        else
        {
            if (flags & CMD_START)
            {
                m_throw = false;
                if (GetState() == eIdle)
                    SwitchState(eThrowStart);
                else if (GetState() == eReady)
                {
                    m_throw = true;
                }
            }
            else if (GetState() == eReady || GetState() == eThrowStart || GetState() == eIdle)
            {
                m_throw = true;
                if (GetState() == eReady)
                    SwitchState(eThrow);
            }
            return true;
        }
    }
    break;
    }
    return false;
}

void CMissile::UpdateFireDependencies_internal()
{
    if (0 == H_Parent())
        return;

    if (Device.dwFrame != dwFP_Frame)
    {
        dwFP_Frame = Device.dwFrame;

        UpdateXForm();

        if (GetHUDmode() && !IsHidden())
        {
            R_ASSERT(0); // implement this!!!
            /*
                        // 1st person view - skeletoned
                        CKinematics* V			= smart_cast<CKinematics*>(GetHUD()->Visual());
                        VERIFY					(V);
                        V->CalculateBones		();

                        // fire point&direction
                        Fmatrix& parent			= GetHUD()->Transform	();
                        m_throw_direction.set	(parent.k);
            */
        }
        else
        {
            // 3rd person
            Fmatrix& parent = H_Parent()->XFORM();
            m_throw_direction.set(m_vThrowDir);
            parent.transform_dir(m_throw_direction);
        }
    }
}

void CMissile::activate_physic_shell()
{
    if (!smart_cast<CMissile*>(H_Parent()))
    {
        inherited::activate_physic_shell();
        return;
    }

    Fvector l_vel;
    l_vel.set(m_throw_direction);
    l_vel.normalize_safe();
    l_vel.mul(m_fThrowForce);

    Fvector a_vel;
    CInventoryOwner* inventory_owner = smart_cast<CInventoryOwner*>(H_Root());
    if (inventory_owner && inventory_owner->use_throw_randomness())
    {
        float fi, teta, r;
        fi = ::Random.randF(0.f, 2.f * M_PI);
        teta = ::Random.randF(0.f, M_PI);
        r = ::Random.randF(2.f * M_PI, 3.f * M_PI);
        float rxy = r * _sin(teta);
        a_vel.set(rxy * _cos(fi), rxy * _sin(fi), r * _cos(teta));
    }
    else
        a_vel.set(0.f, 0.f, 0.f);

    XFORM().set(m_throw_matrix);

    CEntityAlive* entity_alive = smart_cast<CEntityAlive*>(H_Root());
    if (entity_alive && entity_alive->character_physics_support())
    {
        Fvector parent_vel;
        entity_alive->character_physics_support()->movement()->GetCharacterVelocity(parent_vel);
        l_vel.add(parent_vel);
    }

    R_ASSERT(!m_pPhysicsShell);
    create_physic_shell();
    m_pPhysicsShell->Activate(m_throw_matrix, l_vel, a_vel);
    //	m_pPhysicsShell->AddTracedGeom		();
    m_pPhysicsShell->SetAllGeomTraced();
    m_pPhysicsShell->add_ObjectContactCallback(ExitContactCallback);
    m_pPhysicsShell->set_CallbackData(smart_cast<CPhysicsShellHolder*>(entity_alive));
    //	m_pPhysicsShell->remove_ObjectContactCallback	(ExitContactCallback);
    m_pPhysicsShell->SetAirResistance(0.f, 0.f);
    m_pPhysicsShell->set_DynamicScales(1.f, 1.f);

    IKinematics* kinematics = smart_cast<IKinematics*>(Visual());
    VERIFY(kinematics);
    kinematics->CalculateBones_Invalidate();
    kinematics->CalculateBones(TRUE);
}
void CMissile::net_Relcase(CObject* O)
{
    inherited::net_Relcase(O);
    if (PPhysicsShell() && PPhysicsShell()->isActive())
    {
        if (O == smart_cast<CObject*>((CPhysicsShellHolder*)PPhysicsShell()->get_CallbackData()))
        {
            PPhysicsShell()->remove_ObjectContactCallback(ExitContactCallback);
            PPhysicsShell()->set_CallbackData(NULL);
        }
    }
}
void CMissile::create_physic_shell()
{
    // create_box2sphere_physic_shell();
    CInventoryItemObject::CreatePhysicsShell();
}

void CMissile::setup_physic_shell()
{
    R_ASSERT(!m_pPhysicsShell);
    create_physic_shell();
    m_pPhysicsShell->Activate(XFORM(), 0, XFORM()); //,true
    IKinematics* kinematics = smart_cast<IKinematics*>(Visual());
    R_ASSERT(kinematics);
    kinematics->CalculateBones_Invalidate();
    kinematics->CalculateBones(TRUE);
}

u32 CMissile::ef_weapon_type() const
{
    VERIFY(m_ef_weapon_type != u32(-1));
    return (m_ef_weapon_type);
}

bool CMissile::render_item_ui_query()
{
    bool b_is_active_item = m_pInventory->ActiveItem() == this;
    return b_is_active_item && (GetState() == eReady) && !m_throw && smart_cast<CActor*>(H_Parent());
}

void CMissile::render_item_ui()
{
    if (GetState() == eReady && !m_throw)
    {
        CActor* actor = smart_cast<CActor*>(H_Parent());
        if (actor)
        {
            if (!g_MissileForceShape)
                create_force_progress();
            float k = (m_fThrowForce - m_fMinForce) / (m_fMaxForce - m_fMinForce);
            g_MissileForceShape->SetPos(k);
            g_MissileForceShape->Draw();
        }
    }
}

void CMissile::ExitContactCallback(bool& do_colide, bool bo1, dContact& c, SGameMtl* /*material_1*/, SGameMtl* /*material_2*/)
{
    dxGeomUserData *gd1 = NULL, *gd2 = NULL;
    if (bo1)
    {
        gd1 = PHRetrieveGeomUserData(c.geom.g1);
        gd2 = PHRetrieveGeomUserData(c.geom.g2);
    }
    else
    {
        gd2 = PHRetrieveGeomUserData(c.geom.g1);
        gd1 = PHRetrieveGeomUserData(c.geom.g2);
    }
    if (gd1 && gd2 && (CPhysicsShellHolder*)gd1->callback_data == gd2->ph_ref_object)
        do_colide = false;
}

bool CMissile::GetBriefInfo(II_BriefInfo& info)
{
    info.clear();
    info.name._set(m_nameShort);
    return true;
}

//-------------------------------------------------------------------------------------
//-- VlaGan: throwing (sexual) from HUD bone for actor with obstacle detection
//-------------------------------------------------------------------------------------
bool CMissile::g_ThrowPointParams(Fvector& FirePos, Fvector& FireDir)
{
    //const Fvector tp_saved = m_vThrowPoint;
    //const shared_str tp_bone_saved = m_sThrowPointBoneName;

    if (m_bQuickThrowProsess)
    {
        m_vThrowPoint = m_vQuickThrowPoint;
        m_sThrowPointBoneName = m_sQuickThrowPointBoneName;
    }

    //-- no throw bone = user old method
    if (!m_sThrowPointBoneName.size())
        return false;

    auto pActor = smart_cast<CActor*>(H_Parent());
    if (!pActor)
        return false;

    if (pActor->active_cam() != eacFirstEye)
        return false;

    //-- hand format (cop/soc)
    //const bool isCopHands = g_player_hud->Model();

    //-- Setup debug renderer
    //auto* dbg = &Level().debug_renderer();
    //dbg->SetStaticDrawFlag(AF_THROW_DEBUG);

    const Fvector& cam_pos = pActor->Cameras().Position();
    const Fvector& cam_dir = pActor->Cameras().Direction();

    FireDir = cam_dir;

    //----------------------------------------------------------------------------------
    //-- calculate throw position
    //----------------------------------------------------------------------------------

    //-- hud model/transform
    IKinematics* hi_model;
    Fmatrix hi_trans;
    //if (isCopHands)
    //{
        hi_model = smart_cast<IKinematics*>(g_player_hud->Model());
        hi_trans = g_player_hud->XFORM();
    //}
    //else
    //{
    //    hi_model = smart_cast<IKinematics*>(g_player_hud->attached_item(0)->m_model);
    //    hi_trans = g_player_hud->attached_item(0)->m_item_transform;
    //}

    Fmatrix m_offset, m_trans;
    m_offset.identity();
    //-- attach offset from bone
    m_offset.translate_over(m_vThrowPoint);

    u16 bid = hi_model->LL_BoneID(m_sThrowPointBoneName.c_str());
    if (bid == BI_NONE)
    {
        bid = hi_model->LL_GetBoneRoot();
        Msg("!![%s] Throw bone[%s] not found in [%s], choosen root[%s]", __FUNCTION__,
            m_sThrowPointBoneName.c_str(), cNameSect().c_str(), hi_model->LL_BoneName(bid));
        //return false;
    }

    Fmatrix temp{};
    temp.mul(hi_trans, hi_model->LL_GetTransform(bid));
    m_trans.mul(temp, m_offset);

    FirePos = m_trans.c;
    FirePos.add(cam_pos);
    //----------------------------------------------------------------------------------

    //----------------------------------------------------------------------------------
    //-- check for obstacles
    //----------------------------------------------------------------------------------
    Fvector rq_pos = cam_pos, rq_dir;
    /*
    //-- moving throw_pos.z to cam_pos.z by cam_dir
    Fvector CP;
    CP.sub(FirePos, cam_pos);
    float depth = CP.dotproduct(cam_dir);
    rq_pos.mad(cam_dir, -depth);
    */
    rq_dir.sub(FirePos, rq_pos);
    float rq_dist = rq_dir.magnitude();
    rq_dir.normalize();

    //-- debug camera and calculated FirePos
    /* if (psActorFlags.test(AF_THROW_DEBUG))
    {
        dbg->add_static_line(rq_pos, FirePos, D3DCOLOR_XRGB(0, 255, 0));
        temp.identity();
        temp.c.set(rq_pos);
        dbg->add_static_box(temp, Fvector{0.05f, 0.05f, 0.05f}, D3DCOLOR_XRGB(0, 255, 255), "CAM_POS");
        temp.c.set(FirePos);
        dbg->add_static_box(temp, Fvector{0.05f, 0.05f, 0.05f}, D3DCOLOR_XRGB(0, 0, 255), "THROW_POS_ORIG");
    }*/

    collide::rq_result RQ{};
    const collide::ray_defs RD{rq_pos, rq_dir, rq_dist, CDB::OPT_CULL, collide::rqtBoth};
    collide::rq_results RQR;
    Level().ObjectSpace.RayQuery(
        RQR, RD,
        [](collide::rq_result& result, LPVOID params) {
            auto RQ = reinterpret_cast<collide::rq_result*>(params);
            if (result.O)
            {
                if (auto* e = smart_cast<CEntityAlive*>(result.O); e && e->g_Alive())
                    return TRUE;
            }
            *RQ = result;
            return FALSE;
        },
        &RQ, nullptr, Level().CurrentEntity());

    bool obstacle{};
    for (auto& result : RQR.r_results())
    {
        if (!result.O)
        {
            CDB::TRI* T = Level().ObjectSpace.GetStaticTris() + result.element;
            SGameMtl* mtl = GMLib.GetMaterialByIdx(T->material);

            //-- ignore useless materials for this
            if (mtl->Flags.is(SGameMtl::flPassable) || mtl->Flags.is(SGameMtl::flClimable))
                continue;

            //-- Debug static geom obstacle triangle
            /* if (psActorFlags.test(AF_THROW_DEBUG))
            {
                Fvector* verts = Level().ObjectSpace.GetStaticVerts();
                const Fvector& vpos0 = verts[T->verts[0]];
                const Fvector& vpos1 = verts[T->verts[1]];
                const Fvector& vpos2 = verts[T->verts[2]];

                dbg->add_static_line(vpos0, vpos1, D3DCOLOR_XRGB(255, 0, 0));
                dbg->add_static_line(vpos0, vpos2, D3DCOLOR_XRGB(255, 0, 0));
                dbg->add_static_line(vpos1, vpos2, D3DCOLOR_XRGB(255, 0, 0));
            }*/
        }
        obstacle = true;
        RQ = result;
        break;
    }

    //-- move throw point in front of the obstacle
    if (obstacle)
    {
        float delta = 0.1f; // 0.1f enought
        if (auto* e = smart_cast<CEntityAlive*>(RQ.O)) //-- little fix for npc
            delta = 0.15f;

        FirePos.set(Fvector{}.mad(cam_pos, rq_dir, RQ.range - delta));
        //-- Moving point back by z coord
        // Fvector det_pos{};
        // det_pos.z = -(rq_dist - RQ.range) - 0.1f;
        // hi_trans.transform_dir(det_pos);
        // FirePos.add(det_pos);
    }
    //----------------------------------------------------------------------------------

    //-- debug adjusted throw pos if obstacle detected
    /* if (psActorFlags.test(AF_THROW_DEBUG) && obstacle)
    {
        dbg->add_static_line(cam_pos, FirePos, D3DCOLOR_XRGB(255, 0, 0));
        temp.c.set(FirePos);
        shared_str dbg_text = "THROW_POS_ADJUSTED";
        if (RQ.O)
            dbg_text.sprintf("%s (hit entity id=%s)", dbg_text.c_str(), RQ.O->cName().c_str());

        dbg->add_static_box(temp, Fvector{0.05f, 0.05f, 0.05f}, D3DCOLOR_XRGB(255, 0, 0), dbg_text.c_str());
    }*/

    //m_vThrowPoint = tp_saved;
    //m_sThrowPointBoneName = tp_bone_saved;

    //dbg->SetStaticDrawFlagDefault();
    return true;
}
