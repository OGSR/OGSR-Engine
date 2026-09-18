#include "stdafx.h"

#include "IGame_Persistent.h"
#include "environment.h"
#include "x_ray.h"
#include "IGame_Level.h"
#include "XR_IOConsole.h"
#include "Render.h"
#include "ps_instance.h"
#include "CustomHUD.h"
#include "perlin.h"

ENGINE_API IGame_Persistent* g_pGamePersistent = NULL;

ENGINE_API bool IsMainMenuActive() { return g_pGamePersistent && g_pGamePersistent->m_pMainMenu && g_pGamePersistent->m_pMainMenu->IsActive(); }

ENGINE_API BOOL g_prefetch{TRUE};

IGame_Persistent::IGame_Persistent()
{
    Device.seqAppStart.Add(this);
    Device.seqAppEnd.Add(this);
    Device.seqFrame.Add(this, REG_PRIORITY_HIGH + 1);
    Device.seqAppActivate.Add(this);
    Device.seqAppDeactivate.Add(this);

    m_pMainMenu = NULL;

    PerlinNoise1D = xr_new<CPerlinNoise1D>(Random.randI(0, 0xFFFF));
    PerlinNoise1D->SetOctaves(2);
    PerlinNoise1D->SetAmplitude(0.66666f);

    pEnvironment = xr_new<CEnvironment>();
}

IGame_Persistent::~IGame_Persistent()
{
    Device.seqFrame.Remove(this);
    Device.seqAppStart.Remove(this);
    Device.seqAppEnd.Remove(this);
    Device.seqAppActivate.Remove(this);
    Device.seqAppDeactivate.Remove(this);
    xr_delete(pEnvironment);
}

void IGame_Persistent::OnAppActivate() {}

void IGame_Persistent::OnAppDeactivate() {}

void IGame_Persistent::OnAppStart() { Environment().load(); }

void IGame_Persistent::OnAppEnd()
{
    Environment().unload();

    OnGameEnd();
}

void IGame_Persistent::PreStart(LPCSTR op)
{
    string256 prev_type;
    params new_game_params;
    strcpy_s(prev_type, m_game_params.m_game_type);
    new_game_params.parse_cmd_line(op);

    // change game type
    if (0 != xr_strcmp(prev_type, new_game_params.m_game_type))
    {
        OnGameEnd();
    }
}
void IGame_Persistent::Start(LPCSTR op)
{
    string256 prev_type;
    strcpy_s(prev_type, m_game_params.m_game_type);

    m_game_params.parse_cmd_line(op);

    if ((0 != xr_strcmp(prev_type, m_game_params.m_game_type)))
    {
        if (*m_game_params.m_game_type)
            OnGameStart();
    }
    else
        UpdateGameType();

    VERIFY(ps_destroy.empty());
}

void IGame_Persistent::Disconnect()
{
    // clear "need to play" particles
    destroy_particles(true);

    if (g_hud)
        g_hud->OnDisconnected();

    if (CApplication::CheckCsCopMode() || !g_prefetch) // очистка при выходе из игры в главное меню
    {
        ObjectPool.clear();
    }
}

void IGame_Persistent::OnGameStart()
{
    LoadTitle("st_prefetching_objects");

    if (!g_prefetch)
        return;

    // prefetch game objects & models
    float p_time = 1000.f * Device.GetTimerGlobal()->GetElapsed_sec();
    u32 mem_0 = Memory.mem_usage();

    Log("Loading objects...");
    ObjectPool.prefetch();
    Log("Loading models...");
    Render->models_Prefetch();

    p_time = 1000.f * Device.GetTimerGlobal()->GetElapsed_sec() - p_time;
    u32 p_mem = Memory.mem_usage() - mem_0;

    Msg("* [prefetch] time:    %d ms", iFloor(p_time));
    Msg("* [prefetch] memory:  %dKb", p_mem / 1024);
}

