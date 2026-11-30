////////////////////////////////////////////////////////////////////////////
//	Module 		: WeaponShells.h
//	Description : 3D weapon cases (spent shells): a local prop (LocalProp.h) per shot instead of the shell particles, for ammo with
//	              shell3d_sect. Shared by the hand weapons (CWeaponMagazined) and the turrets (CWeaponStatMgun, CCarWeapon).
//	              Port of NS_OGSR_Engine (db1dcc32e and its follow-ups: crash fix, turret cases, eject spin keys).
////////////////////////////////////////////////////////////////////////////

#pragma once

class CCartridge;

extern int g_shells_3d;
extern int g_shells_3d_npc;
extern float g_shells_3d_npc_dist;

namespace shell3d
{
// eject keys of a world or HUD section (opogsr's keys and meaning: velocity in the weapon frame, x right, y up, z forward)
struct eject_params
{
    Fvector dir{}; // case rotation in the weapon frame, degrees (x, y, z)
    Fvector dir_disp{10.f, 10.f, 10.f}; // +- degrees per axis
    Fvector vel{1.8f, 1.4f, 0.2f}; // m/s
    Fvector vel_disp{0.4f, 0.4f, 0.3f}; // +- m/s per axis
    float pvel_factor{1.f}; // share of the owner's velocity added
    // shells_3d_ang_vel (+ _disp): the case's spin in the weapon frame, rad/s, instead of the random tumble about the up axis
    bool has_ang_vel{};
    Fvector ang_vel{};
    Fvector ang_vel_disp{};

    void load(LPCSTR section);
};

enum class gate : u8
{
    off, // no case: the shell particles play as before
    skip, // no case and no particles (an NPC beyond the distance)
    launch,
};

// cvars and the NPC gate at the case position (actor: the user of the weapon is the actor)
gate check(bool actor, const Fvector& pos);

// shell3d_sect of an ammo section, null when it has none
LPCSTR case_section(const shared_str& ammo_sect);

// one case at pos: velocity and rotation from the params in the weapon frame of src (its scale ignored), plus owner_vel * pvel_factor,
// a tumble around the weapon's up axis (or the params' ang_vel); hud_fov_k != 1: the start point and direction scaled in view space x, y
// (the HUD is drawn with its own FOV, the case is a world object)
bool launch(LPCSTR shell_sect, const Fmatrix& src, const Fvector& pos, const eject_params& e, const Fvector& owner_vel, float hud_fov_k = 1.f);

// eject keys of a turret (stationary gun, car gun): shell3d_enable, shells_3d_*, shell3d_point
struct turret
{
    eject_params params;
    bool enable{true};
    bool has_point{};
    Fvector point{}; // shell3d_point: eject point in the fire bone frame (m); without it the barrel pivot

    void load(LPCSTR section);

    // true: a case went (or the NPC gate skipped it), the particles are not played
    bool launch(bool actor, const CCartridge& ammo, const Fmatrix& fire_bone_xform, const Fvector& pivot, const Fvector& owner_vel) const;
};
} // namespace shell3d
