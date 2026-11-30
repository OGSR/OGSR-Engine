////////////////////////////////////////////////////////////////////////////
//	Module 		: WeaponShells.cpp
//	Description : 3D weapon cases: a local prop per shot instead of the shell particles (WeaponShells.h)
////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "WeaponShells.h"
#include "WeaponMagazined.h"
#include "WeaponAmmo.h"
#include "LocalProp.h"
#include "Level.h"
#include "player_hud.h"
#include "PhysicsShellHolder.h"

int g_shells_3d = 1;
int g_shells_3d_npc = 1;
float g_shells_3d_npc_dist = 20.f;

namespace
{
constexpr size_t max_spent = 16; // shell3d_drop_on_reload: more shots without a reload keep no more cases
} // namespace

//////////////////////////////////////////////////////////////////////////
// shared

namespace shell3d
{
void eject_params::load(LPCSTR section)
{
    dir = READ_IF_EXISTS(pSettings, r_fvector3, section, "shells_3d_dir", dir);
    dir_disp = READ_IF_EXISTS(pSettings, r_fvector3, section, "shells_3d_dir_disp", dir_disp);
    vel = READ_IF_EXISTS(pSettings, r_fvector3, section, "shells_3d_vel", vel);
    vel_disp = READ_IF_EXISTS(pSettings, r_fvector3, section, "shells_3d_vel_disp", vel_disp);
    pvel_factor = READ_IF_EXISTS(pSettings, r_float, section, "shells_3d_pvel_factor", pvel_factor);
    if (pSettings->line_exist(section, "shells_3d_ang_vel"))
    {
        has_ang_vel = true;
        ang_vel = pSettings->r_fvector3(section, "shells_3d_ang_vel");
    }
    ang_vel_disp = READ_IF_EXISTS(pSettings, r_fvector3, section, "shells_3d_ang_vel_disp", ang_vel_disp);
}

gate check(bool actor, const Fvector& pos)
{
    if (!g_shells_3d || !g_pGameLevel)
        return gate::off;

    if (!actor)
    {
        if (!g_shells_3d_npc || Core.Features.test(xrCore::Feature::npc_simplified_shooting))
            return gate::off;
        if (Device.vCameraPosition.distance_to_sqr(pos) > _sqr(g_shells_3d_npc_dist))
            return gate::skip; // too far: neither a case nor the particles (those stop at 2 m anyway)
    }

    return gate::launch;
}

LPCSTR case_section(const shared_str& ammo_sect)
{
    if (!ammo_sect.size())
        return nullptr;
    LPCSTR shell_sect = READ_IF_EXISTS(pSettings, r_string, ammo_sect, "shell3d_sect", nullptr);
    return shell_sect && shell_sect[0] ? shell_sect : nullptr;
}

bool launch(LPCSTR shell_sect, const Fmatrix& src, const Fvector& pos_in, const eject_params& e, const Fvector& owner_vel, float hud_fov_k)
{
    // weapon frame, rotation only
    Fmatrix frame;
    frame.identity();
    frame.i.normalize_safe(src.i);
    frame.j.normalize_safe(src.j);
    frame.k.normalize_safe(src.k);

    // velocity in the weapon frame
    const Fvector vel_local{e.vel.x + ::Random.randFs(e.vel_disp.x), e.vel.y + ::Random.randFs(e.vel_disp.y), e.vel.z + ::Random.randFs(e.vel_disp.z)};
    Fvector vel;
    frame.transform_dir(vel, vel_local);

    Fvector pos = pos_in;

    if (hud_fov_k != 1.f)
    {
        // the HUD is drawn with its own FOV: scale view space x, y so the case starts where the port is on screen
        Fvector v;
        Device.mView.transform_tiny(v, pos);
        v.x *= hud_fov_k;
        v.y *= hud_fov_k;
        Device.mInvView.transform_tiny(pos, v);

        const float speed = vel.magnitude();
        Device.mView.transform_dir(v, vel);
        v.x *= hud_fov_k;
        v.y *= hud_fov_k;
        Device.mInvView.transform_dir(vel, v);
        if (vel.magnitude() > EPS_L)
            vel.normalize().mul(speed);
    }

    vel.mad(owner_vel, e.pvel_factor);

    // case rotation in the weapon frame
    Fvector angles{e.dir.x + ::Random.randFs(e.dir_disp.x), e.dir.y + ::Random.randFs(e.dir_disp.y), e.dir.z + ::Random.randFs(e.dir_disp.z)};
    angles.mul(PI / 180.f);
    Fmatrix local;
    local.setXYZ(angles);
    Fmatrix xform;
    xform.mul_43(frame, local);
    xform.c.set(pos);

    // the params' spin in the weapon frame, else a tumble around the weapon's up axis (the prop adds its own random ang_vel)
    Fvector spin;
    if (e.has_ang_vel)
    {
        const Fvector spin_local{e.ang_vel.x + ::Random.randFs(e.ang_vel_disp.x), e.ang_vel.y + ::Random.randFs(e.ang_vel_disp.y), e.ang_vel.z + ::Random.randFs(e.ang_vel_disp.z)};
        frame.transform_dir(spin, spin_local);
    }
    else
        spin.mul(frame.j, ::Random.randF(15.f, 30.f) * (::Random.randI(2) ? 1.f : -1.f));

    return Level().local_props().spawn(shell_sect, xform, vel, spin) != nullptr;
}

void turret::load(LPCSTR section)
{
    enable = READ_IF_EXISTS(pSettings, r_bool, section, "shell3d_enable", false);
    params = {};
    params.load(section);
    has_point = pSettings->line_exist(section, "shell3d_point");
    if (has_point)
        point = pSettings->r_fvector3(section, "shell3d_point");
}

bool turret::launch(bool actor, const CCartridge& ammo, const Fmatrix& fire_bone_xform, const Fvector& pivot, const Fvector& owner_vel) const
{
    if (!enable)
        return false;

    // the fire bone is at the muzzle: the case leaves at the receiver, the barrel pivot, unless the section names the point
    Fvector pos = pivot;
    if (has_point)
        fire_bone_xform.transform_tiny(pos, point);

    const gate g = check(actor, pos);
    if (g != gate::launch)
        return g == gate::skip;

    LPCSTR shell_sect = case_section(ammo.m_ammoSect);
    if (!shell_sect)
        return false;

    return shell3d::launch(shell_sect, fire_bone_xform, pos, params, owner_vel);
}
} // namespace shell3d

