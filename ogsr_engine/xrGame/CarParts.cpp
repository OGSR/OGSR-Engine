#include "stdafx.h"
#include "alife_space.h"
#include "Hit.h"
#include "PHDestroyable.h"
#include "Car.h"
#include "../Include/xrRender/Kinematics.h"

// Детали машины в стиле DayZ / Project Zomboid: 4 колеса, аккумулятор, свеча зажигания.
// Каждая деталь: установлена/снята + состояние 0..1 (у аккумулятора - заряд).
// Настройки - секция [car_parts] в system.ltx; машина отключается от системы строкой car_parts = false в своей секции.

namespace
{
constexpr LPCSTR parts_section = "car_parts";
constexpr LPCSTR part_names[CCar::cpCount] = {"wheel_fl", "wheel_fr", "wheel_bl", "wheel_br", "battery", "spark_plug"};
constexpr LPCSTR part_types[CCar::cpCount] = {"wheel", "wheel", "wheel", "wheel", "battery", "spark_plug"};
constexpr LPCSTR wheel_bones_keys[4] = {"part_wheel_fl", "part_wheel_fr", "part_wheel_bl", "part_wheel_br"};

struct SPartsCfg
{
    bool loaded{};
    float spawn_condition_min, spawn_condition_max;
    float wheel_min_grip, flat_wheel_grip, flat_wheel_spring;
    float wheel_hit_scale, wheel_strike_scale, wheel_wear_per_km, wheel_install_blend_time;
    float battery_start_drain, battery_min_start, battery_charge_rate, battery_lights_drain;
    float spark_plug_wear_per_min, start_chance_min, stall_threshold, stall_chance;
    float engine_hit_scale, engine_hit_chance, engine_strike_scale, engine_explosion_scale;
};

float r_cfg(LPCSTR key, float def) { return READ_IF_EXISTS(pSettings, r_float, parts_section, key, def); }

const SPartsCfg& Cfg()
{
    static SPartsCfg cfg;
    if (cfg.loaded)
        return cfg;
    cfg.loaded = true;
    cfg.spawn_condition_min = r_cfg("spawn_condition_min", 0.2f);
    cfg.spawn_condition_max = r_cfg("spawn_condition_max", 1.f);
    cfg.wheel_min_grip = r_cfg("wheel_min_grip", 0.6f);
    cfg.flat_wheel_grip = r_cfg("flat_wheel_grip", 0.35f);
    cfg.flat_wheel_spring = r_cfg("flat_wheel_spring", 0.15f);
    cfg.wheel_hit_scale = r_cfg("wheel_hit_scale", 0.5f);
    cfg.wheel_strike_scale = r_cfg("wheel_strike_scale", 0.02f);
    cfg.wheel_wear_per_km = r_cfg("wheel_wear_per_km", 0.002f);
    cfg.wheel_install_blend_time = r_cfg("wheel_install_blend_time", 2.f);
    cfg.battery_start_drain = r_cfg("battery_start_drain", 0.03f);
    cfg.battery_min_start = r_cfg("battery_min_start", 0.15f);
    cfg.battery_charge_rate = r_cfg("battery_charge_rate", 0.002f);
    cfg.battery_lights_drain = r_cfg("battery_lights_drain", 0.0005f);
    cfg.spark_plug_wear_per_min = r_cfg("spark_plug_wear_per_min", 0.002f);
    cfg.start_chance_min = r_cfg("start_chance_min", 0.2f);
    cfg.stall_threshold = r_cfg("stall_threshold", 0.3f);
    cfg.stall_chance = r_cfg("stall_chance", 0.03f);
    cfg.engine_hit_scale = r_cfg("engine_hit_scale", 0.3f);
    cfg.engine_hit_chance = r_cfg("engine_hit_chance", 0.15f);
    cfg.engine_strike_scale = r_cfg("engine_strike_scale", 0.01f);
    cfg.engine_explosion_scale = r_cfg("engine_explosion_scale", 0.5f);
    return cfg;
}

bool IsWheelSlot(int slot) { return slot >= CCar::cpWheelFL && slot <= CCar::cpWheelBR; }
} // namespace

int CCar::PartIndex(LPCSTR part)
{
    if (!part)
        return -1;
    for (int i = 0; i < cpCount; ++i)
        if (!xr_strcmp(part, part_names[i]))
            return i;
    return -1;
}