void IGame_Persistent::OnGameEnd()
{
    ObjectPool.clear();
    Render->models_Clear(TRUE);
}

void IGame_Persistent::OnFrame()
{
    ZoneScoped;

    if (!Device.Paused() || Device.dwPrecacheFrame)
    {
        Environment().OnFrame();
        UpdateHudRaindrops();
        UpdateRainGloss();
    }

    Device.Statistic->Particles_starting = ps_needtoplay.size();
    Device.Statistic->Particles_active = ps_active.size();
    Device.Statistic->Particles_destroy = ps_destroy.size();

    // Play req particle systems
    std::erase_if(ps_needtoplay, [](auto* psi) {
        psi->Play(false);
        return true;
    });

    // Destroy inactive particle systems
    while (!ps_destroy.empty())
    {
        auto& psi = *ps_destroy.begin();
        R_ASSERT(psi);
        if (psi->Locked())
        {
            Log("--locked");
            break;
        }
        psi->PSI_internal_delete();
    }

#pragma todo("SIMP: пока убрано")
//    Device.add_to_seq_parallel(fastdelegate::MakeDelegate(this, &IGame_Persistent::ProcessParticlesCreate));
}

void IGame_Persistent::destroy_particles(const bool& all_particles) // this for level unload or disconnect
{
    ps_needtoplay.clear();

    {
#pragma todo("SIMP: пока убрано")
//        Device.remove_from_seq_parallel(fastdelegate::MakeDelegate(this, &IGame_Persistent::ProcessParticlesCreate));

        ps_needtocreate.clear();
    }

    while (!ps_destroy.empty())
    {
        auto& psi = *ps_destroy.begin();
        R_ASSERT(psi);
        VERIFY(!psi->Locked());
        psi->PSI_internal_delete();
    }

    // delete active particles
    if (all_particles)
    {
        while (!ps_active.empty())
            (*ps_active.begin())->PSI_internal_delete();
    }
    else
    {
        size_t processed = 0;
        auto iter = ps_active.rbegin();
        while (iter != ps_active.rend())
        {
            const auto size = ps_active.size();

            auto& object = *(iter++);

            if (object->destroy_on_game_load())
                object->PSI_internal_delete();

            if (size != ps_active.size())
            {
                iter = ps_active.rbegin();
                std::advance(iter, processed);
            }
            else
            {
                processed++;
            }
        }
    }
}

void IGame_Persistent::models_savePrefetch() { Render->models_savePrefetch(); }

void IGame_Persistent::ProcessParticlesCreate()
{
    if (!ps_needtocreate.empty())
    {
        //Msg("ProcessParticlesCreate fire");
        ZoneScoped;
#pragma todo("SIMP: пока убрано")
        /*for (const auto& ps : ps_needtocreate)
        {
            ps->PerformCreate();
        }*/

        ps_needtocreate.clear();
    }
}

// Interactive grass and bushes (benders, SSS 15.4; agent/render_PLAN_bend_map.md): a pool of benders, entry 0 the actor. Callers keep
// the index of their walking bender (0: none) and check it with GrassBenderFind: explosions take an entry from a walking bender when
// the pool is full. GrassBendersFrame packs the ones the bend map gets once per frame
IGame_Persistent::GrassBender* IGame_Persistent::GrassBenderFind(const size_t idx, const u16 id)
{
    if (idx == 0 || idx >= std::size(m_grass_benders))
        return nullptr;
    GrassBender& b = m_grass_benders[idx];
    return b.used && b.kind == GrassBender::kWalk && b.id == id ? &b : nullptr;
}

size_t IGame_Persistent::GrassBendersFree() const
{
    for (size_t idx = 1; idx < std::size(m_grass_benders); ++idx)
        if (!m_grass_benders[idx].used)
            return idx;
    return 0;
}

