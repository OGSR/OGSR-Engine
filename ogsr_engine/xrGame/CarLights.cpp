#include "stdafx.h"
#include "CarLights.h"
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

SCarLight::SCarLight()
{
    light_render = nullptr;
    bone_id = BI_NONE;
    m_holder = nullptr;
}

SCarLight::~SCarLight()
{
    light_render.destroy();
    bone_id = BI_NONE;
}

void SCarLight::Init(CCarLights* holder) { m_holder = holder; }

void SCarLight::ParseDefinitions(LPCSTR section)
{
    // set bone id
    IKinematics* K = smart_cast<IKinematics*>(m_holder->PCar()->Visual());
    CInifile* ini = K->LL_UserData();

    light_render = ::Render->light_create();

    // light_render->set_type(IRender_Light::SPOT);
    const auto type = static_cast<IRender_Light::LT>(READ_IF_EXISTS(ini, r_u8, section, "type", IRender_Light::SPOT));
    light_render->set_type(type);
    // a small point light sits inside the lamp (stop / reverse lights, the glow of the headlight glass): with shadows the lamp's own
    // housing hid all of it. Spots (the headlights' beams) keep them
    light_render->set_shadow(READ_IF_EXISTS(ini, r_bool, section, "shadow", type == IRender_Light::SPOT));
    // offset from the bone in its space (the car pack sets it, the engine used the bone's origin)
    m_offset = READ_IF_EXISTS(ini, r_fvector3, section, "position", Fvector().set(0.f, 0.f, 0.f));
    light_render->set_moveable(true);

    Fcolor clr;
    clr.set(READ_IF_EXISTS(ini, r_fcolor, section, "color", Fcolor({0.f, 0.f, 0.f, 0.f})));

    light_render->set_range(READ_IF_EXISTS(ini, r_float, section, "range", 25.0f));
    light_render->set_color(clr);
    light_render->set_cone(deg2rad(READ_IF_EXISTS(ini, r_float, section, "cone_angle", 80.0f)));
    light_render->set_texture(READ_IF_EXISTS(ini, r_string, section, "spot_texture", nullptr));

    light_render->set_volumetric(READ_IF_EXISTS(ini, r_bool, section, "volumetric", false));
    light_render->set_volumetric_intensity(0.2f);
    light_render->set_volumetric_distance(1.0);

    if (ini->line_exist(section, "flare"))
        light_render->set_flare(true);

    light_render->set_active(false);

    LPCSTR bone = ini->r_string(section, "bone");
    bone_id = K->LL_BoneID(bone);
    ASSERT_FMT(bone_id != BI_NONE, "car light [%s]: no bone [%s] in the visual [%s]", section, bone, m_holder->PCar()->cNameVisual().c_str());
    K->LL_SetBoneVisible(bone_id, false, true);
    K->CalculateBones_Invalidate();
    K->CalculateBones();
}

void SCarLight::Switch()
{
    VERIFY(!physics_world()->Processing());
    if (isOn())
        TurnOff();
    else
        TurnOn();
}
void SCarLight::TurnOn()
{
    VERIFY(!physics_world()->Processing());
    if (isOn())
        return;
    IKinematics* K = smart_cast<IKinematics*>(m_holder->PCar()->Visual());
    K->LL_SetBoneVisible(bone_id, TRUE, TRUE);
    K->CalculateBones_Invalidate();
    K->CalculateBones();
    light_render->set_active(true);
    Update();
}
void SCarLight::TurnOff()
{
    VERIFY(!physics_world()->Processing());
    if (!isOn())
        return;
    light_render->set_active(false);
    smart_cast<IKinematics*>(m_holder->PCar()->Visual())->LL_SetBoneVisible(bone_id, FALSE, TRUE);
}

bool SCarLight::isOn()
{
    VERIFY(!physics_world()->Processing());
    return light_render->get_active();
}

void SCarLight::Update()
{
    VERIFY(!physics_world()->Processing());
    if (!isOn())
        return;
    CCar* pcar = m_holder->PCar();
    CBoneInstance& BI = smart_cast<IKinematics*>(pcar->Visual())->LL_GetBoneInstance(bone_id);
    Fmatrix M;
    M.mul(pcar->XFORM(), BI.mTransform);
    light_render->set_rotation(M.k, M.i);
    Fvector pos;
    M.transform_tiny(pos, m_offset);
    light_render->set_position(pos);
}

CCarLights::CCarLights()
{
    m_pcar = nullptr;
    m_is_on = false;
}

void CCarLights::Init(CCar* pcar)
{
    m_pcar = pcar;
    Clear(); // a second net_Spawn of the same car kept the old lights (and their render lights) alive
}

