////////////////////////////////////////////////////////////////////////////
//	Module 		: LocalProp.cpp
//	Description : spawn-and-drop physical object that lives only on the client (LocalProp.h)
////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "LocalProp.h"
#include "Level.h"
#include "xrServer.h"
#include "xrServer_Objects.h"
#include "clsid_game.h"
#include "../xrPhysics/PhysicsShell.h"
#include "PHSoundPlayer.h"
#include "../xr_3da/xr_collide_form.h"

int g_local_props_max = 64;
int g_shells_3d_max = 64;

namespace
{
int group_cap(ELocalPropGroup group) { return group == ELocalPropGroup::shells ? g_shells_3d_max : g_local_props_max; }

LPCSTR group_name(ELocalPropGroup group) { return group == ELocalPropGroup::shells ? "shells" : "general"; }
} // namespace

//////////////////////////////////////////////////////////////////////////
// CLocalProp

CLocalProp::~CLocalProp() { xr_delete(m_sound_player); }

bool CLocalProp::CollideSndVolume(float normal_speed, float& volume) const
{
    if (m_collide_snd_vol.x < 0.f)
        return false;
    const float k = m_collide_snd_vol.z > 0.f ? std::clamp(normal_speed / m_collide_snd_vol.z, 0.f, 1.f) : 1.f;
    volume = m_collide_snd_vol.x + (m_collide_snd_vol.y - m_collide_snd_vol.x) * k;
    return true;
}

ELocalPropGroup CLocalProp::ReadGroup(LPCSTR section)
{
    LPCSTR group = READ_IF_EXISTS(pSettings, r_string, section, "cap_group", "general");
    if (!xr_strcmp(group, "shells"))
        return ELocalPropGroup::shells;
    ASSERT_FMT(!xr_strcmp(group, "general"), "[%s]: cap_group = %s, expected general / shells", section, group);
    return ELocalPropGroup::general;
}

void CLocalProp::Load(LPCSTR section)
{
    inherited::Load(section);

    m_lifetime = READ_IF_EXISTS(pSettings, r_float, section, "lifetime", 10.f);
    m_ang_vel = READ_IF_EXISTS(pSettings, r_float, section, "ang_vel", 0.f);
    m_mass = READ_IF_EXISTS(pSettings, r_float, section, "ph_mass", 0.f);
    m_material = READ_IF_EXISTS(pSettings, r_string, section, "material", nullptr);
    m_sleep_remove = READ_IF_EXISTS(pSettings, r_bool, section, "sleep_remove", false);
    m_ray_pick = READ_IF_EXISTS(pSettings, r_bool, section, "ray_pick", true);
    m_group = ReadGroup(section);

    m_collide_snd_vol = READ_IF_EXISTS(pSettings, r_fvector3, section, "collide_snd_vol", Fvector().set(-1.f, -1.f, -1.f));
    if (m_collide_snd_vol.x >= 0.f && !m_sound_player)
        m_sound_player = xr_new<CPHSoundPlayer>(this);

    LPCSTR shape = READ_IF_EXISTS(pSettings, r_string, section, "ph_shape", "model");
    if (!xr_strcmp(shape, "box"))
        m_shape = EShape::box;
    else if (!xr_strcmp(shape, "sphere"))
        m_shape = EShape::sphere;
    else
    {
        ASSERT_FMT(!xr_strcmp(shape, "model"), "[%s]: ph_shape = %s, expected model / box / sphere", section, shape);
        m_shape = EShape::model;
    }
}

void CLocalProp::create_physic_shell()
{
    switch (m_shape)
    {
    case EShape::box: create_box_physic_shell(); break;
    case EShape::sphere: create_box2sphere_physic_shell(); break;
    default: inherited::create_physic_shell(); return;
    }

    // what CPHShellSimpleCreator does for the model shell
    m_pPhysicsShell->set_PhysicsRefObject(this);
    m_pPhysicsShell->mXFORM.set(XFORM());
    m_pPhysicsShell->SetAirResistance(0.001f, 0.02f);
}

BOOL CLocalProp::net_Spawn(CSE_Abstract* DC)
{
    if (!inherited::net_Spawn(DC))
        return FALSE;

    m_spawn_time_global = Device.fTimeGlobal;
    m_removing = false;

    // not seen by AI, not an obstacle
    spatial.type &= ~STYPE_VISIBLEFORAI;

    // ray_pick = false: ray and sphere queries (bullets, HUD collision, crosshair, explosions) skip it; ODE contacts use the physics
    // spatial and stay. Only setEnabled(true) sets the bit again: CPhysicItem::net_Spawn (above) and a parent change (props have none)
    if (!m_ray_pick)
        spatial.type &= ~STYPE_COLLIDEABLE;
    else if (!collidable.model)
    {
        // CObject::net_Spawn makes the collision form only for a section with a cform line (items have one, prop sections don't):
        // without it the prop was never collideable and every ray / sphere query missed it
        collidable.model = xr_new<CCF_Skeleton>(this);
        spatial.type |= STYPE_COLLIDEABLE;
    }

    return TRUE;
}

void CLocalProp::net_Destroy()
{
    if (g_pGameLevel)
        Level().local_props().on_destroy(this);

    inherited::net_Destroy();
}