void IGame_Persistent::GrassBendersSetActor(const Fvector* position)
{
    GrassBender& b = m_grass_benders[0];
    if (!position)
    {
        b = {};
        return;
    }
    b.used = true;
    b.kind = GrassBender::kWalk;
    b.pos = *position;
    b.radius_cur = -1.f; // the default radius and strength
    b.dir.set(0.f, -99.f, 0.f);
    b.str = 1.f;
}

void IGame_Persistent::GrassBendersUpdate(const u16 id, size_t& data_idx, u32& data_frame, const Fvector& position, const float init_radius, const float init_str)
{
    if (ps_ssfx_grass_interactive.y < 1.f) // Interactive grass disabled
        return;

    ZoneScoped;

    if (Device.dwFrame < data_frame)
    {
        // Just update position if not NULL
        if (data_idx)
        {
            if (GrassBender* b = GrassBenderFind(data_idx, id))
                b->pos = position;
            else
            {
                // An explosion took the entry: unassign and try to get one later
                data_idx = 0;
                data_frame = Device.dwFrame + Random.randI(10, 35);
            }
        }

        return;
    }

    // Wait some random frames to split the checks
    data_frame = Device.dwFrame + Random.randI(10, 35);
    // Check Distance
    if (position.distance_to_xz_sqr(Device.vCameraPosition) > ps_ssfx_grass_interactive.z)
    {
        // only its own entry: an explosion may have taken it since the last check (the old code reset whatever bender was there)
        if (GrassBenderFind(data_idx, id))
            GrassBendersRemoveByIndex(data_idx);
        data_idx = 0;
        return;
    }

    // No view frustum test: a bender just outside the view bends the grass and bushes in it and their shadows (render_PLAN_bend_map.md P5)
    if (GrassBender* b = GrassBenderFind(data_idx, id))
    {
        // Already there, let's add more time to re-check
        data_frame += 60;
        b->pos = position;
        return;
    }

    data_idx = GrassBendersFree();
    if (!data_idx)
        return;

    GrassBender& b = m_grass_benders[data_idx];
    GrassBendersSet(b, GrassBender::kWalk, id, position, {0.f, -99.f, 0.f}, 0.f, 0.f, 0.f, init_radius, BENDER_ANIM_DEFAULT, true);
    b.str_target = init_str;
    b.radius_cur = init_radius;
}

void IGame_Persistent::GrassBendersAddExplosion(const u16 id, const Fvector& position, const Fvector3& dir, const float fade, const float speed, const float intensity,
                                                const float radius)
{
    if (ps_ssfx_grass_interactive.y < 1.f)
        return;

    // A free entry, else (the pool is full) the weakest one that is not an explosion
    size_t idx = GrassBendersFree();
    if (!idx)
    {
        for (size_t i = 1; i < std::size(m_grass_benders); ++i)
        {
            const GrassBender& c = m_grass_benders[i];
            if (c.kind != GrassBender::kExplosion && (!idx || std::abs(c.str) < std::abs(m_grass_benders[idx].str)))
                idx = i;
        }
        if (!idx)
            return;
    }

    GrassBender& b = m_grass_benders[idx];
    GrassBendersSet(b, GrassBender::kExplosion, id, position, dir, fade, speed, intensity, radius, BENDER_ANIM_EXPLOSION, true);
    b.str_target = intensity;
}

void IGame_Persistent::GrassBendersAddShot(const u16 id, const Fvector& position, const Fvector3& dir, const float fade, const float speed, const float intensity,
                                           const float radius)
{
    // Is disabled?
    if (ps_ssfx_grass_interactive.y < 1.f || intensity <= 0.0f)
        return;

    // Check distance
    if (position.distance_to_xz_sqr(Device.vCameraPosition) > ps_ssfx_grass_interactive.z)
        return;

    // Already exist, just update and increase intensity
    for (size_t idx = 1; idx < std::size(m_grass_benders); ++idx)
    {
        GrassBender& b = m_grass_benders[idx];
        if (b.used && b.kind == GrassBender::kShot && b.id == id)
        {
            GrassBendersSet(b, GrassBender::kShot, id, position, dir, fade, speed, b.str, radius, BENDER_ANIM_EXPLOSION, false);
            b.str_target += intensity;
            return;
        }
    }

    if (const size_t idx = GrassBendersFree())
    {
        GrassBender& b = m_grass_benders[idx];
        GrassBendersSet(b, GrassBender::kShot, id, position, dir, fade, speed, 0.001f, radius, BENDER_ANIM_EXPLOSION, true);
        b.str_target = intensity;
    }
}

