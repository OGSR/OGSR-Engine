#pragma once
#include "WeaponCustomPistol.h"

class CWeaponPistol : public CWeaponCustomPistol
{
    typedef CWeaponCustomPistol inherited;

public:
    CWeaponPistol();
    virtual ~CWeaponPistol() = default;

    virtual void Load(LPCSTR section);

    // анимации
    virtual void PlayAnimHide();
    virtual void PlayAnimShoot();

    virtual void UpdateSounds();

protected:
    virtual bool AllowFireWhileWorking() { return true; }

    size_t GetWeaponTypeForCollision() const override { return Pistol; }

    ESoundTypes m_eSoundClose;
};