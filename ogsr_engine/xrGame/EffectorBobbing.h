#pragma once

#include "CameraEffector.h"
#include "../xr_3da/CameraManager.h"

class CEffectorBobbing : public CEffectorCam
{
    float fTime;
    Fvector vAngleAmplitude;
    float fYAmplitude;
    float fSpeed;

    u32 dwMState;
    float fReminderFactor;
    bool is_limping;
    bool m_bZoomMode;

    float m_fAmplitudeRun;
    float m_fAmplitudeWalk;
    float m_fAmplitudeLimp;

    float m_fSpeedRun;
    float m_fSpeedWalk;
    float m_fSpeedLimp;

public:
    CEffectorBobbing();
    virtual ~CEffectorBobbing();
    virtual BOOL ProcessCam(SCamEffectorInfo& info);
    virtual bool AbsolutePositioning() override { return true; }
    void SetState(u32 st, bool limping, bool ZoomMode);
};

class CFPCamEffector : public CEffectorCam
{
public:
    Fvector m_Position;
    Fvector m_HPB;
    Fmatrix m_Camera;
    bool hudEnabled = false;
    unsigned int m_customSmoothing = 0;

    virtual void ema(Fvector& current, Fvector& target, unsigned int steps);
    CFPCamEffector();
    virtual BOOL ProcessCam(SCamEffectorInfo& info);
};