void IGame_Persistent::GrassBendersUpdateAnimations()
{
    for (size_t idx = 1; idx < std::size(m_grass_benders); ++idx)
    {
        GrassBender& b = m_grass_benders[idx];
        if (!b.used || b.radius == 0.f)
            continue;

        switch (b.anim)
        {
        case BENDER_ANIM_EXPLOSION: // Internal Only ( You can use BENDER_ANIM_PULSE for anomalies )
        {
            // Radius
            b.time += Device.fTimeDelta * b.speed;
            b.radius_cur = b.radius * std::min(1.0f, b.time);

            b.str_target = std::min(1.0f, b.str_target);

            // Easing
            const float diff = std::max(0.1f, abs(b.str - b.str_target));

            // Intensity
            if (b.str_target <= b.str)
            {
                b.str -= Device.fTimeDelta * b.fade * diff;
            }
            else
            {
                b.str += Device.fTimeDelta * b.speed * diff;

                if (b.str >= b.str_target)
                    b.str_target = 0;
            }

            // Remove Bender
            if (b.str < 0.0f)
                GrassBendersReset(idx);

            break;
        }

        case BENDER_ANIM_WAVY: {
            // Anim Speed
            b.time += Device.fTimeDelta * 1.5f * b.speed;

            // Curve
            float curve = sin(b.time);

            // Intensity using curve
            b.str = curve * cos(curve * 1.4f) * 1.8f * b.str_target;

            break;
        }

        case BENDER_ANIM_SUCK: {
            // Anim Speed
            b.time += Device.fTimeDelta * b.speed;

            // Perlin Noise
            float curve = std::clamp(PerlinNoise1D->GetContinious(b.time) + 0.5f, 0.f, 1.f) * -1.0f;

            // Intensity using Perlin
            b.str = curve * b.str_target;

            break;
        }

        case BENDER_ANIM_BLOW: {
            // Anim Speed
            b.time += Device.fTimeDelta * 1.2f * b.speed;

            // Perlin Noise
            float curve = std::clamp(PerlinNoise1D->GetContinious(b.time) + 1.0f, 0.f, 2.0f) * 0.25f;

            // Intensity using Perlin
            b.str = curve * b.str_target;

            break;
        }

        case BENDER_ANIM_PULSE: {
            // Anim Speed
            b.time += Device.fTimeDelta * b.speed;

            // Radius
            b.radius_cur = b.radius * std::min(1.0f, b.time);

            // Diminish intensity when radius target is reached
            if (b.radius_cur >= b.radius)
                b.str += GrassBenderToValue(b.str, 0.0f, b.speed * 0.6f, true);

            // Loop when intensity is <= 0
            if (b.str <= 0.0f)
            {
                b.str = b.str_target;
                b.radius_cur = 0.0f;
                b.time = 0.0f;
            }

            break;
        }

        case BENDER_ANIM_DEFAULT: {
            // Just fade to target strength
            b.str += GrassBenderToValue(b.str, b.str_target, 2.0f, true);

            break;
        }
        }
    }
}

void IGame_Persistent::GrassBendersRemoveByIndex(size_t& idx)
{
    if (idx != 0)
    {
        GrassBendersReset(idx);
        idx = 0;
    }
}