void CCarLights::Clear()
{
    for (LIGHTS_STORAGE* lights : {&m_lights, &m_stopLights, &m_reverseLights, &m_indoorLights})
    {
        for (SCarLight*& l : *lights)
            xr_delete(l);
        lights->clear();
    }
    m_is_on = false;
    m_indoor_on = false;
}

void CCarLights::ParseLights(LPCSTR key, LIGHTS_STORAGE& lights)
{
    CInifile* ini = smart_cast<IKinematics*>(m_pcar->Visual())->LL_UserData();
    if (!ini->section_exist("lights") || !ini->line_exist("lights", key))
        return;
    LPCSTR S = ini->r_string("lights", key);
    string64 S1;
    int count = _GetItemCount(S);
    for (int i = 0; i < count; ++i)
    {
        _GetItem(S, i, S1);
        lights.push_back(xr_new<SCarLight>());
        lights.back()->Init(this);
        lights.back()->ParseDefinitions(S1);
    }
}

void CCarLights::ParseDefinitions()
{
    ParseLights("headlights", m_lights);
    ParseLights("stoplights", m_stopLights);
    ParseLights("reverselights", m_reverseLights);
    ParseLights("indoorlights", m_indoorLights);
}

void CCarLights::Update()
{
    VERIFY(!physics_world()->Processing());
    for (LIGHTS_STORAGE* lights : {&m_lights, &m_stopLights, &m_reverseLights, &m_indoorLights})
        for (SCarLight* l : *lights)
            l->Update();
}

void CCarLights::SwitchHeadLights()
{
    VERIFY(!physics_world()->Processing());
    LIGHTS_I i = m_lights.begin(), e = m_lights.end();
    for (; i != e; ++i)
        (*i)->Switch();

    if (m_is_on)
        m_is_on = false;
    else
        m_is_on = true;
}

bool CCarLights::IsOn() { return m_is_on; }

void CCarLights::TurnOnHeadLights()
{
    VERIFY(!physics_world()->Processing());
    LIGHTS_I i = m_lights.begin(), e = m_lights.end();
    for (; i != e; ++i)
        (*i)->TurnOn();
    m_is_on = true;
}
void CCarLights::TurnOffHeadLights()
{
    VERIFY(!physics_world()->Processing());
    LIGHTS_I i = m_lights.begin(), e = m_lights.end();
    for (; i != e; ++i)
        (*i)->TurnOff();
    m_is_on = false;
}

bool CCarLights::IsLight(u16 bone_id)
{
    SCarLight* light = nullptr;
    return findLight(bone_id, light);
}
bool CCarLights::findLight(u16 bone_id, SCarLight*& light)
{
    SCarLight find_light;
    find_light.bone_id = bone_id;

    auto e = m_lights.end();
    auto i = std::find_if(m_lights.begin(), e, SFindLightPredicate(&find_light));
    if (i != e)
    {
        light = *i;
        return true;
    }
    else
        return false;
}
void CCarLights::TurnOnStopLights()
{
    VERIFY(!physics_world()->Processing());
    for (SCarLight* l : m_stopLights)
        l->TurnOn();
}

void CCarLights::TurnOffStopLights()
{
    VERIFY(!physics_world()->Processing());
    for (SCarLight* l : m_stopLights)
        l->TurnOff();
}

void CCarLights::TurnOnReverseLights()
{
    VERIFY(!physics_world()->Processing());
    for (SCarLight* l : m_reverseLights)
        l->TurnOn();
}

void CCarLights::TurnOffReverseLights()
{
    VERIFY(!physics_world()->Processing());
    for (SCarLight* l : m_reverseLights)
        l->TurnOff();
}

void CCarLights::SwitchIndoorLights(bool on)
{
    VERIFY(!physics_world()->Processing());
    if (m_indoor_on == on)
        return;
    m_indoor_on = on;
    for (SCarLight* l : m_indoorLights)
        on ? l->TurnOn() : l->TurnOff();
}

// spawn: every light off and its bone hidden, whatever the switches think (a car spawned from the console showed all its lamp bones)
void CCarLights::ResetOff()
{
    IKinematics* K = smart_cast<IKinematics*>(m_pcar->Visual());
    for (LIGHTS_STORAGE* lights : {&m_lights, &m_stopLights, &m_reverseLights, &m_indoorLights})
        for (SCarLight* l : *lights)
        {
            l->light_render->set_active(false);
            K->LL_SetBoneVisible(l->bone_id, FALSE, TRUE);
        }
    K->CalculateBones_Invalidate();
    K->CalculateBones();
    m_is_on = false;
    m_indoor_on = false;
}

CCarLights::~CCarLights() { Clear(); }