#include "stdafx.h"
#ifdef DEBUG
#include "PHDebug.h"
#endif
#include "alife_space.h"
#include "Hit.h"
#include "PHDestroyable.h"
#include "Car.h"
#include "../Include/xrRender/Kinematics.h"
// #include "PHWorld.h"
// extern CPHWorld*	ph_world;
#include "../xrPhysics/IPHWorld.h"
CCar::SCarSound::SCarSound(CCar* car)
{
    volume = 1.f;
    pcar = car;
    relative_pos.set(0.f, 0.5f, -1.f);
}

CCar::SCarSound::~SCarSound() {}
void CCar::SCarSound::Init()
{
    CInifile* ini = smart_cast<IKinematics*>(pcar->Visual())->LL_UserData();
    if (ini->section_exist("car_sound") && ini->line_exist("car_sound", "snd_volume"))
    {
        volume = ini->r_float("car_sound", "snd_volume");

        snd_engine.create(ini->r_string("car_sound", "snd_name"), st_Effect, sg_SourceType); //
        snd_engine_start.create(READ_IF_EXISTS(ini, r_string, "car_sound", "engine_start", "car\\test_car_start"), st_Effect, sg_SourceType);
        snd_engine_stop.create(READ_IF_EXISTS(ini, r_string, "car_sound", "engine_stop", "car\\test_car_stop"), st_Effect, sg_SourceType);
        float fengine_start_delay = READ_IF_EXISTS(ini, r_float, "car_sound", "engine_sound_start_dellay", 0.25f);
        engine_start_delay = iFloor((snd_engine_start._handle() ? iFloor(snd_engine_start.get_length_sec() * 1000.0f) : 1.f) * fengine_start_delay);
        if (ini->line_exist("car_sound", "relative_pos"))
        {
            relative_pos.set(ini->r_fvector3("car_sound", "relative_pos"));
        }
        if (ini->line_exist("car_sound", "transmission_switch"))
        {
            snd_transmission.create(ini->r_string("car_sound", "transmission_switch"), st_Effect, sg_SourceType);
        }
        LPCSTR fail_snd = READ_IF_EXISTS(ini, r_string, "car_sound", "engine_start_fail", READ_IF_EXISTS(pSettings, r_string, "car_parts", "start_fail_sound", nullptr));
        if (fail_snd && xr_strlen(fail_snd))
            snd_engine_start_fail.create(fail_snd, st_Effect, sg_SourceType);
        if (ini->line_exist("car_sound", "horn_sound"))
            snd_horn.create(ini->r_string("car_sound", "horn_sound"), st_Effect, sg_SourceType);
    }
    else
    {
        Msg("! Car doesn't contain sound params");
    }
    eCarSound = sndOff;
}
void CCar::SCarSound::SetSoundPosition(ref_sound& snd)
{
    VERIFY(!physics_world()->Processing());
    if (snd._feedback())
    {
        Fvector pos;
        pcar->XFORM().transform_tiny(pos, relative_pos);
        snd.set_position(pos);
    }
}
void CCar::SCarSound::UpdateStarting()
{
    VERIFY(!physics_world()->Processing());
    SetSoundPosition(snd_engine_start);

    if (snd_engine._feedback())
    {
        UpdateDrive();
    }
    else
    {
        if (time_state_start + engine_start_delay < Device.dwTimeGlobal)
        {
            snd_engine.play(pcar, sm_Looped);
            UpdateDrive();
        }
    }

    if (!snd_engine_start._feedback())
        Drive();
}
void CCar::SCarSound::UpdateStoping()
{
    VERIFY(!physics_world()->Processing());
    SetSoundPosition(snd_engine_stop);
    if (!snd_engine_stop._feedback())
        SwitchOff();
}
void CCar::SCarSound::UpdateStalling()
{
    SetSoundPosition(snd_engine_stop);
    if (!snd_engine_stop._feedback())
        SwitchOff();
}
void CCar::SCarSound::UpdateDrive()
{
    VERIFY(!physics_world()->Processing());
    float scale = fis_zero(pcar->m_torque_rpm) ? 0.5f : 0.5f + 0.5f * pcar->m_current_rpm / pcar->m_torque_rpm;
    clamp(scale, 0.5f, 1.25f);
    snd_engine.set_frequency(scale);
    SetSoundPosition(snd_engine);
}
void CCar::SCarSound::SwitchState(ESoundState new_state)
{
    eCarSound = new_state;
    time_state_start = Device.dwTimeGlobal;
}
void CCar::SCarSound::Update()
{
    VERIFY(!physics_world()->Processing());
    SetSoundPosition(snd_horn); // also with the engine off
    if (eCarSound == sndOff)
        return;

    switch (eCarSound)
    {
    case sndStarting: UpdateStarting(); break;
    case sndDrive: UpdateDrive(); break;
    case sndStalling: UpdateStalling(); break;
    case sndStoping: UpdateStalling(); break;
    }
}

