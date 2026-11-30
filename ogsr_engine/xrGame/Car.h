#pragma once

#include "Entity.h"
// #include "../xrphysics/PHDynamicData.h"
#include "../xrPhysics/PhysicsShell.h"
#include "../xrPhysics/PHUpdateObject.h"
#include "script_entity.h"
#include "CarLights.h"
// #include "phobject.h"
#include "holder_custom.h"
#include "PHSkeleton.h"
#include "DamagableItem.h"
#include "PHCollisionDamageReceiver.h"
#include "CarDamageParticles.h"
#include "xrserver_objects_alife.h"
#include "CarDamageParticles.h"
#include "hit_immunity.h"
#include "Explosive.h"
#include "PHDestroyable.h"
#include "DelayedActionFuse.h"
#include "InventoryBox.h"
#include "car_gauges.h"
// refs
class ENGINE_API CBoneInstance;
class CActor;
class CInventory;
class CSE_PHSkeleton;
class CCartridge;
class CCarWeapon;
struct dxGeomUserData;
struct dSurfaceParameters;
// defs

#ifdef DEBUG
#include "../xr_3da/StatGraph.h"
#include "PHDebug.h"
#endif

class CScriptEntityAction;
class car_memory;

class CCar : public CEntity,
             public CScriptEntity,
             public CPHUpdateObject,
             public CHolderCustom,
             public CPHSkeleton,
             public CDamagableItem,
             public CPHDestroyable,
             public CPHCollisionDamageReceiver,
             public CHitImmunity,
             public CExplosive,
             public CDelayedActionFuse,
             public IInventoryBox
{
private:
    collide::rq_results RQR;

#ifdef DEBUG
    CFunctionGraph m_dbg_power_rpm;
    CFunctionGraph m_dbg_torque_rpm;
    CStatGraph* m_dbg_dynamic_plot;
    bool b_plots;
    float _stdcall TorqueRpmFun(float rpm) { return Parabola(rpm) / rpm; }
    void InitDebug();
    void DbgSheduleUpdate();
    void DbgUbdateCl();
    void DbgCreatePlots();
    void DBgClearPlots();
#endif
    ////////////////////////////////////////////////////////////////////
    Flags16 async_calls;
    static const u16 cAsCallsnum = 9;
    enum EAsyncCalls
    {
        ascSndTransmission = 1 << 0,
        ascSndStall = 1 << 1,
        ascExhoustStop = 1 << 2,
        // lights and the turret must not be switched in the physics step (second thread, parallel with rendering): queued for UpdateCL
        ascStopLightsOn = 1 << 3,
        ascStopLightsOff = 1 << 4,
        ascReverseLightsOn = 1 << 5,
        ascReverseLightsOff = 1 << 6,
        ascWeaponOn = 1 << 7,
        ascWeaponOff = 1 << 8,
        ascLast = 1 << cAsCallsnum
    };
    void ASCUpdate();
    void ASCUpdate(EAsyncCalls c);
    void AscCall(EAsyncCalls c);
    // switch now on the main thread, queue from the physics step; a direct switch drops a queued opposite one
    void ASCSwitch(EAsyncCalls on, EAsyncCalls off, bool b);
    void SwitchStopLights(bool on);
    void SwitchReverseLights(bool on);
    void SwitchWeapon(bool on);
    ////////////////////////////////////////////////////////////////////////////////////////
    virtual bool CanRemoveObject();
    ////////////////////////////////////////////////////////////////////////
    static BONE_P_MAP bone_map; // interface for PhysicsShell
    static void ActorObstacleCallback(bool& do_colide, bool bo1, dContact& c, SGameMtl* material_1, SGameMtl* material_2);
    virtual void PhDataUpdate(float step);
    virtual void PhTune(float step);
    /////////////////////////////////////////////////////////////////////////
    virtual void ApplyDamage(u16 level);
    virtual float Health() { return GetfHealth(); }
    virtual void ChangeCondition(float fDeltaCondition);
    virtual void StartTimerEffects() {};
    //////////////////////////////////////////////////////////////////////////////////////////////////////////////
    virtual CPhysicsShellHolder* PPhysicsShellHolder() { return static_cast<CPhysicsShellHolder*>(this); }
    virtual ICollisionDamageReceiver* PHCollisionDamageReceiver() { return this; }

    ////////////////////////////////////////////////////////////////////////
    CCarDamageParticles m_damage_particles;
    ///////////////////////////////////////////////////////////////////////
protected:
    enum ECarCamType
    {
        ectFirst = 0,
        ectChase,
        ectFree
    };

public:
    bool rsp, lsp, fwp, bkp, brp;
    // parked (Init, detach_Actor): the hand brake is re-applied every physics step after UpdatePower, which sets the driving wheels' torque;
    // cleared by ReleaseBreaks (attach_Actor, the player's or a script's input)
    bool m_parked{};
    // scripted input (bfAssignMovement): the keys of the last feed (presses / releases only on a change) and the action's speed, m/s
    // (0: none), the cap of the drive target speed while no one drives
    u32 m_script_keys{};
    float m_script_speed{};
    Fmatrix m_root_transform;
    Fvector m_exit_position;

    enum eStateDrive
    {
        drive,
        neutral
    };

    eStateDrive e_state_drive;

    enum eStateSteer
    {
        right,
        idle,
        left
    };

    eStateSteer e_state_steer;

    bool b_wheels_limited;
    bool b_engine_on;
    bool b_clutch;
    bool b_starting;
    bool b_stalling;
    bool b_breaks;
    bool b_transmission_switching;

    u32 m_dwStartTime;
    float m_fuel;
    float m_fuel_tank;
    float m_fuel_consumption;
    float m_fuel_per_meter{-1.f}; // litres per metre driven (system section fuel_consumption), < 0 - legacy rpm formula
    float m_fuel_idle_rate{}; // litres per second with engine running
    u16 m_driver_anim_type;

    float m_break_start;
    float m_break_time;
    float m_breaks_to_back_rate;
    float m_power_neutral_factor; // multiplier for power when accelerator is not pressed (0-1,0.25)
    bool b_exploded;

    struct SWheel : public CDamagableHealthItem
    {
        typedef CDamagableHealthItem inherited;
        u16 bone_id;
        bool inited;
        float radius{};
        CPhysicsJoint* joint;
        CCar* car;
        u8 part_slot{u8(-1)}; // ECarPart slot controlling this wheel, -1 - none
        struct SWheelCollisionParams
        {
            float spring_factor;
            float damping_factor;
            float mu_factor;
            // car parts: removed wheel does not collide, worn/flat wheel has less grip and softer suspension
            bool part_collide{true};
            float part_mu{1.f};
            float part_spring{1.f};
            // just installed wheel may sit deep in the ground (removed wheel doesn't collide and sinks):
            // contact stiffness ramps up over blend_time_ms instead of an instant push-out that launches the car
            u32 blend_start{};
            u32 blend_time_ms{};
            SWheelCollisionParams();
        } collision_params;

        IC static void applywheelCollisionParams(const dxGeomUserData* ud, bool& do_colide, dContact& c, SGameMtl* material_1, SGameMtl* material_2);
        static void WheellCollisionCallback(bool& do_colide, bool bo1, dContact& c, SGameMtl* material_1, SGameMtl* material_2);

        // progressive suspension ([wheels_params] / wheel section keys): past suspension_distance of travel the hinge2 spring and
        // damping grow with the travel (x suspension_force_inc), a bump stop instead of the body hitting the wheels; suspension_inertia
        // smooths the growth, the drop back is immediate
        float susp_distance{};
        float susp_force_inc{};
        float susp_spring_factor{1.f};
        float susp_damping_factor{1.f};
        float susp_inertia{0.5f};
        // the joint's factors without the progressive part: the model's, with the damage applied (ApplyDamage changes these)
        float spring_base{1.f};
        float damping_base{1.f};
        float spring_last{1.f};
        float damping_last{1.f};
        // hinge2 steer angle, written in the physics step for the visual suspension bones (read where the bones are calculated)
        float steer_angle{};
        void UpdateSuspension();

        void Init(); // asumptions: bone_map is 1. ini parsed 2. filled in 3. bone_id is set
        void Load(LPCSTR section);

        void RestoreNetState(const CSE_ALifeCar::SWheelState& a_state);
        void SaveNetState(CSE_ALifeCar::SWheelState&);
        void SaveNetState(NET_Packet& P);


        void ApplyDriveAxisVel(float vel);
        void ApplyDriveAxisTorque(float torque);
        void ApplyDriveAxisVelTorque(float vel, float torque);
        void ApplySteerAxisVel(float vel);
        void ApplySteerAxisTorque(float torque);
        void ApplySteerAxisVelTorque(float vel, float torque);
        void SetSteerLoLimit(float lo);
        void SetSteerHiLimit(float hi);
        void SetSteerLimits(float hi, float lo);

        virtual void ApplyDamage(u16 level);
        SWheel(CCar* acar)
        {
            bone_id = BI_NONE;
            car = acar;
            joint = nullptr;
            inited = false;
        }
    };
    struct SWheelDrive
    {
        SWheel* pwheel;
        float pos_fvd;
        float gear_factor;
        void Init();
        void Drive();
        void Neutral();
        void UpdatePower();
        float ASpeed();
        void Load(LPCSTR /*section*/){};
    };
    struct SWheelSteer
    {
        SWheel* pwheel;
        float pos_right;
        float lo_limit;
        float hi_limit;
        float steering_velocity;
        float steering_torque;
        bool limited; // zero limited for idle steering drive
        float GetSteerAngle();

        void Init();
        void SteerRight();
        void SteerLeft();
        void SteerIdle();
        void Limit();
        void Load(LPCSTR /*section*/){};
    };
    struct SWheelBreak
    {
        SWheel* pwheel;
        float break_torque;
        float hand_break_torque;
        void Init();
        void Break(float k);
        void HandBreak();
        void Neutral();
        void Load(LPCSTR section);
    };

    struct SExhaust
    {
        u16 bone_id;
        Fmatrix transform;
        // Fvector				velocity;
        CParticlesObject* p_pgobject;
        CPhysicsElement* pelement;
        CCar* pcar;
        void Init();
        void Play();
        void Stop();
        void Update();
        void Clear();
        SExhaust(CCar* acar)
        {
            bone_id = BI_NONE;
            pcar = acar;
            p_pgobject = nullptr;
            pelement = nullptr;
        }
        // owns p_pgobject: the implicit copy would destroy it twice after a reallocation of m_exhausts
        SExhaust(const SExhaust&) = delete;
        SExhaust& operator=(const SExhaust&) = delete;
        SExhaust(SExhaust&& o) noexcept : bone_id(o.bone_id), transform(o.transform), p_pgobject(o.p_pgobject), pelement(o.pelement), pcar(o.pcar) { o.p_pgobject = nullptr; }
        SExhaust& operator=(SExhaust&& o) noexcept
        {
            if (this != &o)
            {
                Clear();
                bone_id = o.bone_id;
                transform = o.transform;
                p_pgobject = o.p_pgobject;
                pelement = o.pelement;
                pcar = o.pcar;
                o.p_pgobject = nullptr;
            }
            return *this;
        }
        ~SExhaust();
    };

    struct SDoor;
    struct SDoor : public CDamagableHealthItem
    {
        typedef CDamagableHealthItem inherited;
        u16 bone_id;
        CCar* pcar;
        bool update{};
        CPhysicsJoint* joint;
        float torque;
        float a_vel;
        float pos_open{};
        float opened_angle{};
        float closed_angle{};
        bool pos_open_invert{}; // door section key pos_open_invert: the door opens to the other limit
        // the closed door keeps its physics element (held at the limit by the hinge motor): door section key no_deactivate, or another joint
        // hangs on the door (GAZ-69 windscreen frame: the joint "cross"). Deactivating the element left that joint without its first
        // body in the ODE world, and the next step crashed (amotorComputeGlobalAxes)
        bool no_deactivate{};
        u32 open_time{};
        // car_sound keys <door bone>_open / <door bone>_close
        ref_sound snd_open;
        ref_sound snd_close;
        bool snd_close_queued{};
        struct SDoorway
        {
            Fvector2 door_plane_ext;
            _vector2<int> door_plane_axes;
            SDoor* door;
            SDoorway();
            void SPass();
            void Init(SDoor* adoor);
            void Trace(const Fvector& point, const Fvector& dir);
        };
        Fvector2 door_plane_ext;
        _vector2<int> door_plane_axes;
        Fvector door_dir_in_door;
        Fmatrix closed_door_form_in_object;
        void Use();
        void Switch();
        void Init();
        void Open();
        void Close();
        void Break();
        virtual void ApplyDamage(u16 level);
        void Update();
        float GetAngle();
        bool CanEnter(const Fvector& pos, const Fvector& dir, const Fvector& foot_pos);
        bool IsInArea(const Fvector& pos, const Fvector& dir);
        bool IsFront(const Fvector& pos, const Fvector& dir);
        bool CanExit(const Fvector& pos, const Fvector& dir);
        bool TestPass(const Fvector& pos, const Fvector& dir);
        // bool TestPass1(const Fvector& pos,const Fvector& dir);
        void GetExitPosition(Fvector& pos);
        void ApplyOpenTorque();
        void ApplyTorque(float atorque, float aa_vel);
        void ApplyCloseTorque();
        void NeutralTorque(float atorque);
        void ClosingToClosed();
        void ClosedToOpening();
        void PlaceInUpdate();
        void RemoveFromUpdate();

        void SaveNetState(NET_Packet& P);
        void SaveNetState(CSE_ALifeCar::SDoorState&);
        void RestoreNetState(const CSE_ALifeCar::SDoorState& a_state);

        void SetDefaultNetState();
        void UpdateSounds(); // main thread
        void SoundPosition(Fvector& pos) const;
        void DoorwayPosition(Fvector& pos) const; // where the closed door is, in the world
        void Destroy();
        enum eState
        {
            opening,
            closing,
            opened,
            closed,
            broken
        };
        eState state;
        SDoor(CCar* acar)
        {
            bone_id = BI_NONE;
            pcar = acar;
            joint = nullptr;
            state = closed;
            torque = 500.f;
            a_vel = M_PI;
        }
    };

    struct SCarSound
    {
        ref_sound snd_engine;
        ref_sound snd_engine_start;
        ref_sound snd_engine_stop;
        ref_sound snd_transmission;
        ref_sound snd_engine_start_fail; // starter turns but engine does not start (car parts)
        ref_sound snd_horn;

        enum ESoundState
        {
            sndOff,
            sndStalling,
            sndStoping,
            sndStarting,
            sndDrive
        } eCarSound{};
        void Update();
        void UpdateStarting();
        void UpdateStoping();
        void UpdateStalling();
        void UpdateDrive();
        void SwitchState(ESoundState new_state);
        void SetSoundPosition(ref_sound& snd);
        void SwitchOff();
        void SwitchOn();
        void Init();
        void Destroy();
        void Start();
        void Stop();
        void Stall();
        void Drive();
        void TransmissionSwitch();
        void StartFail();
        void HornStart();
        void HornStop();

        SCarSound(CCar* car);
        ~SCarSound();
        Fvector relative_pos;
        float volume;
        u32 engine_start_delay{}; // snd_engine starts after engine_start_delay ms by snd_engine_start
        u32 time_state_start{};
        CCar* pcar;
    }* m_car_sound;

private:
    typedef CEntity inherited;

private:
    CCarWeapon* m_car_weapon;
    // gun stabilizer (CarCameras.cpp): the hull transform of the last camera update
    Fmatrix m_wpn_stab_xform{};
    bool m_wpn_stab_valid{};
    void StabilizeWeaponView();
    // gunner camera ([mounted_weapon_definition] cam_bone / cam_pos_rel): the first-person camera while the turret is on
    // the camera turns with the view around the turret's pivot (rotate_y_bone), at the bind offset of cam_bone plus cam_pos_rel: not
    // with the lagging barrel
    u16 m_gunner_cam_bone{BI_NONE};
    u16 m_gunner_pivot_bone{BI_NONE};
    Fvector m_gunner_cam_offset{};
    bool GunnerCameraPos(Fvector& P);
    float m_steer_angle;
    bool m_repairing;
    u16 m_bone_steer;
    // dashboard needles, clock hands, gear lever, fans and engine shake; moved while the actor drives or the engine runs (car_gauges.h)
    car_gauges::dashboard m_dashboard;
    float m_dashboard_release_time{}; // Device.fTimeGlobal: detach after the engine stopped with nobody in (the shake fades first)
    void UpdateDashboard();
    CCameraBase* camera[3];
    CCameraBase* active_camera;

    // car_definition camera_pos_firsteye / camera_pos_lookat / camera_pos_free, or camera_pos for all three
    Fvector m_camera_position_firsteye;
    Fvector m_camera_position_lookat;
    Fvector m_camera_position_free;

    // the chase camera (CarCameras.cpp) is not linked to the hull: it follows the car's heading only, eased, and its point's height
    // eased, so it neither pitches nor rolls with the car nor jumps on each bump; [car_look_cam] follow_yaw_speed / follow_height_speed
    float m_chase_yaw{};
    float m_chase_height{};
    float m_chase_yaw_speed{};
    float m_chase_height_speed{};
    bool m_chase_valid{};
    void ChaseCameraPos(Fvector& P);

    ////////////////////////////////////////////////////
    friend struct SWheel;
    friend struct SDoor;

    xr_map<u16, SWheel> m_wheels_map;
    xr_vector<SWheelDrive> m_driving_wheels;
    xr_vector<SWheelSteer> m_steering_wheels;
    xr_vector<SWheelBreak> m_breaking_wheels;
    xr_vector<SExhaust> m_exhausts;
    shared_str m_exhaust_particles;
    xr_map<u16, SDoor> m_doors;
    xr_vector<SDoor*> m_doors_update;
    xr_vector<Fvector> m_gear_ratious;
    Fmatrix m_sits_transforms; // driver_place
    float m_current_gear_ratio;

    /////////////////////////////////////////////////////////////
    bool b_auto_switch_transmission;
    // g_car_manual_gearbox (console): the player shifts in every car
    bool AutoTransmission() const;

    /////////////////////////////////////////////////////////////
    float m_doors_torque_factor;
    /////////////////////////////////////////////////////////////

    float m_max_power; // best rpm
    float m_power_increment_factor;
    float m_power_decrement_factor;
    float m_rpm_increment_factor;
    float m_rpm_decrement_factor;
    /////////////////////porabola
    float m_a, m_b, m_c;

    float m_current_engine_power;
    float m_current_rpm;

    float m_axle_friction;

    float m_fSaveMaxRPM;
    float m_max_rpm;
    float m_min_rpm;
    float m_power_rpm; // max power
    float m_torque_rpm; // max torque

    float m_steering_speed;
    float m_ref_radius;
    size_t m_current_transmission_num;
    ///////////////////////////////////////////////////
    CCarLights m_lights;
    ////////////////////////////////////////////////////
    /////////////////////////////////////////////////
    void InitParabola();
    float _stdcall Parabola(float rpm);
    // float GetSteerAngle();
    void LimitWheels();
    void Drive();
    void Starter();
    void StartEngine();
    void StopEngine();
    void Stall();
    void Clutch();
    void Unclutch();
    void SwitchEngine();
    void NeutralDrive();
    void UpdatePower();
    void ReleasePedals();
    void ResetKeys();

    ////////////////////////////////////////////////////////////////////////////
    float RefWheelMaxSpeed();
    float RefWheelTargetSpeed();
    float EngineCurTorque();
    float RefWheelCurTorque();
    float EnginePower();
    float EngineDriveSpeed();
    float DriveWheelsMeanAngleRate();
    IC float EngineRpmFromWheels() { return _abs(DriveWheelsMeanAngleRate() * m_current_gear_ratio); }
    /////////////////////////////////////////////////////////////////////////
    void SteerRight();
    void SteerLeft();
    void SteerIdle();
    void Transmission(size_t num);
    void CircleSwitchTransmission();
    void TransmissionUp();
    void TransmissionDown();
    IC size_t CurrentTransmission() { return m_current_transmission_num; }
    void PressRight();
    void PressLeft();
    void PressForward();
    void PressBack();
    void PressBreaks();

    void ReleaseRight();
    void ReleaseLeft();
    void ReleaseForward();
    void ReleaseBack();
    void ReleaseBreaks();
    void Revert();
    float EffectiveGravity();
    float AntiGravityAccel();
    float GravityFactorImpulse();
    void StartBreaking();
    void StopBreaking();
    void UpdateBack();

    void HandBreak();
    void ReleaseHandBreak();
    void DriveForward();
    void DriveBack();
    void ParseDefinitions();
    void CreateSkeleton(CSE_Abstract* po); // creates m_pPhysicsShell
    void Init();

    void PlayExhausts();
    void StopExhausts();
    void UpdateExhausts();
    void ClearExhausts();
    void UpdateFuel(float time_delta);
    float AddFuel(float ammount); // ammount - fuel to load, ret - fuel loaded
    float GetFuel() { return m_fuel; };
    void SetFuel(float amount) { m_fuel = std::max(amount, 0.f); }
    float GetFuelTank() { return m_fuel_tank; }
    void CarExplode();
    ////////////////////////////////////////////		////////

    void OnCameraChange(int type);

    bool HUDview() { return IsFocused(); }

    static void cb_Steer(CBoneInstance* B);

    // Visual suspension bones: a model section named after a bone, with the key "suspension" (axles, calipers, steering knuckles).
    // With second_wheel (a dependent axle) the bone stands at the mean height of the two bones and turns along the line between them;
    // with first_wheel only it follows that wheel's height and turns with its steer angle (x steer_factor). move / steer switch the parts,
    // suspension_offset is added to the height. Only bones without a physics element
    struct SSuspensionBone
    {
        CCar* car{};
        u16 bone{BI_NONE};
        u16 first_wheel{BI_NONE};
        u16 second_wheel{BI_NONE};
        const SWheel* wheel{}; // first_wheel when it is a wheel: its steer angle
        float offset{};
        float steer_factor{1.f};
        bool steer{true};
        bool move{true};
        // the bone's callback before ours (the shell's bctPhysics mark)
        void (*prev_callback)(CBoneInstance*){};
        void* prev_param{};
        u32 prev_type{};
        bool prev_overwrite{};
    };
    xr_vector<SSuspensionBone> m_suspension_bones; // filled by LoadSuspensionBones only: the bone callbacks point into it
    static void cb_Suspension(CBoneInstance* B);
    void LoadSuspensionBones(IKinematics& K, CInifile& ini);
    // CPHShell::SetCallbacks gives a bone without a callback of its own the bctPhysics mark again: take the bones back
    void UpdateSuspensionBones(IKinematics& K);
    void ClearSuspensionBones(IKinematics* K);

    virtual void Hit(SHit* pHDS);
    virtual void Die(CObject* who);
    virtual void PHHit(SHit& H);
    bool WheelHit(float P, s16 element, ALife::EHitType hit_type);
    bool DoorHit(float P, s16 element, ALife::EHitType hit_type);

public:
    virtual bool allowWeapon() const { return false; }; //	{return true;};
    virtual bool HUDView() const;
    virtual Fvector ExitPosition() { return m_exit_position; }
    virtual Fvector ExitVelocity();
    void PrepareExitPosition();
    void GetVelocity(Fvector& vel) { m_pPhysicsShell->get_LinearVel(vel); }
    void cam_Update(float dt, float fov);
    void detach_Actor();
    bool attach_Actor(CGameObject* actor) override;
    bool is_Door(u16 id, xr_map<u16, SDoor>::iterator& i);
    bool is_Door(u16 id);
    bool DoorOpen(u16 id);
    bool DoorClose(u16 id);
    bool DoorUse(u16 id);
    bool DoorSwitch(u16 id);
    bool Enter(const Fvector& pos, const Fvector& dir, const Fvector& foot_pos);
    bool Exit(const Fvector& pos, const Fvector& dir);
    bool Use(const Fvector& pos, const Fvector& dir, const Fvector& foot_pos);
    // the use key, DayZ style (CActor): a tap opens / closes the door or trunk looked at, holding it gets in / out (Use)
    bool UseDoor(const Fvector& pos, const Fvector& dir);
    LPCSTR UseTip(u16 bone, const Fvector& actor_pos);
    // holding use gets in only next to an open entrance door (a door without a hinge is always open; a car without doors: anywhere)
    bool CanEnterNow(const Fvector& actor_pos);
    u16 RayBone(const Fvector& pos, const Fvector& dir, float range, bool mesh_only = false);
    Fvector UseRayStart(const Fvector& camera_pos);
    u16 UseDoorBone(const Fvector& camera_pos, const Fvector& dir);
    u16 UseBoneOwner(u16 bone);
    u16 DriverAnimationType();
    // Core events
    virtual DLL_Pure* _construct();
    virtual void Load(LPCSTR section);
    virtual BOOL net_Spawn(CSE_Abstract* DC);
    virtual void net_Destroy();
    virtual void UpdateCL();
    virtual void UpdateEx(float fov); // called by owner

    virtual void shedule_Update(u32 dt);
    virtual void renderable_Render(u32 context_id, IRenderable* root) override;
    virtual bool bfAssignMovement(CScriptEntityAction* tpEntityAction);
    virtual bool bfAssignObject(CScriptEntityAction* tpEntityAction);

    // Network
    virtual void net_Export(NET_Packet& P); // export to server
    virtual void net_Import(NET_Packet& P); // import from server
    virtual BOOL net_Relevant() { return getLocal(); }; // relevant for export to server
    virtual BOOL UsedAI_Locations();
    virtual void net_Relcase(CObject* O);
    // Input
    virtual void OnMouseMove(int x, int y);
    virtual void OnKeyboardPress(int dik);
    virtual void OnKeyboardRelease(int dik);
    virtual void OnKeyboardHold(int dik);
    virtual void vfProcessInputKey(int iCommand, bool bPressed);
    virtual void OnEvent(NET_Packet& P, u16 type);
    virtual void OnAfterExplosion();
    virtual void OnBeforeExplosion();
    virtual void GetRayExplosionSourcePos(Fvector& pos);
    virtual void ActivateExplosionBox(const Fvector& size, Fvector& in_out_pos) {};
    virtual void ResetScriptData(void* P = 0);

    virtual void Action(u16 id, u32 flags);
    virtual void SetParam(int id, Fvector2 val);
    virtual void SetParam(int id, Fvector val);
    bool HasWeapon();
    bool WpnCanHit();
    float FireDirDiff();
    bool isObjectVisible(CScriptGameObject* O);
    Fvector CurrentVel();
    virtual float GetfHealth() const { return CEntity::GetfHealth(); };
    virtual float SetfHealth(float value);

    // Hits
    virtual void HitSignal(float /**HitAmount/**/, Fvector& /**local_dir/**/, CObject* /**who/**/, s16 /**element/**/) {};
    virtual void HitImpulse(float /**amount/**/, Fvector& /**vWorldDir/**/, Fvector& /**vLocalDir/**/) {};
    void g_fireParams(CHudItem*, Fvector&, Fvector&, const bool for_cursor = false) override {}
    virtual u16 Initiator();
    // HUD
    virtual void OnHUDDraw(CCustomHUD* hud, u32 context_id, IRenderable* root) override;

    CCameraBase* Camera() { return active_camera; }
    void SetExplodeTime(u32 et);
    u32 ExplodeTime();
    CInventory* GetInventory() { return nullptr; } // the trunk is an IInventoryBox

    // trunk ([car_definition] trunk_bone): a container for loot and the turret's ammo
    CGameObject& object() override { return *this; }
    float UseDistance() override { return 3.f + Radius(); }
    bool HasTrunk() const { return m_trunk_bone != BI_NONE; }
    bool IsTrunkBone(u16 bone) const { return m_trunk_bone != BI_NONE && bone == m_trunk_bone; }
    // [car_definition] driver_place: the actor sits on that bone (and is shown in first person: hands on the wheel)
    bool HasDriverPlace() const { return m_has_driver_place; }
    void ShowTrunk();
    void OpenTrunkDoor();
    void CloseTrunkDoor();
    // one round of one of the ammo sections from the trunk into cartridge; false without such ammo
    bool TakeTurretRound(LPCSTR ammo_sections, CCartridge& cartridge);
    // the HUD ammo box while the actor drives with the turret on: its rounds in the trunk; false with the turret off
    bool GetTurretBriefInfo(II_BriefInfo& info);
    void VisualUpdate(float fov = 90.0f);
    void UpdateVehicleCabin();
    bool m_has_driver_place{};

protected:
    virtual void SpawnInitPhysics(CSE_Abstract* D);
    virtual void net_Save(NET_Packet& P);
    virtual BOOL net_SaveRelevant();
    void SaveNetState(NET_Packet& P);
    virtual void RestoreNetState(CSE_PHSkeleton* po);
    void SetDefaultNetState(CSE_PHSkeleton* po);
    void SyncNetState();

    // virtual bool IsHudModeNow() override { return false; };

public:
    CCar(void);
    virtual ~CCar(void);
    virtual BOOL AlwaysTheCrow();

public:
    virtual CEntity* cast_entity() { return this; }
    bool IsEngineOn();
    bool IsLightsOn();
    void SwitchLights();
    virtual float GetHotness() override { return 0.f; }

    // Car parts (DayZ / Project Zomboid style): wheels, battery, spark plug. Config: system section [car_parts]
    enum ECarPart : u8
    {
        cpWheelFL = 0,
        cpWheelFR,
        cpWheelBL,
        cpWheelBR,
        cpBattery,
        cpSparkPlug,
        cpCount
    };
    enum EStartResult : u8
    {
        srNone = 0,
        srOk,
        srNoFuel,
        srNoBattery,
        srBatteryDead,
        srNoSparkPlug,
        srSparkPlugBroken,
        srMisfire,
    };
    struct SCarPart
    {
        bool slot{}; // car has this slot (wheel slots need bound wheel bones)
        bool installed{true};
        float condition{1.f}; // battery: charge
        xr_vector<u16> bones; // wheel bones
    };

    bool PartsEnabled() const { return m_parts_enabled; }
    bool HasPower() const; // lights / horn: engine running or a charged battery (always without car parts)
    bool HasPartSlot(LPCSTR part);
    bool IsPartInstalled(LPCSTR part);
    float GetPartCondition(LPCSTR part);
    void SetPartCondition(LPCSTR part, float condition);
    bool InstallPart(LPCSTR part, float condition);
    float RemovePart(LPCSTR part); // returns condition of removed part, -1 if nothing removed
    int GetLastStartResult() const { return m_last_start_result; }
    // dashboard tests: "bone type angle;" per gauge bone, "-" for one not driven
    xr_string ScriptGaugesInfo() const { return m_dashboard.info(); }
    // test values (negative: off / unchanged): speed km/h, rpm, engine heat 0..1, brake air 0..1
    void ScriptGaugesTest(float speed_kmh, float rpm, float heat, float air) { m_dashboard.set_test_values(speed_kmh, rpm, heat, air); }
    // the gear lever shows this transmission index (0 reverse, 1.. forward) while the engine runs; negative: the car's again
    void ScriptGaugesTestGear(int gear) { m_dashboard.set_test_gear(gear); }

private:
    SCarPart m_parts[cpCount];
    bool m_parts_enabled{};
    u8 m_last_start_result{srNone};
    float m_parts_stall_check_time{};

    static int PartIndex(LPCSTR part);
    void PartsInit(); // after Init(): read config, bind wheel bones to slots
    void PartsSpawn(CSE_ALifeCar* co);
    void FuelLoad();
    void FuelSpawn(CSE_ALifeCar* co);
    void PartsSync(CSE_ALifeCar* co);
    void PartsApplyWheel(int slot);
    void PartsUpdate(float dt);
    void PartsHit(const SHit& hit);
    void PartsDamage(int slot, float amount);
    bool PartsTryStart();
    bool IsWheelMissing(const SWheel* wheel) const;

public:

private:
    template <class T>
    IC void fill_wheel_vector(LPCSTR S, xr_vector<T>& type_wheels);
    IC void fill_exhaust_vector(LPCSTR S, xr_vector<SExhaust>& exhausts);
    IC void fill_doors_map(LPCSTR S, xr_map<u16, SDoor>& doors);

    u16 m_trunk_bone{BI_NONE};
    bool m_trunk_auto_door{}; // trunk_bone was not in the doors: added as one, kept only if it has a joint
    xr_vector<u16> m_doors_together; // [car_definition] doors_use_recursive: one of them opens or closes, the others follow
    void DoorsFollow(u16 bone, bool open);
    xr_vector<u16> m_indoor_light_doors; // [lights] indoorlightdoors
    void UpdateIndoorLights();
    xr_vector<u16> m_enter_doors; // [car_definition] enter_doors, else the side doors (ParseDefinitions)
    void OnInUse(bool status) override;

    virtual void reinit();
    virtual void reload(LPCSTR section);
    virtual CGameObject* cast_game_object() { return this; }
    virtual CExplosive* cast_explosive() { return this; }
    virtual CPhysicsShellHolder* cast_physics_shell_holder() { return this; }
    virtual CParticlesPlayer* cast_particles_player() { return this; }
    virtual CScriptEntity* cast_script_entity() { return this; }
    virtual IDamageSource* cast_IDamageSource() { return this; }
    virtual CHolderCustom* cast_holder_custom() { return this; }

private:
    car_memory* m_memory;

public:
    DECLARE_SCRIPT_REGISTER_FUNCTION
};
add_to_type_list(CCar)
#undef script_type_list
#define script_type_list save_type_list(CCar)
