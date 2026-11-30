////////////////////////////////////////////////////////////////////////////
//	Module 		: LocalProp.h
//	Description : spawn-and-drop physical object that lives only on the client: spent cases (WeaponShells.h), script debris.
//	              No server / A-Life entity, never saved, no net events, cannot be picked up; removed after its lifetime,
//	              when the count cap evicts it, and with the level.
//	              Port of NS_OGSR_Engine's local props (03aec9401) with its fixes (6338fc303: name_replace, ray_pick).
////////////////////////////////////////////////////////////////////////////

#pragma once

#include "physic_item.h"

// cap groups: each has its own live count cap (g_local_props_max, g_shells_3d_max), a burst of cases does not evict a script's props
enum class ELocalPropGroup : u8
{
    general,
    shells,
    count
};

class CLocalProp : public CPhysicItem
{
    typedef CPhysicItem inherited;

public:
    CLocalProp() = default;
    virtual ~CLocalProp();

    virtual void Load(LPCSTR section) override;
    virtual BOOL net_Spawn(CSE_Abstract* DC) override;
    virtual void net_Destroy() override;
    virtual void shedule_Update(u32 dt) override;
    virtual void create_physic_shell() override;

    // client only: nothing goes into a save, no AI locations
    virtual BOOL net_SaveRelevant() override { return FALSE; }
    virtual BOOL UsedAI_Locations() override { return FALSE; }

    // local removal: never GE_DESTROY (the server does not know the object)
    virtual void DestroyObject() override { Remove(); }

    virtual CLocalProp* cast_local_prop() override { return this; }

    // contact sounds (physics_game.cpp): own player, volume from the contact speed (collide_snd_vol)
    virtual CPHSoundPlayer* ph_sound_player() override { return m_sound_player; }
    virtual bool CollideSndVolume(float normal_speed, float& volume) const override;

    // called by CLocalPropManager right after net_Spawn
    void Launch(const Fvector& lin_vel, const Fvector& ang_vel);

    void Remove();
    bool IsRemoving() const { return m_removing; }

    ELocalPropGroup Group() const { return m_group; }

    // cap_group key of a prop section (general when missing)
    static ELocalPropGroup ReadGroup(LPCSTR section);

private:
    enum class EShape : u8
    {
        model, // bone shapes of the model
        box, // bounding box of the visual
        sphere, // box with two spheres (rolls like a can or a case)
    };

    EShape m_shape{EShape::model};
    float m_lifetime{10.f}; // s, 0 = until evicted by the cap
    float m_ang_vel{}; // random spin magnitude, rad/s, added to the launch angular velocity
    float m_mass{}; // kg, 0 = from the model
    shared_str m_material; // game material override, empty = from the model
    bool m_sleep_remove{}; // remove as soon as the body falls asleep after landing
    bool m_ray_pick{true}; // false: not collideable for ray / sphere queries (bullets, HUD collision, crosshair); ODE contacts stay
    ELocalPropGroup m_group{ELocalPropGroup::general};
    // collide_snd_vol = <volume at rest>, <volume at speed>, <that speed, m/s along the normal>; x < 0: off (the default volume by
    // speed and sqrt(mass) never lets a 10 g case be heard)
    Fvector m_collide_snd_vol{-1.f, -1.f, -1.f};
    CPHSoundPlayer* m_sound_player{};

    float m_spawn_time_global{};
    bool m_removing{};
};

class CLocalPropManager
{
public:
    CLocalPropManager() = default;
    ~CLocalPropManager();

    // spawns a prop of `section` (class = L_PROP) at `xform`; null when the section is not a local prop
    CLocalProp* spawn(LPCSTR section, const Fmatrix& xform, const Fvector& lin_vel, const Fvector& ang_vel);

    // removes every prop (level unload)
    void clear();

    // CLocalProp::net_Destroy
    void on_destroy(CLocalProp* prop);

    // props not being removed, all groups
    u32 count() const;
    void dump_stats() const;

private:
    u32 live_count(ELocalPropGroup group) const;

    xr_vector<CLocalProp*> m_props; // spawn order, oldest first

    struct section_stats
    {
        u32 spawned{};
        u32 evicted{};
        u32 expired{};
    };
    xr_map<shared_str, section_stats> m_stats;

    friend class CLocalProp;
};

extern int g_local_props_max;
extern int g_shells_3d_max;
