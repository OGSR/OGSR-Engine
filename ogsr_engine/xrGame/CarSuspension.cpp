#include "stdafx.h"
#include "Car.h"
#include "../Include/xrRender/Kinematics.h"

// visual suspension bones, after CCar::cb_Suspension / BindSuspension

void CCar::LoadSuspensionBones(IKinematics& K, CInifile& ini)
{
    m_suspension_bones.clear();
    for (u16 bone = 0; bone < K.LL_BoneCount(); ++bone)
    {
        LPCSTR const name = K.LL_BoneName(bone);
        if (!ini.section_exist(name) || !ini.line_exist(name, "suspension"))
            continue;
        const auto physics = bone_map.find(bone);
        if (physics != bone_map.end() && physics->second.element)
        {
            Msg("! car [%s]: suspension bone [%s] has a physics element, skipped, visual [%s]", cName().c_str(), name, cNameVisual().c_str());
            continue;
        }
        SSuspensionBone& s = m_suspension_bones.emplace_back();
        s.car = this;
        s.bone = bone;
        if (ini.line_exist(name, "first_wheel"))
            s.first_wheel = K.LL_BoneID(ini.r_string(name, "first_wheel"));
        if (ini.line_exist(name, "second_wheel"))
            s.second_wheel = K.LL_BoneID(ini.r_string(name, "second_wheel"));
        s.steer = READ_IF_EXISTS((&ini), r_bool, name, "steer", true);
        s.move = READ_IF_EXISTS((&ini), r_bool, name, "move", true);
        s.offset = READ_IF_EXISTS((&ini), r_float, name, "suspension_offset", 0.f);
        s.steer_factor = READ_IF_EXISTS((&ini), r_float, name, "steer_factor", 1.f);
        if (s.first_wheel == BI_NONE)
        {
            Msg("! car [%s]: suspension bone [%s] has no first_wheel bone in the visual [%s]", cName().c_str(), name, cNameVisual().c_str());
            m_suspension_bones.pop_back();
            continue;
        }
        const auto w = m_wheels_map.find(s.first_wheel);
        if (w != m_wheels_map.end())
            s.wheel = &w->second;
    }
    // the vector is complete: the callbacks may point into it now
    UpdateSuspensionBones(K);
}

void CCar::UpdateSuspensionBones(IKinematics& K)
{
    for (SSuspensionBone& s : m_suspension_bones)
    {
        CBoneInstance& instance = K.LL_GetBoneInstance(s.bone);
        if (instance.callback() == cb_Suspension && instance.callback_param() == &s)
            continue;
        s.prev_callback = instance.callback();
        s.prev_param = instance.callback_param();
        s.prev_type = instance.callback_type();
        s.prev_overwrite = instance.callback_overwrite();
        instance.set_callback(bctCustom, cb_Suspension, &s);
    }
}

void CCar::ClearSuspensionBones(IKinematics* K)
{
    if (K)
    {
        for (SSuspensionBone& s : m_suspension_bones)
        {
            CBoneInstance& instance = K->LL_GetBoneInstance(s.bone);
            if (instance.callback() == cb_Suspension && instance.callback_param() == &s)
                instance.set_callback(s.prev_type, s.prev_callback, s.prev_param, s.prev_overwrite);
        }
    }
    m_suspension_bones.clear();
}

// runs where the kinematics calculates the bones: mTransform is bone -> model, the wheel bones' transforms are in the model's space too
// (a wheel calculated after this bone gives the previous frame's)
void CCar::cb_Suspension(CBoneInstance* B)
{
    const SSuspensionBone* s = static_cast<const SSuspensionBone*>(B->callback_param());
    IKinematics* K = smart_cast<IKinematics*>(s->car->Visual());
    if (!K)
        return;
    const float radius = s->car->Radius();
    const Fmatrix first = K->LL_GetTransform(s->first_wheel);
    if (_abs(first.c.y) > radius)
        return;

    if (s->second_wheel != BI_NONE) // dependent: an axle between two wheels
    {
        const Fmatrix second = K->LL_GetTransform(s->second_wheel);
        if (_abs(second.c.y) > radius)
            return;
        if (s->steer)
        {
            Fvector dir = Fvector().sub(second.c, first.c);
            if (dir.square_magnitude() < EPS_L)
                return;
            dir.normalize();
            // the whole frame turns (only i set made the matrix sheared, the skinned axle stretched); the axes keep their scale
            const float i_scale = B->mTransform.i.magnitude();
            const float j_scale = B->mTransform.j.magnitude();
            const float k_scale = B->mTransform.k.magnitude();
            Fvector up = B->mTransform.j;
            up.mad(dir, -dir.dotproduct(up));
            if (up.square_magnitude() < EPS_L)
            {
                up = B->mTransform.k;
                up.mad(dir, -dir.dotproduct(up));
            }
            if (up.square_magnitude() < EPS_L)
                return;
            up.normalize();
            Fvector forward;
            forward.crossproduct(dir, up);
            forward.normalize();
            B->mTransform.i.set(dir).mul(i_scale);
            B->mTransform.j.set(up).mul(j_scale);
            B->mTransform.k.set(forward).mul(k_scale);
        }
        if (s->move)
            B->mTransform.c.y = 0.5f * (first.c.y + second.c.y) + s->offset;
    }
    else // independent: follows one wheel
    {
        if (s->steer && s->wheel)
        {
            Fmatrix m;
            m.rotateZ(s->wheel->steer_angle * s->steer_factor);
            B->mTransform.mulB_43(m);
        }
        if (s->move)
            B->mTransform.c.y = first.c.y + s->offset;
    }
}