bool CCar::IsWheelMissing(const SWheel* wheel) const { return m_parts_enabled && wheel->part_slot < cpCount && !m_parts[wheel->part_slot].installed; }

void CCar::PartsInit()
{
    for (auto& p : m_parts)
        p = SCarPart();
    for (auto& [bone, wheel] : m_wheels_map)
    {
        wheel.part_slot = u8(-1);
        wheel.collision_params.part_collide = true;
        wheel.collision_params.part_mu = 1.f;
        wheel.collision_params.part_spring = 1.f;
    }
    m_last_start_result = srNone;
    m_parts_stall_check_time = 0.f;

    m_parts_enabled = pSettings->section_exist(parts_section) && READ_IF_EXISTS(pSettings, r_bool, parts_section, "enabled", true) &&
        READ_IF_EXISTS(pSettings, r_bool, cNameSect(), "car_parts", true);
    if (!m_parts_enabled)
        return;

    IKinematics* K = smart_cast<IKinematics*>(Visual());
    CInifile* ini = K->LL_UserData();

    auto bind_wheel = [&](int slot, u16 bone_id) {
        auto it = m_wheels_map.find(bone_id);
        if (it == m_wheels_map.end() || it->second.part_slot < cpCount)
            return;
        it->second.part_slot = u8(slot);
        m_parts[slot].bones.push_back(bone_id);
        m_parts[slot].slot = true;
    };

    // явная привязка костей колёс в car_definition модели: part_wheel_fl = bone1, bone2 ...
    bool explicit_wheels = false;
    for (int slot = cpWheelFL; slot <= cpWheelBR; ++slot)
    {
        if (!ini->line_exist("car_definition", wheel_bones_keys[slot]))
            continue;
        explicit_wheels = true;
        LPCSTR S = ini->r_string("car_definition", wheel_bones_keys[slot]);
        string64 bone_name;
        for (int i = 0, n = _GetItemCount(S); i < n; ++i)
        {
            u16 bone_id = K->LL_BoneID(_GetItem(S, i, bone_name));
            if (bone_id != BI_NONE)
                bind_wheel(slot, bone_id);
            else
                Msg("! [%s]: car [%s] has no wheel bone [%s]", __FUNCTION__, cName().c_str(), bone_name);
        }
    }

    // по имени кости: front/back(rear) + left/right (front_left_wheel, back_right_wheel2 ...)
    if (!explicit_wheels)
    {
        for (auto& [bone_id, wheel] : m_wheels_map)
        {
            string256 name;
            xr_strcpy(name, K->LL_BoneName(bone_id));
            xr_strlwr(name);
            const bool front = !!strstr(name, "front");
            const bool back = strstr(name, "back") || strstr(name, "rear");
            const bool left = !!strstr(name, "left");
            const bool right = !!strstr(name, "right");
            if (front == back || left == right)
                continue;
            bind_wheel(front ? (left ? cpWheelFL : cpWheelFR) : (left ? cpWheelBL : cpWheelBR), bone_id);
        }
    }

    m_parts[cpBattery].slot = true;
    m_parts[cpSparkPlug].slot = true;
}

void CCar::PartsSpawn(CSE_ALifeCar* co)
{
    if (!m_parts_enabled)
        return;

    if (co && co->part_states.size() == cpCount)
    {
        for (int i = 0; i < cpCount; ++i)
        {
            m_parts[i].installed = !!co->part_states[i].installed;
            m_parts[i].condition = co->part_states[i].condition;
        }
    }
    else
    {
        // первый спавн машины: случайный набор деталей
        const auto& cfg = Cfg();
        for (int i = 0; i < cpCount; ++i)
        {
            string128 key;
            xr_sprintf(key, "spawn_chance_%s", part_types[i]);
            float chance = READ_IF_EXISTS(pSettings, r_float, parts_section, key, 1.f);
            xr_sprintf(key, "parts_spawn_chance_%s", part_types[i]);
            chance = READ_IF_EXISTS(pSettings, r_float, cNameSect(), key, chance);
            m_parts[i].installed = ::Random.randF() < chance;
            m_parts[i].condition = ::Random.randF(cfg.spawn_condition_min, cfg.spawn_condition_max);
        }
    }

    for (int i = 0; i < cpCount; ++i)
    {
        if (!m_parts[i].slot)
            m_parts[i].installed = false;
        clamp(m_parts[i].condition, 0.f, 1.f);
    }

    for (int slot = cpWheelFL; slot <= cpWheelBR; ++slot)
        PartsApplyWheel(slot);
}

