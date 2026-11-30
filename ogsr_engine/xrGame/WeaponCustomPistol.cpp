#include "StdAfx.h"

#include "Entity.h"
#include "WeaponCustomPistol.h"

CWeaponCustomPistol::CWeaponCustomPistol() : CWeaponMagazined(SOUND_TYPE_WEAPON_PISTOL) {}

void CWeaponCustomPistol::switch2_Fire()
{
    if (GetCurrentFireMode() == 1)
    {
        m_bFireSingleShot = true;
        bWorking = false;
        m_iShotNum = 0;
        m_bStopedAfterQueueFired = false;
    }
    else
    {
        inherited::switch2_Fire();
    }
}

void CWeaponCustomPistol::FireEnd()
{
    if (fShotTimeCounter <= 0 && GetCurrentFireMode() == 1)
        SetPending(FALSE);

    inherited::FireEnd();
}