void CCar::SCarSound::SwitchOn() { pcar->processing_activate(); }
void CCar::SCarSound::Destroy()
{
    // SwitchOff undoes the processing_activate of SwitchOn, which ran only if the sound is not off
    if (eCarSound != sndOff)
        SwitchOff();
    snd_engine.destroy();
    snd_transmission.destroy();
    snd_engine_start_fail.destroy();
    snd_horn.destroy();
    snd_engine_stop.destroy();
    snd_engine_start.destroy();
}

void CCar::SCarSound::SwitchOff()
{
    eCarSound = sndOff;
    pcar->processing_deactivate();
}

void CCar::SCarSound::Start()
{
    VERIFY(!physics_world()->Processing());
    if (eCarSound == sndOff)
        SwitchOn();
    SwitchState(sndStarting);
    snd_engine_start.play(pcar);
    SetSoundPosition(snd_engine_start);
}

void CCar::SCarSound::Stall()
{
    VERIFY(!physics_world()->Processing());
    if (eCarSound == sndOff)
        return;
    SwitchState(sndStalling);
    snd_engine.stop_deffered();
    snd_engine_stop.play(pcar);
    SetSoundPosition(snd_engine_stop);
}

void CCar::SCarSound::Stop()
{
    VERIFY(!physics_world()->Processing());
    if (eCarSound == sndOff)
        return;
    SwitchState(sndStoping);
    snd_engine.stop_deffered();
    snd_engine_stop.play(pcar);
    SetSoundPosition(snd_engine_stop);
}

void CCar::SCarSound::Drive()
{
    VERIFY(!physics_world()->Processing());
    if (eCarSound == sndOff)
        SwitchOn();
    SwitchState(sndDrive);
    if (!snd_engine._feedback())
        snd_engine.play(pcar, sm_Looped);
    SetSoundPosition(snd_engine);
}
void CCar::SCarSound::TransmissionSwitch()
{
    VERIFY(!physics_world()->Processing());
    if (snd_transmission._handle() && eCarSound != sndOff)
    {
        snd_transmission.play(pcar);
        SetSoundPosition(snd_transmission);
    }
}
void CCar::SCarSound::StartFail()
{
    VERIFY(!physics_world()->Processing());
    if (eCarSound != sndOff)
        return;
    ref_sound& snd = snd_engine_start_fail._handle() ? snd_engine_start_fail : snd_engine_stop;
    if (snd._feedback())
        return;
    snd.play(pcar);
    SetSoundPosition(snd);
}

// [car_sound] horn_sound: looped while the horn key is held
void CCar::SCarSound::HornStart()
{
    if (!snd_horn._handle() || snd_horn._feedback())
        return;
    snd_horn.play(pcar, sm_Looped);
    SetSoundPosition(snd_horn);
}

void CCar::SCarSound::HornStop()
{
    if (snd_horn._feedback())
        snd_horn.stop();
}