void IGame_Persistent::GrassBendersPlace(const u16 id, const Fvector& position, const Fvector3& dir, const float radius, const float strength)
{
    if (ps_ssfx_grass_interactive.y < 1.f)
        return;

    size_t at = 0;
    for (size_t idx = 1; !at && idx < std::size(m_grass_benders); ++idx)
        if (m_grass_benders[idx].used && m_grass_benders[idx].kind == GrassBender::kPlaced && m_grass_benders[idx].id == id)
            at = idx;
    if (!at)
        at = GrassBendersFree();
    if (!at)
    {
        Msg("! GrassBendersPlace: no free entry for [%u]", id);
        return;
    }

    GrassBender& b = m_grass_benders[at];
    const float r = radius > 0.f ? radius : -1.f;
    GrassBendersSet(b, GrassBender::kPlaced, id, position, dir, 0.f, 0.f, strength, r, BENDER_ANIM_DEFAULT, false);
    b.radius_cur = r;
    b.str_target = strength;
}

void IGame_Persistent::GrassBendersRemoveById(const u16 id)
{
    // Search by Object ID ( Used when removing benders CPHMovementControl::DestroyCharacter() ): walking, shots, placed; explosions run out
    for (size_t idx = 1; idx < std::size(m_grass_benders); ++idx)
        if (m_grass_benders[idx].used && m_grass_benders[idx].kind != GrassBender::kExplosion && m_grass_benders[idx].id == id)
            GrassBendersReset(idx);
}

void IGame_Persistent::GrassBendersReset(const size_t idx) { m_grass_benders[idx] = {}; }

void IGame_Persistent::GrassBendersSet(GrassBender& b, const GrassBender::Kind kind, const u16 id, const Fvector& position, const Fvector3& dir, const float fade,
                                       const float speed, const float intensity, const float radius, const GrassBenders_Anim anim, const bool resetTime)
{
    b.used = true;
    b.kind = kind;
    b.id = id;
    b.pos = position;
    b.anim = static_cast<s8>(anim);
    b.radius = radius;
    b.fade = fade;
    b.speed = speed;
    b.dir = dir;
    b.str = intensity;
    if (resetTime)
    {
        b.radius_cur = 0.01f;
        b.time = 0.f;
    }
}

void IGame_Persistent::GrassBendersFrame()
{
    ZoneScoped;

    // The bend map (render_PLAN_bend_map.md) sums the benders, so their order doesn't matter; the previous frame is the map's own copy
    GRASS_BENDERS_GPU& g = grass_benders_gpu;
    g = {};

    if (ps_ssfx_grass_interactive.y >= 1.f)
    {
        struct Candidate
        {
            float dist;
            Fvector4 pos, dir;
        };
        Candidate list[GRASS_BENDERS_MAX];
        size_t n = 0;

        // Benders with no strength move nothing, they are left out
        for (size_t idx = 0; idx < std::size(m_grass_benders); ++idx)
        {
            const GrassBender& b = m_grass_benders[idx];
            if (!b.used || b.str == 0.f)
                continue;
            const float dist = idx == 0 ? -1.f : b.pos.distance_to_sqr(Device.vCameraPosition); // the actor always
            list[n++] = {dist, {b.pos.x, b.pos.y, b.pos.z, b.radius_cur}, {b.dir.x, b.dir.y, b.dir.z, b.str}};
        }

        // The nearest ones up to ssfx_grass_interactive.y
        g.count = static_cast<u32>(std::min({n, std::size(g.pos), static_cast<size_t>(ps_ssfx_grass_interactive.y)}));
        if (n > g.count)
            std::nth_element(list, list + g.count, list + n, [](const Candidate& a, const Candidate& b) { return a.dist < b.dist; });
        for (u32 i = 0; i < g.count; ++i)
        {
            g.pos[i] = list[i].pos;
            g.dir[i] = list[i].dir;
        }
    }

    TracyPlot("grass benders", static_cast<s64>(g.count));
}

