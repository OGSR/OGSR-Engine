/**
 * @ Version: SCREEN SPACE SHADERS - UPDATE 19
 * @ Description: Wind Main File
 * @ Modified time: 2023-12-23 16:05
 * @ Author: https://www.moddb.com/members/ascii1457
 * @ Mod: https://www.moddb.com/mods/stalker-anomaly/addons/screen-space-shaders
 */

uniform float4 wind_params;
uniform float4 wind_params_old;

uniform float4 ssfx_wsetup_grass; // Anim Speed - Turbulence - Push - Wave
uniform float4 ssfx_wsetup_trees; // Branches Speed - Trunk Speed - Bending - Min Wind Speed
uniform float4 ssfx_wind_anim;
uniform float4 ssfx_wind_anim_old;

// Simp: костыль для отключения движения веток на флоре, которая не подходит под эти шейдеры
// Для старых елочек в OGSR GA например. В новом рендере пока отключено, соотв. нужно отключить и тут.
// В новых модах надо делать норм флору под этот ветер без подобных костылей.
//uniform float is_bugged_flora;

Texture2D s_waves;
sampler smp_linear2;

struct wind_setup
{
    float2 direction;
    float speed;
    float sqrt_speed;

    float trees_animspeed;
    float trees_trunk_animspeed;
    float trees_bend;

    float grass_animspeed;
    float grass_turbulence;
    float grass_push;
    float grass_wave;
};

wind_setup ssfx_wind_setup(const bool for_old_frame = false)
{
    wind_setup wsetup;

    // Direction. Radians to Vector
    float r = -(for_old_frame ? wind_params_old.x : wind_params.x) + 1.57079f;
    wsetup.direction = float2(cos(r), sin(r));

    // Wind Speed
    wsetup.speed = max(ssfx_wsetup_trees.w, saturate((for_old_frame ? wind_params_old.y : wind_params.y) * 0.001));
    wsetup.sqrt_speed = saturate(sqrt(wsetup.speed * 1.66f));

    // Setup
    wsetup.grass_animspeed = ssfx_wsetup_grass.x;
    wsetup.grass_turbulence = ssfx_wsetup_grass.y;
    wsetup.grass_push = ssfx_wsetup_grass.z;
    wsetup.grass_wave = ssfx_wsetup_grass.w;

    wsetup.trees_animspeed = ssfx_wsetup_trees.x;
    wsetup.trees_trunk_animspeed = ssfx_wsetup_trees.y;
    wsetup.trees_bend = ssfx_wsetup_trees.z;

    return wsetup;
}

#ifdef SSFX_WIND_ISGRASS

// Flow Map - X: X-Anim | Y: Z-Anim | Z: Wind Wave | W : Detail

float3 ssfx_wind_grass(float3 pos, float H, wind_setup W, const bool for_old_frame = false)
{
    // Height Limit. ( Add stiffness to tall grass )
    float HLimit = saturate(H * H - 0.01f) * saturate(1.0f - H * 0.1f);

    // Offset animation
    float2 Offset = -(for_old_frame ? ssfx_wind_anim_old.xy : ssfx_wind_anim.xy) * W.grass_animspeed;

    // Sample ( The scale defines the detail of the motion )
    float3 Flow = s_waves.SampleLevel(smp_linear2, (pos.xz + Offset) * 0.018f, 0);

    // Grass Motion ( -1.0 ~ 1.0 ). Turbulence.
    float2 GrassMotion = (Flow.xy * 2.0f - 1.0f) * W.grass_turbulence;

    // Apply wind direction and flow. Wind push.
    float2 WindDir = Flow.z * W.direction * W.grass_push;

    // Add everything and apply height limit
    float3 Final = float3(GrassMotion.x + WindDir.x, Flow.z * W.grass_wave, GrassMotion.y + WindDir.y) * W.speed * HLimit;

    return Final;
}

#else // Non Grass

float hash12(float2 p)
{
    float3 p3 = frac(float3(p.xyx) * .1031);
    p3 += dot(p3, p3.yzx + 19.19);
    return frac((p3.x + p3.y) * p3.z);
}

