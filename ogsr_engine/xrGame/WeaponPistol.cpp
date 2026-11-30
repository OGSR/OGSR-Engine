#include "StdAfx.h"
#include "WeaponPistol.h"
#include "ParticlesObject.h"
#include "Actor.h"

CWeaponPistol::CWeaponPistol()
{
    m_eSoundClose = ESoundTypes(SOUND_TYPE_WEAPON_RECHARGING);
    SetPending(FALSE);
}

void CWeaponPistol::Load(LPCSTR section)
{
    inherited::Load(section);
    if (pSettings->line_exist(section, "snd_close"))
        m_sounds.LoadSound(section, "snd_close", "sndClose", m_eSoundClose);
}

void CWeaponPistol::PlayAnimHide()
{
    if (GetState() != eHiding)
        return;

    if (iAmmoElapsed == 0 && m_sounds.FindSoundItem("sndClose", false))
        PlaySound("sndClose", get_LastFP());

    inherited::PlayAnimHide();
}

void CWeaponPistol::PlayAnimShoot()
{
    if (GetState() != eFire)
        return;

    if ((iAmmoElapsed == 1) && AnimationExist("anm_shot_l"))
        PlayHUDMotion({"anm_shot_l"}, false, GetState());
    else
        inherited::PlayAnimShoot();
}

void CWeaponPistol::UpdateSounds()
{
    inherited::UpdateSounds();
    if (m_sounds.FindSoundItem("sndClose", false))
        m_sounds.SetPosition("sndClose", get_LastFP());
}