float IGame_Persistent::GrassBenderToValue(float& current, const float go_to, const float intensity, const bool use_easing)
{
    float diff = abs(current - go_to);

    float r_value = Device.fTimeDelta * intensity * (use_easing ? std::min(0.5f, diff) : 1.0f);

    if (diff - r_value <= 0)
    {
        current = go_to;
        return 0;
    }

    return current < go_to ? r_value : -r_value;
}

bool IGame_Persistent::IsActorInHideout()
{
    static bool actor_in_hideout = true;
    static u32 last_ray_pick_time = Device.dwTimeGlobal;
    if (Device.dwTimeGlobal > (last_ray_pick_time + 1000))
    { // Апдейт рейтрейса - раз в секунду. Чаще апдейтить нет смысла.
        last_ray_pick_time = Device.dwTimeGlobal;

        collide::rq_result RQ;
        actor_in_hideout = !!g_pGameLevel->ObjectSpace.RayPick(Device.vCameraPosition, Fvector{0.f, 1.f, 0.f}, 50.f, collide::rqtBoth, RQ, g_pGameLevel->CurrentViewEntity());
    }
    return actor_in_hideout;
}

void IGame_Persistent::UpdateHudRaindrops() const
{
    const struct // Настройки
    {
        float density = ps_ssfx_hud_drops_1_cfg.x; // Quantity of drops
        float reflection_str = ps_ssfx_hud_drops_1_cfg.y; // Refrelction intensity
        float refraction_str = ps_ssfx_hud_drops_1_cfg.z; // Refraction intensity
        float animation_speed = ps_ssfx_hud_drops_1_cfg.w; // Speed of the drops animation
        float buildup = ps_ssfx_hud_drops_2_cfg.x; // Drops build up speed
        float drying = ps_ssfx_hud_drops_2_cfg.y; // Drying speed
        float size = ps_ssfx_hud_drops_2_cfg.z; // Size of the drops
        float gloss = ps_ssfx_hud_drops_2_cfg.w; // Raindrops gloss intensity
        float extra_gloss{ps_ssfx_gloss_minmax.z}; // Extra gloss to the weapons HUD elements when raining
    } ssfx_default_settings;

    const float ssfx_hud_raindrops_density = ssfx_default_settings.density;
    const float ssfx_hud_raindrops_refle = 30.f * ssfx_default_settings.reflection_str;
    const float ssfx_hud_raindrops_refra = 0.05f * ssfx_default_settings.refraction_str;
    const float ssfx_hud_raindrops_anim_speed = 0.02f * ssfx_default_settings.animation_speed;
    const float ssfx_hud_raindrops_build_speed = 0.1f * ssfx_default_settings.buildup;
    const float ssfx_hud_raindrops_drying_speed = 0.1f * ssfx_default_settings.drying;
    const float ssfx_hud_raindrops_size = ssfx_default_settings.size;
    const float ssfx_hud_raindrops_gloss = ssfx_default_settings.gloss;
    const float ssfx_hud_raindrops_extragloss = ssfx_default_settings.extra_gloss;

    const float val_density = 0.15f * (3.5f - ssfx_hud_raindrops_density); // 0.5 ~3.0
    const float val_texsize = 2.0f - ssfx_hud_raindrops_size;

    ps_ssfx_hud_drops_2.set(val_density, val_texsize, ssfx_hud_raindrops_extragloss, ssfx_hud_raindrops_gloss);
    // Msg("--ps_ssfx_hud_drops_2: [%f, %f, %f, %f]", val_density, val_texsize, ssfx_hud_raindrops_extragloss, ssfx_hud_raindrops_gloss);

    /////////////////////////////////////////////////////////////////////////////////////////////////////////////////

    static float drops_int{}, drops_anim{};

    const float Rain_factor = pEnvironment->CurrentEnv->rain_density;

    // Don 't do anything if intensity of drops is <= 0 and isn' t raining
    if (Rain_factor <= 0.f && drops_int <= 0.f)
        return;

    const float delta_time = Device.fTimeDelta;

    if (Rain_factor > 0.f)
    {
        if (!IsActorInHideout())
        {
            // Use rain intensity factor to slowdown <->speedup rain animation
            float rain_speed_factor = (1.5f - Rain_factor) * 10.f;
            drops_anim = drops_anim + ssfx_hud_raindrops_anim_speed * delta_time / rain_speed_factor;
            drops_int = drops_int + ssfx_hud_raindrops_build_speed * delta_time / 100.f;
        }
        else
        {
            drops_int = drops_int - ssfx_hud_raindrops_drying_speed * delta_time / 100.f;
        }
    }
    else
    {
        drops_int = drops_int - ssfx_hud_raindrops_drying_speed * delta_time / 100.f;
    }

    // Saturate drops intensity
    drops_int = std::clamp(drops_int, 0.0f, 1.0f);

    // Reset after 99k
    if (drops_anim > 99000.f)
        drops_anim = 0.f;

    // Update shader data
    ps_ssfx_hud_drops_1.set(drops_anim, psDeviceFlags.test(rs_SSFX_HUD_RAINDROPS) ? drops_int : 0.f, ssfx_hud_raindrops_refle, ssfx_hud_raindrops_refra);
    // Msg("~~ps_ssfx_hud_drops_1: [%f, %f, %f, %f]", drops_anim, drops_int, ssfx_hud_raindrops_refle, ssfx_hud_raindrops_refra);
}

