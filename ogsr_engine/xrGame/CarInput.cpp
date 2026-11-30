#include "stdafx.h"

#ifdef DEBUG

#include "PHDebug.h"
#endif
#include "alife_space.h"
#include "Hit.h"
#include "PHDestroyable.h"
#include "Car.h"
#include "Actor.h"
#include "cameralook.h"
#include "CameraFirstEye.h"
#include "script_entity_action.h"
#include "xr_level_controller.h"
#include "../Include/xrRender/Kinematics.h"
#include "Level.h"
#include "CarWeapon.h"

void CCar::OnMouseMove(int dx, int dy)
{
    if (Remote())
        return;

    CCameraBase* C = active_camera;
    float scale = (C->f_fov / g_fov) * psMouseSens * psMouseSensScale / 50.f;
    if (dx)
    {
        float d = float(dx) * scale;
        C->Move((d < 0) ? kLEFT : kRIGHT, _abs(d));
    }
    if (dy)
    {
        float d = ((psMouseInvert.test(1)) ? -1 : 1) * float(dy) * scale * 3.f / 4.f;
        C->Move((d > 0) ? kUP : kDOWN, _abs(d));
    }
}

bool CCar::bfAssignMovement(CScriptEntityAction* tpEntityAction)
{
    if (tpEntityAction->m_tMovementAction.m_bCompleted)
        return (false);

    const u32 l_tInput = tpEntityAction->m_tMovementAction.m_tInputKeys;

    // a parked car is released by the first feed without the hand brake key (before: by the release of that key fed every frame)
    if (m_parked && !(l_tInput & CScriptMovementAction::eInputKeyBreaks))
        ReleaseBreaks();

    // the engine first: a drive press does nothing with the engine off (ph_car starts with move.on + move.fwd in one action)
    const bool engine_was_on = b_engine_on;
    if (!!(l_tInput & CScriptMovementAction::eInputKeyEngineOn))
        StartEngine();
    if (!!(l_tInput & CScriptMovementAction::eInputKeyEngineOff))
        StopEngine();

    // this runs every frame; a key is pressed or released only when the mask changes, as a player's keys. Feeding every key every frame
    // kept the drive torque at the axle friction (each hand brake release set it before the physics step, UpdatePower restored it only
    // after), the starter on (no stall, power floored at idle) and shifted one gear per frame: scripted cars crawled at ~1.5 m/s
    static constexpr std::pair<int, u32> keys[] = {
        {kFWD, CScriptMovementAction::eInputKeyForward},       {kBACK, CScriptMovementAction::eInputKeyBack},
        {kL_STRAFE, CScriptMovementAction::eInputKeyLeft},     {kR_STRAFE, CScriptMovementAction::eInputKeyRight},
        {kACCEL, CScriptMovementAction::eInputKeyShiftUp},     {kCROUCH, CScriptMovementAction::eInputKeyShiftDown},
        {kJUMP, CScriptMovementAction::eInputKeyBreaks}};
    const u32 changed = l_tInput ^ m_script_keys;
    m_script_keys = l_tInput;
    for (const auto& [cmd, bit] : keys)
        if (changed & bit)
            vfProcessInputKey(cmd, !!(l_tInput & bit));

    // the engine came on with forward already held (pressed in an earlier action, while it was off): drive now, no new press comes
    if (!engine_was_on && b_engine_on && fwp && !bkp && !(changed & CScriptMovementAction::eInputKeyForward))
        DriveForward();

    // the action's speed (m/s, 0: none) caps the drive target speed (RefWheelTargetSpeed)
    const float speed = _abs(tpEntityAction->m_tMovementAction.m_fSpeed);
    if (!fsimilar(speed, m_script_speed))
    {
        m_script_speed = speed;
        if (e_state_drive == drive)
            Drive();
    }

    return (true);
}