float3 ssfx_wind_tree_trunk(const float3x4 m_xform, float3 pos, float Tree_H, wind_setup W, const bool for_old_frame = false)
{
    // Phase ( per tree, from its xz position ) + Offset. OGSR: was the base height m_xform._24, so trees on flat ground swayed in lockstep
    float Phase = hash12(m_xform._14_34) * 6.28318f + (for_old_frame ? ssfx_wind_anim_old.z : ssfx_wind_anim.z) * W.trees_trunk_animspeed;

    // Trunk wave
    float TWave = (cos(Phase) * sin(Phase * 5.0f) + 0.5f) * W.trees_bend;

    // Wind speed
    float WSpeed = saturate(W.sqrt_speed * 1.5f);

    // Base wind speed displacement
    float Base_Bend = WSpeed * 0.006f * saturate(1.0f - Tree_H * 0.005f);

    // Intensity ( Squared height )
    Base_Bend *= Tree_H * Tree_H * TWave * WSpeed;

    // Apply direction
    float2 Final = Base_Bend.xx * W.direction;

    return float3(Final, saturate((TWave + 1.0f) * 0.5));
}

float3 ssfx_wind_tree_branches(const float3x4 m_xform, float3 pos, float Tree_H, float tc_y, wind_setup W, const bool for_old_frame = false)
{
    // UV Offset
    float2 Offset = -(for_old_frame ? ssfx_wind_anim_old.xy : ssfx_wind_anim.xy) * W.trees_animspeed;

    // Sample flow map
    float3 Flow = s_waves.SampleLevel(smp_linear2, (pos.xz + Offset) * 0.02f, 0);

    // Sample 2, slower and detailed
    float3 Flow2 = s_waves.SampleLevel(smp_linear2, (pos.xz + Offset * 0.2f) * 0.1f, 0);

    // Branch motion [ -1.0 ~ 1.0 ]
    float3 branchMotion = 0;

    //if (!is_bugged_flora)
        branchMotion = float3(Flow.x, Flow2.y, Flow.y) * 2.0f - 1.0f;

    // Trunk position
    float3 Trunk = ssfx_wind_tree_trunk(m_xform, pos, Tree_H, W, for_old_frame);

    // Gust from trunk data.
    branchMotion.xz *= Trunk.z * clamp(Tree_H * 0.1f, 1.0f, 2.5f);

    // Add wind direction
    //if (!is_bugged_flora)
        branchMotion.xz += Flow2.z * W.direction;

    // Add wind gust
    branchMotion.y *= saturate(Tree_H * 0.1f);

    // Everything is limited by the UV and wind speed
    //if (!is_bugged_flora)
        branchMotion *= (1.0f - tc_y) * W.speed;

    // Add trunk animation
    branchMotion.xz += Trunk.xy;

#ifdef WIND_BY_HEIGHT
    // OGSR: whole plants bend (tc_y from tree_flex_v): keep the stems about as long, a point swung aside by d at height H drops by d^2 / 2H
    branchMotion.y -= dot(branchMotion.xz, branchMotion.xz) / (2.0f * max(Tree_H, 0.5f));
#endif

    return branchMotion;
}

// The v that limits how far a branch / bush vertex moves, for the branch wind (screenspace_wind.h) and the benders: they move it by
// (1 - v), v = 1 stays put. SSS takes the base texture v, right for cards with the stem at v = 1. WIND_BY_HEIGHT (textures listed in
// [tree_wind_by_height], configs\tree_wind.ltx, BlenderTree.cpp) takes the height in the model instead (H: above the instance origin,
// model_top: the instance's v_tree.ext.x), so atlases (reeds) and upside-down cards (young firs) bend as one plant: stiff at the
// ground, free at the top (agent/render_REVIEW_atmos_weather.md section 10.2)
float tree_flex_v(float tc_y, float H, float model_top)
{
#ifdef WIND_BY_HEIGHT
    const float t = saturate(H / max(model_top, 0.5f));
    return 1.0f - t * t;
#else
    return tc_y;
#endif
}

#endif