//////////////////////////////////////////////////////////////////////////
// CWeaponMagazined

void CWeaponMagazined::LoadShells3d(LPCSTR section)
{
    m_shell3d_enable = READ_IF_EXISTS(pSettings, r_bool, section, "shell3d_enable", false);
    m_shell3d_drop_on_reload = READ_IF_EXISTS(pSettings, r_bool, section, "shell3d_drop_on_reload", false);
    m_shell3d_timeout = READ_IF_EXISTS(pSettings, r_u32, section, "shell3d_timeout", 0);
    m_shell3d_reload_delay = READ_IF_EXISTS(pSettings, r_u32, section, "shell3d_reload_delay", 0);
    m_shell3d_drop_on_unjam = READ_IF_EXISTS(pSettings, r_bool, section, "shell3d_drop_on_unjam", false);
    m_shell3d_timeout_unjam = READ_IF_EXISTS(pSettings, r_u32, section, "shell3d_timeout_unjam", 0);

    m_shell3d_world = {};
    m_shell3d_world.load(section);

    // the HUD section falls back to the world keys
    m_shell3d_hud = m_shell3d_world;
    if (hud_sect.size() && pSettings->section_exist(hud_sect))
        m_shell3d_hud.load(hud_sect.c_str());
}

bool CWeaponMagazined::LaunchShell3d(const Fvector& play_pos)
{
    if (!m_shell3d_enable || m_magazine.empty())
        return false;

    const shell3d::gate g = shell3d::check(ParentIsActor(), play_pos);
    if (g != shell3d::gate::launch)
        return g == shell3d::gate::skip;

    // the cartridge being fired is still in the magazine at OnShot (FireTrace pops it)
    LPCSTR shell_sect = shell3d::case_section(m_magazine.back().m_ammoSect);
    if (!shell_sect)
        return false;

    if (m_shell3d_drop_on_unjam)
    {
        if (m_shell3d_timeout_unjam > 0)
            m_shell3d_queue.push_back({Device.dwTimeGlobal + m_shell3d_timeout, shell_sect});
        else
            EjectShell3d(shell_sect);
    }

    // misfire: the case stays in the chamber
    if (IsMisfire())
        return true;

    // break action, revolvers: the cases fall at the reload (OnStateSwitchShells3d)
    if (m_shell3d_drop_on_reload)
    {
        if (m_shell3d_spent.size() < max_spent)
            m_shell3d_spent.emplace_back(shell_sect);
        return true;
    }

    // bolt / pump action: the case leaves when the action moves
    if (m_shell3d_timeout > 0)
    {
        m_shell3d_queue.push_back({Device.dwTimeGlobal + m_shell3d_timeout, shell_sect});
        return true;
    }

    // false: no launch point in this mode, the particles play as before
    return EjectShell3d(shell_sect);
}

