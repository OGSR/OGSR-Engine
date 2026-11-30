#include "stdafx.h"
#include "car_gauges.h"
#include "../Include/xrRender/Kinematics.h"
#include "../xr_3da/bone.h"
#include <format>

namespace car_gauges
{
namespace
{
// std::format into the engine's string type (xr_string has its own allocator)
template <class... Args>
xr_string format_xr(std::format_string<Args...> fmt, Args&&... args)
{
    const std::string s = std::format(fmt, std::forward<Args>(args)...);
    return xr_string(s.data(), s.size());
}

struct type_name
{
    std::string_view name;
    gauge_type type;
    bool driven; // G1 - G3 (agent/game_PLAN_car_dashboard.md section 7); blower has no bone in the pack
};

constexpr type_name type_names[]{
    {"speedometer", gauge_type::speedometer, true},
    {"tachometer", gauge_type::tachometer, true},
    {"fuel", gauge_type::fuel, true},
    {"temp", gauge_type::temp, true},
    {"battery", gauge_type::battery, true},
    {"pressure", gauge_type::pressure, true},
    {"brakes_pressure", gauge_type::brakes_pressure, true},
    {"brakes_pressure_apply", gauge_type::brakes_pressure_apply, true},
    {"gauge", gauge_type::gauge, true},
    {"clock_hours", gauge_type::clock_hours, true},
    {"clock_minutes", gauge_type::clock_minutes, true},
    {"clock_seconds", gauge_type::clock_seconds, true},
    {"gear", gauge_type::gear, true},
    {"fan", gauge_type::fan, true},
    {"engine", gauge_type::engine, true},
    {"blower", gauge_type::blower, false},
    {"turbine", gauge_type::turbine, true},
};

// moving part bones that may have no section (game_PLAN_car_dashboard.md section 2: buggy, LuAZ, ZAZ engines, the BRDM impeller, KamAZ
// fans): they move with the defaults below
struct bare_part
{
    std::string_view bone;
    gauge_type type;
};

constexpr bare_part bare_parts[]{
    {"engine", gauge_type::engine},
    {"turbine_rot", gauge_type::turbine},
    {"fan", gauge_type::fan},
    {"engine_fan", gauge_type::fan},
};

// tachometer_factor is degrees per this many rpm: from the dials (game_PLAN_car_dashboard.md 9.1: Lada 2107 0-8000 rpm over 270 degrees
// with factor 1.3, BMW 0-7000 over about 250 with 1.35: 38.5 and 37.8; the shots at 3000 / 5000 rpm read right on both)
constexpr float tachometer_rpm_unit = 38.2f; // = the engine's rad/s / 4
// speedometer_factor is degrees per km/h x this (= per m/s x 2 pi): the pack's needles read 0.53-0.58 of the speed with plain km/h on the
// BMW, Lada 2107 and GAZ-24 ribbon dials at 60 / 120 km/h (9.1); speedometer_min_speed / max_speed stay in km/h (BMW 260 = the dial end)
constexpr float speedometer_scale = 2.f * PI / 3.6f;
// needles follow their value with this rate (1 / s): no jitter from the physics step
constexpr float needle_rate = 8.f;
constexpr float fuel_rate = 1.f;
constexpr float slow_needle_rate = 2.f; // temperature, brake air, fixed gauges
constexpr float electric_rate = 3.f; // battery, oil pressure
// gear lever: gear_speed x this rate (1 / s)
constexpr float gear_rate = 10.f;

// G2 models (user decision Q1, made up: the car code has no such values)
constexpr float heat_tau_idle = 90.f; // s to warm by 63 % at idle; shorter with rpm, down to 0.3 x at 3.3 x idle
constexpr float heat_tau_cool = 400.f; // s to cool by 63 % with the engine off
constexpr float air_fill_tau = 25.f; // s to fill by 63 % with the engine on, divided by brakes_pressure_factor / 0.4 (all 7 configs: 0.4)
constexpr float air_leak_tau = 900.f; // with the engine off
constexpr float air_per_press = 0.08f; // of the tank, each time the brakes go on
constexpr float air_per_second = 0.01f; // while they are held
constexpr float gap_dt = 0.5f; // an update after a longer gap (the actor was out) runs the models over it with the state before the gap

// G3 moving parts (user decision Q3)
// fan_speed: rad / s at idle (configs: 15-30, the sign gives the direction), up to this many times faster with rpm: beyond it a 6 blade
// fan turns more than half a blade per frame at 60 fps and seems to run backwards
constexpr float fan_rpm_cap = 1.5f;
constexpr float fan_default_speed = 25.f;
constexpr float spin_rate = 1.5f; // 1 / s: fans run up and coast down
// the impeller: rad / s per m/s of speed (no config)
constexpr float turbine_default_speed = 3.f;
// engine shake: engine_speed = Hz at idle (the one config: 4), faster with rpm up to this many times; engine_angle = degrees of roll
// around the car's forward axis (the config: -0.5), x 1.5 at 3 x idle
constexpr float engine_default_speed = 4.f;
constexpr float engine_default_angle = 0.5f;
constexpr float engine_rpm_cap = 3.f;
constexpr float engine_rate = 4.f; // 1 / s: the shake fades in and out with the engine

[[nodiscard]] float approach(const float current, const float target, const float rate, const float dt) { return current + (target - current) * (1.f - std::exp(-rate * dt)); }

[[nodiscard]] float read(CInifile& ini, LPCSTR section, const std::string_view type, LPCSTR suffix, const float def)
{
    const xr_string key = format_xr("{}_{}", type, suffix);
    return READ_IF_EXISTS((&ini), r_float, section, key.c_str(), def);
}
} // namespace

void dashboard::load(IKinematics& kinematics, CInifile& ini)
{
    m_gauges.clear();
    m_attached = false;
    m_heat = 0.f;
    m_air = 0.f;
    m_air_fill_tau = air_fill_tau;
    m_last_time = -1.f;
    xr_vector<size_t> bare; // gauges whose section has only the type line
    for (u16 bone = 0; bone < kinematics.LL_BoneCount(); ++bone)
    {
        LPCSTR const bone_name = kinematics.LL_BoneName(bone);
        const type_name* found{};
        bool type_only{};
        if (ini.section_exist(bone_name))
        {
            // the key without a value names the type: [oil] pressure, [tire] gauge, [fan2] fan
            const CInifile::Sect& sect = ini.r_section(bone_name);
            for (const auto& [key, value] : sect.Ordered_Data)
            {
                const auto it = std::ranges::find(type_names, std::string_view{key.c_str()}, &type_name::name);
                if (it != std::end(type_names))
                {
                    found = &*it;
                    break;
                }
            }
            type_only = sect.line_count() == 1;
        }
        else if (const auto part = std::ranges::find(bare_parts, std::string_view{bone_name}, &bare_part::bone); part != std::end(bare_parts))
            found = &*std::ranges::find(type_names, part->type, &type_name::type); // every key reads its default below
        if (!found)
            continue;

        gauge& g = m_gauges.emplace_back();
        g.bone = bone;
        g.type = found->type;
        g.driven = found->driven;
        g.name = bone_name;
        if (type_only)
            bare.push_back(m_gauges.size() - 1);
        const std::string_view t = found->name;
        switch (g.type)
        {
        case gauge_type::fan:
            g.factor = read(ini, bone_name, t, "speed", fan_default_speed);
            g.always = !READ_IF_EXISTS((&ini), r_bool, bone_name, "fan_engine", true);
            break;
        case gauge_type::turbine: g.factor = turbine_default_speed; break;
        case gauge_type::engine:
            g.factor = read(ini, bone_name, t, "speed", engine_default_speed);
            g.angle = std::abs(read(ini, bone_name, t, "angle", engine_default_angle));
            break;
        case gauge_type::speedometer:
            g.offset = read(ini, bone_name, t, "offset", 0.f);
            g.factor = read(ini, bone_name, t, "factor", 1.f);
            g.min_value = read(ini, bone_name, t, "min_speed", 0.f);
            g.max_value = read(ini, bone_name, t, "max_speed", 200.f);
            break;
        case gauge_type::tachometer:
            g.factor = read(ini, bone_name, t, "factor", 1.f);
            g.min_value = read(ini, bone_name, t, "min_rpm", 0.f);
            break;
        case gauge_type::clock_hours:
        case gauge_type::clock_minutes:
        case gauge_type::clock_seconds: g.offset = read(ini, bone_name, t, "offset", 0.f); break;
        case gauge_type::gear:
            g.manual = READ_IF_EXISTS((&ini), r_bool, bone_name, "gear_manual", false);
            g.speed = read(ini, bone_name, t, "speed", 1.f);
            g.x_drive = deg2rad(read(ini, bone_name, t, "drive_angle_x", 0.f));
            g.x_park = deg2rad(read(ini, bone_name, t, "park_angle_x", 0.f));
            g.x_reverse = deg2rad(read(ini, bone_name, t, "reverse_angle_x", 0.f));
            g.side_left = deg2rad(read(ini, bone_name, t, "left_angle", 0.f));
            g.side_middle = deg2rad(read(ini, bone_name, t, "middle_angle", 0.f));
            g.side_right = deg2rad(read(ini, bone_name, t, "right_angle", 0.f));
            g.current = g.x_park;
            g.current_side = g.side_middle;
            break;
        case gauge_type::battery:
            g.offset = read(ini, bone_name, t, "offset", 0.f);
            g.angle = read(ini, bone_name, t, "angle", 0.f);
            g.factor = read(ini, bone_name, t, "factor", 1.f);
            break;
        case gauge_type::pressure:
            g.offset = read(ini, bone_name, t, "offset", 0.f);
            g.min_value = read(ini, bone_name, t, "idle_angle", 0.f);
            g.max_value = read(ini, bone_name, t, "max_angle", 0.f);
            g.factor = read(ini, bone_name, t, "factor", 1.f);
            break;
        case gauge_type::brakes_pressure:
            g.offset = read(ini, bone_name, t, "offset", 0.f);
            g.max_value = read(ini, bone_name, t, "max_angle", 0.f);
            g.factor = read(ini, bone_name, t, "factor", 0.4f);
            if (g.factor > 0.f)
                m_air_fill_tau = air_fill_tau * 0.4f / g.factor;
            break;
        case gauge_type::brakes_pressure_apply: g.angle = read(ini, bone_name, t, "angle", 0.f); break; // brakes_pressure_apply_angle
        default:
            // fuel, temp, gauge, ...: offset + angle x value
            g.offset = read(ini, bone_name, t, "offset", 0.f);
            g.angle = read(ini, bone_name, t, "angle", 0.f);
            break;
        }
    }
    // a section with only its type line ([temp2] temp, [pressure2] pressure, [fan2] fan: BTR, BRDM, PAZ) shows the same as the model's
    // first gauge of that type with numbers of its own
    for (const size_t i : bare)
    {
        const auto src = std::ranges::find_if(m_gauges, [&](const gauge& o) { return o.type == m_gauges[i].type && std::ranges::find(bare, static_cast<size_t>(&o - m_gauges.data())) == bare.end(); });
        if (src == m_gauges.end())
            continue;
        gauge& g = m_gauges[i];
        const u16 bone = g.bone;
        const shared_str name = g.name;
        g = *src;
        g.bone = bone;
        g.name = name;
    }
}

void dashboard::update_models(const car_state& state, const float rpm)
{
    const float elapsed = m_last_time < 0.f ? 0.f : std::clamp(state.time - m_last_time, 0.f, 3600.f);
    m_last_time = state.time;
    // after a gap (the actor was out of the car) the state before it held for the whole gap
    const bool gap = elapsed > gap_dt;
    const bool engine_on = gap ? m_last_engine_on : state.engine_on;
    const bool braking = gap ? false : state.braking;

    const float heat_tau = engine_on ? heat_tau_idle * std::clamp(state.idle_rpm / std::max(rpm, 1.f), 0.3f, 1.f) : heat_tau_cool;
    m_heat = approach(m_heat, engine_on ? 1.f : 0.f, 1.f / heat_tau, elapsed);

    m_air = approach(m_air, engine_on ? 1.f : 0.f, 1.f / (engine_on ? m_air_fill_tau : air_leak_tau), elapsed);
    if (braking && !m_last_braking)
        m_air -= air_per_press;
    if (braking)
        m_air -= air_per_second * elapsed;
    m_air = std::max(m_air, 0.f);

    m_last_engine_on = state.engine_on;
    m_last_braking = state.braking;
}

void dashboard::clear(IKinematics* kinematics)
{
    if (kinematics)
        detach(*kinematics);
    m_gauges.clear();
    m_attached = false;
}

void dashboard::set_callback(IKinematics& kinematics, gauge& g)
{
    CBoneInstance& instance = kinematics.LL_GetBoneInstance(g.bone);
    g.prev_callback = instance.callback();
    g.prev_param = instance.callback_param();
    g.prev_type = instance.callback_type();
    g.prev_overwrite = instance.callback_overwrite();
    instance.set_callback(bctCustom, bone_callback, &g);
}

void dashboard::restore_callback(IKinematics& kinematics, gauge& g)
{
    CBoneInstance& instance = kinematics.LL_GetBoneInstance(g.bone);
    if (instance.callback() != bone_callback || instance.callback_param() != &g)
        return; // something else took the bone since
    instance.set_callback(g.prev_type, g.prev_callback, g.prev_param, g.prev_overwrite);
}

void dashboard::attach(IKinematics& kinematics)
{
    if (m_attached)
        return;
    for (gauge& g : m_gauges | std::views::filter(&gauge::driven))
        set_callback(kinematics, g);
    m_attached = true;
}

void dashboard::detach(IKinematics& kinematics)
{
    if (!m_attached)
        return;
    for (gauge& g : m_gauges | std::views::filter(&gauge::driven))
        restore_callback(kinematics, g);
    m_attached = false;
}

void dashboard::update(IKinematics& kinematics, const car_state& state)
{
    if (!m_attached)
        return;
    const float day_hours = state.day_time_sec / 3600.f;
    const float speed_kmh = m_test_speed >= 0.f ? m_test_speed : state.speed_kmh;
    const float rpm = m_test_rpm >= 0.f ? m_test_rpm : state.rpm;
    update_models(state, rpm);
    const float idle = std::max(state.idle_rpm, 1.f);
    for (gauge& g : m_gauges | std::views::filter(&gauge::driven))
    {
        // the shell may set its callbacks again (CPHShell::SetCallbacks): take the bone back
        if (kinematics.LL_GetBoneInstance(g.bone).callback() != bone_callback)
            set_callback(kinematics, g);

        switch (g.type)
        {
        case gauge_type::speedometer: {
            const float v = speed_kmh < g.min_value ? 0.f : std::min(speed_kmh, g.max_value);
            g.current = approach(g.current, deg2rad(g.offset + g.factor * speedometer_scale * v), needle_rate, state.dt);
            break;
        }
        case gauge_type::tachometer: {
            const float r = state.engine_on && rpm >= g.min_value ? rpm : 0.f;
            g.current = approach(g.current, deg2rad(g.factor * r / tachometer_rpm_unit), needle_rate, state.dt);
            break;
        }
        case gauge_type::fuel: g.current = approach(g.current, deg2rad(g.offset + g.angle * (state.engine_on ? state.fuel : 0.f)), fuel_rate, state.dt); break;
        // G2: electric gauges rest at their offset with the engine off; the brake air gauges are pneumatic and always show the air
        case gauge_type::temp: g.current = approach(g.current, deg2rad(g.offset + g.angle * (state.engine_on ? m_heat : 0.f)), slow_needle_rate, state.dt); break;
        case gauge_type::battery: {
            // charging: battery_factor x rpm / idle, full from there (factor 1: at idle; 0.2: at 5 x idle)
            const float charge = state.engine_on ? std::min(g.factor * rpm / idle, 1.f) : 0.f;
            g.current = approach(g.current, deg2rad(g.offset + g.angle * charge), electric_rate, state.dt);
            break;
        }
        case gauge_type::pressure: {
            // oil: the idle angle at idle, + factor degrees per tachometer unit above it, up to the max angle
            const float p = state.engine_on ? std::min(g.min_value + g.factor * std::max(rpm - idle, 0.f) / tachometer_rpm_unit, g.max_value) : 0.f;
            g.current = approach(g.current, deg2rad(g.offset + p), electric_rate, state.dt);
            break;
        }
        case gauge_type::brakes_pressure: g.current = approach(g.current, deg2rad(g.offset + g.max_value * m_air), slow_needle_rate, state.dt); break;
        case gauge_type::brakes_pressure_apply: g.current = approach(g.current, deg2rad(state.braking ? g.angle * m_air : 0.f), needle_rate, state.dt); break;
        case gauge_type::gauge: g.current = approach(g.current, deg2rad(g.offset + (state.engine_on ? g.angle : 0.f)), slow_needle_rate, state.dt); break;
        // clock hands: offset in the hand's own units (clock_hours_offset = 3: the bind pose shows 3 o'clock?); G4 settles the sign
        case gauge_type::clock_hours: g.current = deg2rad((std::fmod(day_hours, 12.f) - g.offset) * 30.f); break;
        case gauge_type::clock_minutes: g.current = deg2rad((std::fmod(day_hours * 60.f, 60.f) - g.offset) * 6.f); break;
        case gauge_type::clock_seconds: g.current = deg2rad((std::fmod(state.day_time_sec, 60.f) - g.offset) * 6.f); break;
        case gauge_type::gear: {
            // engine off: park; automatic: drive / reverse; manual H pattern: 1 left forward, 2 left back, 3 middle forward, 4 middle back,
            // 5 right forward, 6 right back, reverse right back
            float x = g.x_park, side = g.side_middle;
            const u32 gear = m_test_gear >= 0 ? static_cast<u32>(m_test_gear) : state.gear;
            if (state.engine_on)
            {
                if (!g.manual)
                    x = gear == 0 ? g.x_reverse : g.x_drive;
                else if (gear == 0)
                {
                    x = g.x_reverse;
                    side = g.side_right;
                }
                else
                {
                    const u32 n = gear - 1;
                    x = n % 2 == 0 ? g.x_drive : g.x_reverse;
                    const u32 plane = std::min(n / 2, 2u);
                    side = plane == 0 ? g.side_left : (plane == 1 ? g.side_middle : g.side_right);
                }
            }
            const float rate = gear_rate * g.speed;
            g.current = approach(g.current, x, rate, state.dt);
            g.current_side = approach(g.current_side, side, rate, state.dt);
            break;
        }
        // G3: fans spin with the engine (faster with rpm), the impeller with the speed; both run up and coast down
        case gauge_type::fan:
        case gauge_type::turbine: {
            float target{};
            if (g.type == gauge_type::turbine)
                target = speed_kmh > 1.f ? g.factor * speed_kmh / 3.6f : 0.f; // a parked car's jitter does not turn it
            else if (g.always)
                target = g.factor;
            else if (state.engine_on)
                target = g.factor * std::clamp(rpm / idle, 0.f, fan_rpm_cap);
            g.spin = approach(g.spin, target, spin_rate, state.dt);
            g.current = std::remainder(g.current + g.spin * state.dt, 2.f * PI);
            break;
        }
        case gauge_type::engine: {
            // roll around the car's forward axis: the idle shake and a slower uneven beat on top, quicker and a bit stronger with rpm
            const float revs = state.engine_on ? std::clamp(rpm / idle, 1.f, engine_rpm_cap) : 1.f;
            g.spin = approach(g.spin, state.engine_on ? g.angle * (1.f + 0.25f * (revs - 1.f)) : 0.f, engine_rate, state.dt);
            g.phase = std::remainder(g.phase + 2.f * PI * g.factor * revs * state.dt, 2.f * PI);
            g.phase2 = std::remainder(g.phase2 + 2.f * PI * g.factor * 0.37f * state.dt, 2.f * PI);
            g.current = deg2rad(g.spin * (std::sin(g.phase) * 0.8f + std::sin(g.phase2) * 0.2f));
            break;
        }
        default: break;
        }
    }
}

void dashboard::bone_callback(CBoneInstance* bone)
{
    const gauge* const g = static_cast<const gauge*>(bone->callback_param());
    Fmatrix m;
    if (g->type == gauge_type::gear)
    {
        Fmatrix side;
        m.rotateX(g->current);
        side.rotateZ(g->current_side);
        m.mulB_43(side);
    }
    else if (g->type == gauge_type::engine)
    {
        // the engine bones point every way (buggy -Z, LuAZ / ZAZ +Z, the dead Lada +X): roll around the model's forward axis, in bone
        // space (mTransform is bone -> model here, its rows the bone axes in the model)
        const Fmatrix& t = bone->mTransform;
        Fvector axis{t.i.z, t.j.z, t.k.z};
        axis.normalize_safe();
        m.rotation(axis, g->current);
    }
    else
    {
        // every gauge bone's Z points into the dashboard, away from the driver (267 forward, 16 forward and down on tilted panels):
        // the configs' positive angles turn clockwise as the driver sees the dial (BMW fuel: fuel_angle 94 = reserve to full)
        m.rotateZ(-g->current);
    }
    bone->mTransform.mulB_43(m);
}

xr_string dashboard::info() const
{
    xr_string s;
    for (const gauge& g : m_gauges)
    {
        const auto it = std::ranges::find(type_names, g.type, &type_name::type);
        if (!g.driven)
            s += format_xr("{} {} -;", g.name.c_str(), it->name);
        else if (g.type == gauge_type::gear)
            s += format_xr("{} {} {:.1f}/{:.1f};", g.name.c_str(), it->name, rad2deg(g.current), rad2deg(g.current_side));
        else if (g.type == gauge_type::fan || g.type == gauge_type::turbine)
            s += format_xr("{} {} {:.1f}@{:.0f};", g.name.c_str(), it->name, rad2deg(g.current), rad2deg(g.spin));
        else if (g.type == gauge_type::engine)
            s += format_xr("{} {} {:.2f}@{:.2f};", g.name.c_str(), it->name, rad2deg(g.current), g.spin);
        else
            s += format_xr("{} {} {:.1f};", g.name.c_str(), it->name, rad2deg(g.current));
    }
    s += format_xr("models heat {:.2f} air {:.2f};", m_heat, m_air);
    return s;
}
} // namespace car_gauges
