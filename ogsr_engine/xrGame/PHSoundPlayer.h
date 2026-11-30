#pragma once
#include "../xr_3da/GameMtlLib.h"

class CPhysicsShellHolder;

class CPHSoundPlayer
{
    ref_sound m_sound;
    CPhysicsShellHolder* m_object;

public:
    // volume: set on the started sound (collide_snd_vol of a local prop), else the sound's own
    void Play(SGameMtlPair* mtl_pair, const Fvector& pos, const float* volume = nullptr);
    CPHSoundPlayer(CPhysicsShellHolder* m_object);
    virtual ~CPHSoundPlayer();

private:
};