void IGame_Persistent::UpdateRainGloss() const
{
    const struct // Настройки
    {
        bool auto_gloss{!fis_zero(ps_ssfx_lightsetup_1.z)}; // Automatic adjustment of gloss based on wetness.
        float auto_gloss_max{ps_ssfx_lightsetup_1.w}; // Value to control the maximum value of gloss when full wetness is reached. ( 0 = 0% | 1 = 100% )

        float ripples_size{ps_ssfx_wetsurfaces_1_cfg.x};
        float ripples_speed{ps_ssfx_wetsurfaces_1_cfg.y};
        float ripples_min_speed{ps_ssfx_wetsurfaces_1_cfg.z};
        float ripples_intensity{ps_ssfx_wetsurfaces_1_cfg.w};

        float waterfall_size{ps_ssfx_wetsurfaces_2_cfg.x};
        float waterfall_speed{ps_ssfx_wetsurfaces_2_cfg.y};
        float waterfall_min_speed{ps_ssfx_wetsurfaces_2_cfg.z};
        float waterfall_intensity{ps_ssfx_wetsurfaces_2_cfg.w};
    } ssfx_default_settings;

    if (ssfx_default_settings.auto_gloss)
    {
        const float Wetness_gloss =
            ps_ssfx_gloss_minmax.x + std::max(ssfx_default_settings.auto_gloss_max - ps_ssfx_gloss_minmax.x, 0.f) * pEnvironment->wetness_factor;

        ps_ssfx_gloss_factor = Wetness_gloss * 0.96f;
    }
    else
    {
        ps_ssfx_gloss_factor = 0.f;
    }

    const float ripples_size = std::max(2.0f - ssfx_default_settings.ripples_size, 0.01f); // Change how the value works to be more intuitive(<1.0 smaller |> 1.0 bigger)
    ps_ssfx_wetsurfaces_1.set(ripples_size, ssfx_default_settings.ripples_speed, ssfx_default_settings.ripples_min_speed, ssfx_default_settings.ripples_intensity);

    const float waterfall_size =
        std::max(2.0f - ssfx_default_settings.waterfall_size, 0.01f); // Change how the value works to be more intuitive(<1.0 smaller |> 1.0 bigger)
    ps_ssfx_wetsurfaces_2.set(waterfall_size, ssfx_default_settings.waterfall_speed, ssfx_default_settings.waterfall_min_speed, ssfx_default_settings.waterfall_intensity);
}

void IGame_Persistent::OnAssetsChanged() { Device.m_pRender->OnAssetsChanged(); }