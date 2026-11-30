#pragma once

#include "..\xr_3da\render.h"

class CCarLights;
class CCar;

struct SCarLight
{
    ref_light light_render;
    //ref_glow glow_render;
    u16 bone_id;
    Fvector m_offset{}; // section key position: in the bone's space
    CCarLights* m_holder;
    SCarLight();
    ~SCarLight();
    void Switch();
    void TurnOn();
    void TurnOff();
    bool isOn();
    void Init(CCarLights* holder);
    void Update();
    void ParseDefinitions(LPCSTR section);
};

using LIGHTS_STORAGE = xr_vector<SCarLight*>;
using LIGHTS_I = LIGHTS_STORAGE::iterator;

class CCarLights
{
public:
    void ParseDefinitions();
    void Init(CCar* pcar);
    // deletes the lights (their render lights with them)
    void Clear();
    void Update();
    CCar* PCar() { return m_pcar; }
    void SwitchHeadLights();
    void TurnOnHeadLights();
    void TurnOffHeadLights();
    bool IsLight(u16 bone_id);
    bool findLight(u16 bone_id, SCarLight*& light);
    bool IsOn();
    // [lights] stoplights / reverselights: switched by the drive code (CCar::SwitchStopLights / SwitchReverseLights)
    void TurnOnStopLights();
    void TurnOffStopLights();
    void TurnOnReverseLights();
    void TurnOffReverseLights();
    // [lights] indoorlights: on while one of indoorlightdoors is open (CCar::UpdateIndoorLights)
    void SwitchIndoorLights(bool on);
    void ResetOff();
    CCarLights();
    ~CCarLights();

protected:
    struct SFindLightPredicate
    {
        const SCarLight* m_light;

        SFindLightPredicate(const SCarLight* light) : m_light(light) {}

        bool operator()(const SCarLight* light) const { return light->bone_id == m_light->bone_id; }
    };
    void ParseLights(LPCSTR key, LIGHTS_STORAGE& lights);

    LIGHTS_STORAGE m_lights; // headlights
    LIGHTS_STORAGE m_stopLights;
    LIGHTS_STORAGE m_reverseLights;
    LIGHTS_STORAGE m_indoorLights;
    bool m_indoor_on{};
    CCar* m_pcar;
    bool m_is_on;
    /*
        Ivector2		m_head_near_lights						;
        Ivector2		m_head_far_lights						;
        Ivector2		m_left_turns							;
        Ivector2		m_stops									;
        Ivector2		m_gabarites								;
        Ivector2		m_door_gabarites						;
    */
private:
};
