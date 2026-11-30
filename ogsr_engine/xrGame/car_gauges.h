#pragma once

// Dashboard gauge bones of a car model (agent/game_PLAN_car_dashboard.md): needles, clock hands, gear lever; moving parts (G3): fans,
// the BRDM water-jet impeller (turbine_rot), engine block shake.
// The model config (OGF user data) has one section per gauge bone: the section name is the bone, the key without a value is the
// gauge type, the other keys are prefixed with the type ([oil] pressure, pressure_max_angle = ..). Only the car the actor drives or whose
// engine runs moves its gauges and parts (user decisions Q2, Q3; CCar::UpdateDashboard): attach() puts a bone callback on every driven gauge bone, detach() gives the bones their previous
// callbacks back (the physics shell's bctPhysics marks), so the needles of every other car stay in the bind pose.
// Threads: load / attach / detach / update on the main thread (CCar); the bone callback runs where the kinematics computes the bones
// and only reads the angle update() wrote.

class CBoneInstance;
class CInifile;
class IKinematics;

namespace car_gauges
{
enum class gauge_type : u8
{
    speedometer,
    tachometer,
    fuel,
    temp,
    battery,
    pressure,
    brakes_pressure,
    brakes_pressure_apply,
    gauge,
    clock_hours,
    clock_minutes,
    clock_seconds,
    gear,
    fan,
    engine,
    blower,
    turbine, // no config section in the pack: the bone turbine_rot
};

// what the gauges show, filled by CCar once per frame
struct car_state
{
    float speed_kmh{};
    float rpm{}; // revolutions per minute
    float fuel{}; // 0..1 of the tank
    bool engine_on{};
    u32 gear{}; // CCar transmission index: 0 = reverse, 1.. = forward gears
    u32 gear_count{}; // forward gears
    float idle_rpm{}; // idling_engine_rpm
    bool braking{}; // foot or hand brake
    float day_time_sec{}; // game time of day
    float time{}; // seconds, any steady clock (Device.fTimeGlobal): the engine heat and brake air models also cover the time between drives
    float dt{}; // seconds since the last update
};

class dashboard
{
public:
    dashboard() = default;
    dashboard(const dashboard&) = delete;
    dashboard& operator=(const dashboard&) = delete;

    // reads the gauge sections of the bones the model has; unknown types are skipped. Moving part bones without a section (engine,
    // turbine_rot, fan, engine_fan) get default numbers
    void load(IKinematics& kinematics, CInifile& ini);
    void clear(IKinematics* kinematics);

    void attach(IKinematics& kinematics);
    void detach(IKinematics& kinematics);
    [[nodiscard]] bool attached() const { return m_attached; }

    void update(IKinematics& kinematics, const car_state& state);

    // for tests: "bone type angle;" per gauge (angle in degrees, the gear lever "x/side", a fan or turbine "angle@spin" with the spin
    // in degrees per second, an engine "angle@amplitude"), "-" for a gauge that is not driven
    [[nodiscard]] xr_string info() const;
    // for calibration tests (G4): the gauges show this speed / rpm instead of the car's (negative: the car's again); heat and air (0..1)
    // set the engine heat and brake air models once (negative: left as they are)
    void set_test_values(const float speed_kmh, const float rpm, const float heat, const float air)
    {
        m_test_speed = speed_kmh;
        m_test_rpm = rpm;
        if (heat >= 0.f)
            m_heat = std::min(heat, 1.f);
        if (air >= 0.f)
            m_air = std::min(air, 1.f);
    }
    // for calibration tests (G4): the gear lever shows this transmission index while the engine runs (negative: the car's gear again)
    void set_test_gear(const int gear) { m_test_gear = gear; }
    [[nodiscard]] size_t size() const { return m_gauges.size(); }

private:
    struct gauge
    {
        u16 bone{};
        gauge_type type{};
        bool driven{};
        shared_str name{};
        // the section's numbers, by meaning (degrees, km/h, rpm as the configs write them)
        float offset{};
        float factor{};
        float angle{}; // full-scale angle (fuel, temp, ...)
        float min_value{};
        float max_value{};
        // gear lever
        bool manual{};
        float speed{};
        float x_drive{}, x_park{}, x_reverse{};
        float side_left{}, side_middle{}, side_right{};
        // fan with fan_engine = false: spins whenever the actor is in (the UAZ cabin fan)
        bool always{};
        // state, radians: the bone callback reads these
        float current{};
        float current_side{};
        // moving parts: fan / turbine spin (rad / s), engine shake amplitude (degrees) and its two phases
        float spin{};
        float phase{};
        float phase2{};
        // the bone's callback before attach()
        void (*prev_callback)(CBoneInstance*){};
        void* prev_param{};
        u32 prev_type{};
        bool prev_overwrite{};
    };

    static void bone_callback(CBoneInstance* bone);
    void set_callback(IKinematics& kinematics, gauge& g);
    void restore_callback(IKinematics& kinematics, gauge& g);

    xr_vector<gauge> m_gauges; // filled by load() only: the callbacks point into it
    bool m_attached{};
    float m_test_speed{-1.f};
    float m_test_rpm{-1.f};
    int m_test_gear{-1};
    // G2 models (user decision Q1), 0..1: engine heat (warms with the engine on, faster with rpm; cools after it stops) and brake air
    // (the compressor fills it with the engine on, each brake press uses some, a slow leak); a spawned car starts cold and empty
    float m_heat{};
    float m_air{};
    float m_air_fill_tau{25.f};
    float m_last_time{-1.f};
    bool m_last_engine_on{};
    bool m_last_braking{};
    void update_models(const car_state& state, float rpm);
};
} // namespace car_gauges
