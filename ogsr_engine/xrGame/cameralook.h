#pragma once

#include "../xr_3da/CameraBase.h"

class CCameraLook : public CCameraBase
{
    typedef CCameraBase inherited;

protected:
    Fvector2 lim_zoom;
    float dist, prev_d;

    // dist follows the wanted one smoothly, the wheel and the zoom keys change the wanted one
    float m_zoom_target{};
    float m_zoom_step{};
    float m_zoom_speed{};
    void UpdateZoom();

public:
    CCameraLook(CObject* p, u32 flags = 0);
    virtual ~CCameraLook();
    virtual void Load(LPCSTR section);
    virtual void Move(int cmd, float val = 0, float factor = 1.0f);
    void ZoomWheel(int direction);

    virtual void OnActivate(CCameraBase* old_cam);
    virtual void Update(Fvector& point, Fvector& noise_dangle);

    virtual float GetWorldYaw() { return -yaw; };
    virtual float GetWorldPitch() { return pitch; };

protected:
    void UpdateDistance(Fvector& point);
};

class CCameraLook2 : public CCameraLook
{
public:
    static Fvector m_cam_offset;

protected:
    CObject* m_locked_enemy;
    Fvector2 m_autoaim_inertion_yaw;
    Fvector2 m_autoaim_inertion_pitch;
    void UpdateAutoAim();

public:
    CCameraLook2(CObject* p, u32 flags = 0) : CCameraLook(p, flags) { m_locked_enemy = nullptr; };
    virtual ~CCameraLook2() {}
    virtual void OnActivate(CCameraBase* old_cam);
    virtual void Update(Fvector& point, Fvector& noise_dangle);
    virtual void Load(LPCSTR section);
};

class CCameraFixedLook : public CCameraLook
{
    typedef CCameraLook inherited;

public:
    CCameraFixedLook(CObject* p, u32 flags = 0) : CCameraLook(p, flags) {};
    virtual ~CCameraFixedLook() {};
    virtual void Load(LPCSTR section);
    virtual void Move(int cmd, float val = 0, float factor = 1.0f);
    virtual void OnActivate(CCameraBase* old_cam);
    virtual void Update(Fvector& point, Fvector& noise_dangle);
    virtual void Set(float Y, float P, float R);

private:
    Fquaternion m_final_dir;
    Fquaternion m_current_dir;
};