bool CWeaponMagazined::EjectShell3d(LPCSTR shell_sect)
{
    const Fvector pos = get_LastSP();

    // a timed eject of an NPC that walked out of the gate in the meantime
    if (shell3d::check(ParentIsActor(), pos) != shell3d::gate::launch)
        return false;

    const bool hud = GetHUDmode();

    Fmatrix src;
    float hud_fov_k = 1.f;
    if (hud)
    {
        const attachable_hud_item* hi = HudItemData();
        if (!hi || !hi->m_measures.m_prop_flags.test(hud_item_measures::e_shell_point))
            return false;
        src.set(hi->m_item_transform);

        // the HUD is drawn with its own projection (psHUD_FOV)
        if (!fis_zero(Device.mProject._22))
            hud_fov_k = Device.mProject_hud._22 / Device.mProject._22;
    }
    else
    {
        if (!m_bHasShellPoint)
            return false;
        src.set(XFORM());
    }

    // owner velocity (the weapon's own is zero while held)
    Fvector owner_vel;
    if (auto* owner = smart_cast<CPhysicsShellHolder*>(H_Root()); owner && owner != this)
        owner->PHGetLinearVell(owner_vel);
    else
        PHGetLinearVell(owner_vel);

    return shell3d::launch(shell_sect, src, pos, hud ? m_shell3d_hud : m_shell3d_world, owner_vel, hud_fov_k);
}

void CWeaponMagazined::UpdateShells3d()
{
    if (m_shell3d_queue.empty())
        return;

    // dropped, hidden or switched off: the pending cases are gone
    if (!H_Parent() || IsHidden() || !g_shells_3d || !g_pGameLevel)
    {
        m_shell3d_queue.clear();
        return;
    }

    // not sorted (reload drops after shot ejects): launch every due entry
    const u32 now = Device.dwTimeGlobal;
    for (auto it = m_shell3d_queue.begin(); it != m_shell3d_queue.end();)
    {
        if (it->time > now)
        {
            ++it;
            continue;
        }
        const shared_str section = it->section;
        it = m_shell3d_queue.erase(it);
        EjectShell3d(section.c_str());
    }
}

void CWeaponMagazined::OnStateSwitchShells3d(u32 S)
{
    switch (S)
    {
    case eReload:
        // the action opens: every spent case falls (tri-state reloads switch here per stage, the list is empty after the first)
        if (!m_shell3d_spent.empty())
        {
            u32 time = Device.dwTimeGlobal + m_shell3d_reload_delay;
            for (const shared_str& section : m_shell3d_spent)
            {
                m_shell3d_queue.push_back({time, section});
                time += ::Random.randI(20, 60);
            }
            m_shell3d_spent.clear();
        }
        break;
    case eHidden: m_shell3d_queue.clear(); break;
    }
}