// Топливо: бак и расход из секции машины (vehicles.ltx) перекрывают значения из модели.
// fuel_consumption в секции машины - литры на метр пути (0.00015 = 15 л/100 км), плюс холостой ход из [car_parts].
void CCar::FuelLoad()
{
    m_fuel_per_meter = -1.f;
    m_fuel_idle_rate = 0.f;
    LPCSTR sect = cNameSect().c_str();
    if (pSettings->line_exist(sect, "fuel_tank"))
    {
        m_fuel_tank = pSettings->r_float(sect, "fuel_tank");
        m_fuel = m_fuel_tank;
    }
    if (pSettings->line_exist(sect, "fuel_consumption"))
    {
        const float factor = READ_IF_EXISTS(pSettings, r_float, parts_section, "fuel_consumption_factor", 1.f);
        m_fuel_per_meter = pSettings->r_float(sect, "fuel_consumption") * factor;
        m_fuel_idle_rate = READ_IF_EXISTS(pSettings, r_float, sect, "fuel_idle_lph", READ_IF_EXISTS(pSettings, r_float, parts_section, "fuel_idle_lph", 0.8f)) * factor / 3600.f;
    }
}

void CCar::FuelSpawn(CSE_ALifeCar* co)
{
    // -1 = never saved. A tank that ran dry could be saved with a tiny negative value: loaded as empty, not as a fresh spawn
    if (co && co->fuel > -0.5f)
    {
        m_fuel = std::clamp(co->fuel, 0.f, m_fuel_tank);
        return;
    }
    // первый спавн машины: случайный остаток в баке
    if (!pSettings->section_exist(parts_section))
        return;
    LPCSTR sect = cNameSect().c_str();
    float fmin = READ_IF_EXISTS(pSettings, r_float, parts_section, "spawn_fuel_min", 1.f);
    float fmax = READ_IF_EXISTS(pSettings, r_float, parts_section, "spawn_fuel_max", 1.f);
    fmin = READ_IF_EXISTS(pSettings, r_float, sect, "parts_spawn_fuel_min", fmin);
    fmax = READ_IF_EXISTS(pSettings, r_float, sect, "parts_spawn_fuel_max", fmax);
    m_fuel = m_fuel_tank * ::Random.randF(fmin, _max(fmin, fmax));
}

void CCar::PartsSync(CSE_ALifeCar* co)
{
    if (!m_parts_enabled)
        return;
    co->part_states.resize(cpCount);
    for (int i = 0; i < cpCount; ++i)
    {
        co->part_states[i].installed = m_parts[i].installed ? 1 : 0;
        co->part_states[i].condition = m_parts[i].condition;
    }
}

void CCar::PartsApplyWheel(int slot)
{
    const auto& cfg = Cfg();
    const SCarPart& part = m_parts[slot];
    IKinematics* K = smart_cast<IKinematics*>(Visual());
    for (u16 bone_id : part.bones)
    {
        auto it = m_wheels_map.find(bone_id);
        if (it == m_wheels_map.end())
            continue;
        auto& cp = it->second.collision_params;
        cp.part_collide = part.installed;
        if (part.condition <= EPS)
        {
            // пробитое колесо: машина проседает и плохо держит дорогу
            cp.part_mu = cfg.flat_wheel_grip;
            cp.part_spring = cfg.flat_wheel_spring;
        }
        else
        {
            cp.part_mu = cfg.wheel_min_grip + (1.f - cfg.wheel_min_grip) * part.condition;
            cp.part_spring = 1.f;
        }
        if (!!K->LL_GetBoneVisible(bone_id) != part.installed)
            K->LL_SetBoneVisible(bone_id, part.installed, TRUE);
    }
}