bool CCar::bfAssignObject(CScriptEntityAction* tpEntityAction)
{
    CScriptObjectAction& l_tObjectAction = tpEntityAction->m_tObjectAction;
    if (l_tObjectAction.m_bCompleted || !xr_strlen(l_tObjectAction.m_caBoneName))
        return ((l_tObjectAction.m_bCompleted = true) == false);

    s16 l_sBoneID = smart_cast<IKinematics*>(Visual())->LL_BoneID(l_tObjectAction.m_caBoneName);
    if (is_Door(l_sBoneID))
    {
        switch (l_tObjectAction.m_tGoalType)
        {
        case MonsterSpace::eObjectActionActivate: {
            if (!DoorOpen(l_sBoneID))
                return ((l_tObjectAction.m_bCompleted = true) == false);
            break;
        }
        case MonsterSpace::eObjectActionDeactivate: {
            if (!DoorClose(l_sBoneID))
                return ((l_tObjectAction.m_bCompleted = true) == false);
            break;
        }
        case MonsterSpace::eObjectActionUse: {
            if (!DoorSwitch(l_sBoneID))
                return ((l_tObjectAction.m_bCompleted = true) == false);
            break;
        }
        default: return ((l_tObjectAction.m_bCompleted = true) == false);
        }
        return (false);
    }
    SCarLight* light = nullptr;
    if (m_lights.findLight(l_sBoneID, light))
    {
        switch (l_tObjectAction.m_tGoalType)
        {
        case MonsterSpace::eObjectActionActivate: {
            light->TurnOn();
            return ((l_tObjectAction.m_bCompleted = true) == false);
        }
        case MonsterSpace::eObjectActionDeactivate: {
            light->TurnOff();
            return ((l_tObjectAction.m_bCompleted = true) == false);
        }
        case MonsterSpace::eObjectActionUse: {
            light->Switch();
            return ((l_tObjectAction.m_bCompleted = true) == false);
        }
        default: return ((l_tObjectAction.m_bCompleted = true) == false);
        }
    }

    return (false);
}

void CCar::vfProcessInputKey(int iCommand, bool bPressed)
{
    if (bPressed)
        OnKeyboardPress(iCommand);
    else
        OnKeyboardRelease(iCommand);
}

void CCar::OnKeyboardPress(int cmd)
{
    if (Remote())
        return;

    switch (cmd)
    {
    // one third person view, the chase one that turns with the car (no free camera, as for the actor)
    case kCAM_1: OnCameraChange(ectFirst); break;

    case kCAM_2: OnCameraChange(ectChase); break;

    // manual gearbox (the model's auto_transmission = false or g_car_manual_gearbox): Shift up, Ctrl down
    case kACCEL:
        if (!AutoTransmission())
            TransmissionUp();
        break;

    case kCROUCH:
        if (!AutoTransmission())
            TransmissionDown();
        break;

    case kFWD: PressForward(); break;

    case kBACK: PressBack(); break;

    case kR_STRAFE:
        PressRight();
        if (OwnerActor())
            OwnerActor()->steer_Vehicle(1);
        break;

    case kL_STRAFE:
        PressLeft();
        if (OwnerActor())
            OwnerActor()->steer_Vehicle(-1);
        break;

    case kJUMP: PressBreaks(); break;

    case kENGINE: SwitchEngine(); break;

    case kDETECTOR: // sounds while held
        if (HasPower())
            m_car_sound->HornStart();
        break;

    case kWPN_FUNC: // the turret's next weapon (wpn_section_1 ...): e.g. the coaxial machine gun
        if (HasWeapon() && m_car_weapon->IsActive())
            m_car_weapon->SwitchChannel();
        break;

    case kWPN_1: // the turret is independent of the engine: fire from a standing car too
        if (HasWeapon())
            SwitchWeapon(!m_car_weapon->IsActive());
        break;

    case kTORCH: SwitchLights(); break;

    case kUSE: break;

    case kWPN_FIRE:
        if (HasWeapon())
            m_car_weapon->Action(CCarWeapon::eWpnFire, 1);
        break;
    };
}