void CLocalProp::Launch(const Fvector& lin_vel, const Fvector& ang_vel)
{
    CPhysicsShell* shell = PPhysicsShell();
    if (!shell)
        return;

    if (m_mass > 0.f)
        shell->setMass1(m_mass);
    if (m_material.size())
        shell->SetMaterial(m_material.c_str());

    // small fast bodies tunnel through thin geometry without traced geoms
    shell->SetAllGeomTraced();
    shell->DisableCharacterCollision();

    Fvector spin = ang_vel;
    if (m_ang_vel > 0.f)
    {
        Fvector rnd;
        rnd.random_dir();
        spin.mad(rnd, m_ang_vel);
    }

    shell->set_LinearVel(lin_vel);
    shell->set_AngularVel(spin);
    shell->Enable();
}

void CLocalProp::Remove()
{
    if (m_removing || getDestroy())
        return;
    m_removing = true;
    setDestroy(TRUE);
}

void CLocalProp::shedule_Update(u32 dt)
{
    inherited::shedule_Update(dt);

    if (m_removing || getDestroy())
        return;

    const float age = Device.fTimeGlobal - m_spawn_time_global;

    bool expired = m_lifetime > 0.f && age >= m_lifetime;

    // landed and asleep: nothing left to show
    if (!expired && m_sleep_remove && age > 0.5f && PPhysicsShell() && !PPhysicsShell()->isEnabled())
        expired = true;

    if (expired)
    {
        ++Level().local_props().m_stats[cNameSect()].expired;
        Remove();
    }
}

//////////////////////////////////////////////////////////////////////////
// CLocalPropManager

CLocalPropManager::~CLocalPropManager() { VERIFY(m_props.empty()); }

CLocalProp* CLocalPropManager::spawn(LPCSTR section, const Fmatrix& xform, const Fvector& lin_vel, const Fvector& ang_vel)
{
    if (!section || !pSettings->section_exist(section) || !pSettings->line_exist(section, "class") || pSettings->r_clsid(section, "class") != CLSID_LOCAL_PROP)
    {
        Msg("! [%s]: [%s] is not a local prop section (class = L_PROP)", __FUNCTION__, section ? section : "");
        return nullptr;
    }

    CLevel& level = Level();
    if (!level.Server || level.is_removing_objects())
        return nullptr;

    // cap of the section's group: the oldest live prop of that group goes
    const ELocalPropGroup group = CLocalProp::ReadGroup(section);
    const u32 max_count = static_cast<u32>(std::max(group_cap(group), 1));
    for (u32 live = live_count(group); live >= max_count; --live)
    {
        const auto oldest = std::find_if(m_props.begin(), m_props.end(), [group](const CLocalProp* p) { return p->Group() == group && !p->IsRemoving(); });
        if (oldest == m_props.end())
            break;
        ++m_stats[(*oldest)->cNameSect()].evicted;
        (*oldest)->Remove();
    }

    CSE_Abstract* E = F_entity_Create(section);
    R_ASSERT3(E, "Cannot create local prop descriptor", section);

    Fvector angles;
    xform.getXYZ(angles);

    E->s_name = section;
    E->set_name_replace(""); // CGameObject::net_Spawn reads name_replace()[0]: null in a fresh descriptor (only alife / server spawns set it)
    E->o_Position = xform.c;
    E->o_Angle = angles;
    E->ID = level.Server->PerformIDgen(0xffff); // taken from the server's pool, the server never sees the object (as map_manager does)
    E->ID_Parent = 0xffff;
    E->ID_Phantom = 0xffff;
    E->s_flags.assign(M_SPAWN_OBJECT_LOCAL);

    const u16 id = E->ID;

    CLocalProp* prop = smart_cast<CLocalProp*>(level.Objects.Create(section));
    R_ASSERT3(prop, "Local prop section creates another class", section);

    const BOOL spawned = prop->net_Spawn(E);
    F_entity_Destroy(E);

    R_ASSERT3(spawned, "Local prop net_Spawn failed", section);
    R_ASSERT(prop->ID() == id);

    m_props.push_back(prop);
    ++m_stats[prop->cNameSect()].spawned;

    prop->Launch(lin_vel, ang_vel);

    return prop;
}

void CLocalPropManager::clear()
{
    // net_Destroy runs from the destroy queue and calls on_destroy: take the list first
    xr_vector<CLocalProp*> props;
    props.swap(m_props);

    for (CLocalProp* prop : props)
    {
        if (!prop->getDestroy())
            prop->setDestroy(TRUE);
    }
}

void CLocalPropManager::on_destroy(CLocalProp* prop)
{
    m_props.erase(std::remove(m_props.begin(), m_props.end(), prop), m_props.end());

    CLevel& level = Level();
    if (level.Server)
        level.Server->FreeID(prop->ID(), Device.TimerAsync());
}

u32 CLocalPropManager::live_count(ELocalPropGroup group) const
{
    return static_cast<u32>(std::count_if(m_props.begin(), m_props.end(), [group](const CLocalProp* p) { return p->Group() == group && !p->IsRemoving(); }));
}

u32 CLocalPropManager::count() const
{
    return static_cast<u32>(std::count_if(m_props.begin(), m_props.end(), [](const CLocalProp* p) { return !p->IsRemoving(); }));
}

void CLocalPropManager::dump_stats() const
{
    Msg("- local props: %u live, %u being removed", count(), u32(m_props.size()) - count());
    for (u8 g = 0; g < static_cast<u8>(ELocalPropGroup::count); ++g)
    {
        const auto group = static_cast<ELocalPropGroup>(g);
        Msg("- group [%s]: %u live, cap %d", group_name(group), live_count(group), group_cap(group));
    }

    for (const auto& [section, stats] : m_stats)
        Msg("- [%s]: spawned %u, evicted %u, expired %u", section.c_str(), stats.spawned, stats.evicted, stats.expired);
}