void CCar::PartsDamage(int slot, float amount)
{
    SCarPart& part = m_parts[slot];
    if (!part.slot || !part.installed || amount <= 0.f)
        return;
    const bool was_whole = part.condition > EPS;
    part.condition = _max(0.f, part.condition - amount);
    if (IsWheelSlot(slot) && was_whole != (part.condition > EPS))
        PartsApplyWheel(slot);
}

void CCar::PartsHit(const SHit& hit)
{
    if (!m_parts_enabled)
        return;
    const float power = hit.damage();
    if (power <= 0.f)
        return;
    const auto& cfg = Cfg();

    auto wi = m_wheels_map.find(u16(hit.bone()));
    if (wi != m_wheels_map.end() && wi->second.part_slot < cpCount)
    {
        const int slot = wi->second.part_slot;
        PartsDamage(slot, power * (hit.hit_type == ALife::eHitTypeStrike ? cfg.wheel_strike_scale : cfg.wheel_hit_scale));
        PartsApplyWheel(slot);
        return;
    }

    float k = 0.f;
    switch (hit.hit_type)
    {
    case ALife::eHitTypeStrike: k = cfg.engine_strike_scale; break;
    case ALife::eHitTypeExplosion: k = cfg.engine_explosion_scale; break;
    case ALife::eHitTypeFireWound:
    case ALife::eHitTypeWound:
    case ALife::eHitTypeWound_2:
        if (::Random.randF() < cfg.engine_hit_chance)
            k = cfg.engine_hit_scale;
        break;
    default: break;
    }
    if (k > 0.f)
    {
        PartsDamage(cpSparkPlug, power * k * ::Random.randF(0.5f, 1.f));
        PartsDamage(cpBattery, power * k * ::Random.randF(0.5f, 1.f));
    }

    if (hit.hit_type == ALife::eHitTypeExplosion)
    {
        for (int slot = cpWheelFL; slot <= cpWheelBR; ++slot)
        {
            PartsDamage(slot, power * cfg.wheel_hit_scale * ::Random.randF(0.3f, 1.f));
            PartsApplyWheel(slot);
        }
    }
}

// lights and horn: a running engine feeds them, a stopped one needs a charged battery
bool CCar::HasPower() const
{
    if (!m_parts_enabled || b_engine_on)
        return true;
    const SCarPart& battery = m_parts[cpBattery];
    return !battery.slot || (battery.installed && battery.condition > EPS);
}

bool CCar::PartsTryStart()
{
    if (!m_parts_enabled)
        return true;
    const auto& cfg = Cfg();
    SCarPart& battery = m_parts[cpBattery];
    SCarPart& plug = m_parts[cpSparkPlug];

    if (!battery.installed)
    {
        m_last_start_result = srNoBattery;
        return false;
    }
    if (battery.condition < cfg.battery_min_start)
    {
        // стартер не крутит
        battery.condition = _max(0.f, battery.condition - cfg.battery_start_drain * 0.25f);
        m_last_start_result = srBatteryDead;
        return false;
    }
    battery.condition = _max(0.f, battery.condition - cfg.battery_start_drain);

    if (!plug.installed)
    {
        m_last_start_result = srNoSparkPlug;
        m_car_sound->StartFail();
        return false;
    }
    if (plug.condition <= EPS)
    {
        m_last_start_result = srSparkPlugBroken;
        m_car_sound->StartFail();
        return false;
    }

    // шанс завестись зависит от свечи, слабый аккумулятор его снижает
    float chance = cfg.start_chance_min + (1.f - cfg.start_chance_min) * plug.condition;
    float battery_k = (battery.condition - cfg.battery_min_start) / _max(0.5f - cfg.battery_min_start, EPS);
    clamp(battery_k, 0.f, 1.f);
    chance *= 0.5f + 0.5f * battery_k;
    if (::Random.randF() > chance)
    {
        m_last_start_result = srMisfire;
        m_car_sound->StartFail();
        return false;
    }
    return true;
}