void CCar::OnKeyboardRelease(int cmd)
{
    if (Remote())
        return;
    switch (cmd)
    {
    case kACCEL: break;
    case kFWD: ReleaseForward(); break;
    case kBACK: ReleaseBack(); break;
    case kL_STRAFE:
        ReleaseLeft();
        if (OwnerActor())
            OwnerActor()->steer_Vehicle(0);
        break;
    case kR_STRAFE:
        ReleaseRight();
        if (OwnerActor())
            OwnerActor()->steer_Vehicle(0);
        break;
    case kJUMP: ReleaseBreaks(); break;
    case kDETECTOR: m_car_sound->HornStop(); break;
    case kWPN_FIRE: // the turret fired without a stop after the first press until the actor left the car
        if (HasWeapon())
            m_car_weapon->Action(CCarWeapon::eWpnFire, 0);
        break;
    };
}

void CCar::OnKeyboardHold(int cmd)
{
    if (Remote())
        return;

    switch (cmd)
    {
    case kCAM_ZOOM_IN:
    case kCAM_ZOOM_OUT:
    case kUP:
    case kDOWN:
    case kLEFT:
    case kRIGHT:
        active_camera->Move(cmd);
        break;
        /*
            case kFWD:
                if (ectFree==active_camera->tag)	active_camera->Move(kUP);
                else								m_vCamDeltaHP.y += active_camera->rot_speed.y*Device.fTimeDelta;
                break;
            case kBACK:
                if (ectFree==active_camera->tag)	active_camera->Move(kDOWN);
                else								m_vCamDeltaHP.y -= active_camera->rot_speed.y*Device.fTimeDelta;
                break;
            case kL_STRAFE:
                if (ectFree==active_camera->tag)	active_camera->Move(kLEFT);
                else								m_vCamDeltaHP.x -= active_camera->rot_speed.x*Device.fTimeDelta;
                break;
            case kR_STRAFE:
                if (ectFree==active_camera->tag)	active_camera->Move(kRIGHT);
                else								m_vCamDeltaHP.x += active_camera->rot_speed.x*Device.fTimeDelta;
                break;
        */
    }
    //	clamp(m_vCamDeltaHP.x, -PI_DIV_2,	PI_DIV_2);
    //	clamp(m_vCamDeltaHP.y, active_camera->lim_pitch.x,	active_camera->lim_pitch.y);
}
void CCar::Action(u16 id, u32 flags)
{
    if (m_car_weapon)
        m_car_weapon->Action(id, flags);
}
void CCar::SetParam(int id, Fvector2 val)
{
    if (m_car_weapon)
        m_car_weapon->SetParam(id, val);
}
void CCar::SetParam(int id, Fvector val)
{
    if (m_car_weapon)
        m_car_weapon->SetParam(id, val);
}
bool CCar::WpnCanHit()
{
    if (m_car_weapon)
        return m_car_weapon->AllowFire();
    return false;
}

float CCar::FireDirDiff()
{
    if (m_car_weapon)
        return m_car_weapon->FireDirDiff();
    return 0.0f;
}
#include "script_game_object.h"
#include "car_memory.h"
#include "visual_memory_manager.h"

bool CCar::isObjectVisible(CScriptGameObject* O_)
{
    // before the memory branch, which dereferenced it first
    if (!O_)
    {
        Msg("Attempt to call CCar::isObjectVisible method wihth passed nullptr parameter");
        return false;
    }
    if (m_memory)
    {
        return m_memory->visual().visible_now(&O_->object());
    }
    else
    {
        CObject* O = &O_->object();
        Fvector dir_to_object;
        Fvector to_point;
        O->Center(to_point);

        Fvector from_point;
        Center(from_point);

        if (HasWeapon())
        {
            from_point.y = XFORM().c.y + m_car_weapon->_height();
        }

        dir_to_object.sub(to_point, from_point).normalize_safe();
        float ray_length = from_point.distance_to(to_point);

        BOOL res = Level().ObjectSpace.RayTest(from_point, dir_to_object, ray_length, collide::rqtStatic, nullptr, nullptr);
        return (0 == res);
    }
}

bool CCar::HasWeapon() { return (m_car_weapon != nullptr); }

Fvector CCar::CurrentVel()
{
    Fvector lin_vel;
    m_pPhysicsShell->get_LinearVel(lin_vel);

    return lin_vel;
}