void CCar::PartsUpdate(float dt)
{
    if (!m_parts_enabled || dt <= 0.f || b_exploded)
        return;
    const auto& cfg = Cfg();
    SCarPart& battery = m_parts[cpBattery];
    SCarPart& plug = m_parts[cpSparkPlug];

    m_parts_stall_check_time += dt;
    const bool second_tick = m_parts_stall_check_time >= 1.f;
    if (second_tick)
        m_parts_stall_check_time -= 1.f;

    if (b_engine_on && !b_starting)
    {
        if (battery.installed)
            battery.condition = _min(1.f, battery.condition + cfg.battery_charge_rate * dt);
        if (plug.installed)
            plug.condition = _max(0.f, plug.condition - cfg.spark_plug_wear_per_min * dt / 60.f);

        if (!plug.installed || plug.condition <= EPS)
        {
            m_last_start_result = srSparkPlugBroken;
            Stall();
            return;
        }

        if (cfg.wheel_wear_per_km > 0.f && m_pPhysicsShell)
        {
            Fvector vel;
            m_pPhysicsShell->get_LinearVel(vel);
            const float wear = cfg.wheel_wear_per_km * vel.magnitude() * dt / 1000.f;
            for (int slot = cpWheelFL; slot <= cpWheelBR; ++slot)
                PartsDamage(slot, wear);
        }

        if (second_tick)
        {
            // изношенная свеча: двигатель может заглохнуть на ходу
            if (plug.condition < cfg.stall_threshold && ::Random.randF() < cfg.stall_chance * (1.f - plug.condition / cfg.stall_threshold))
            {
                m_last_start_result = srMisfire;
                Stall();
            }
            for (int slot = cpWheelFL; slot <= cpWheelBR; ++slot)
                PartsApplyWheel(slot);
        }
    }
    else if (!b_engine_on && IsLightsOn())
    {
        if (battery.installed)
            battery.condition = _max(0.f, battery.condition - cfg.battery_lights_drain * dt);
    }

    // the battery ran dry or was removed with the engine off: everything electric goes out
    if (!HasPower())
    {
        if (IsLightsOn())
            m_lights.TurnOffHeadLights();
        m_lights.TurnOffStopLights();
        m_lights.TurnOffReverseLights();
        m_car_sound->HornStop();
    }
}

//////////////////////////////////////////////////////////////////////////
// script

bool CCar::HasPartSlot(LPCSTR part)
{
    const int i = PartIndex(part);
    return m_parts_enabled && i >= 0 && m_parts[i].slot;
}

bool CCar::IsPartInstalled(LPCSTR part) { return HasPartSlot(part) && m_parts[PartIndex(part)].installed; }

float CCar::GetPartCondition(LPCSTR part) { return HasPartSlot(part) ? m_parts[PartIndex(part)].condition : 0.f; }

void CCar::SetPartCondition(LPCSTR part, float condition)
{
    if (!HasPartSlot(part))
        return;
    const int i = PartIndex(part);
    clamp(condition, 0.f, 1.f);
    m_parts[i].condition = condition;
    if (IsWheelSlot(i))
        PartsApplyWheel(i);
}

bool CCar::InstallPart(LPCSTR part, float condition)
{
    if (!HasPartSlot(part))
        return false;
    const int i = PartIndex(part);
    if (m_parts[i].installed)
        return false;
    clamp(condition, 0.f, 1.f);
    m_parts[i].installed = true;
    m_parts[i].condition = condition;
    if (IsWheelSlot(i))
    {
        PartsApplyWheel(i);
        // снятое колесо проваливается сквозь землю: контакт включаем плавно, иначе машину выбросит вверх
        const u32 blend_ms = iFloor(Cfg().wheel_install_blend_time * 1000.f);
        for (u16 bone_id : m_parts[i].bones)
        {
            auto it = m_wheels_map.find(bone_id);
            if (it == m_wheels_map.end())
                continue;
            it->second.collision_params.blend_time_ms = blend_ms;
            it->second.collision_params.blend_start = blend_ms ? _max(Device.dwTimeGlobal, 1u) : 0;
        }
        if (m_pPhysicsShell)
            m_pPhysicsShell->Enable();
    }
    return true;
}

float CCar::RemovePart(LPCSTR part)
{
    if (!HasPartSlot(part))
        return -1.f;
    const int i = PartIndex(part);
    if (!m_parts[i].installed)
        return -1.f;
    m_parts[i].installed = false;
    if (i == cpSparkPlug && b_engine_on)
        Stall();
    if (IsWheelSlot(i))
    {
        PartsApplyWheel(i);
        if (m_pPhysicsShell)
            m_pPhysicsShell->Enable();
    }
    return m_parts[i].condition;
}
