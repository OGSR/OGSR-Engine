#include "stdafx.h"

#include "Actor.h"
#include "../xr_3da/CameraBase.h"

#include "ActorEffector.h"
#include "holder_custom.h"
#ifdef DEBUG
#include "PHDebug.h"
#endif
#include "alife_space.h"
#include "Hit.h"
#include "PHDestroyable.h"
#include "Car.h"
#include "../Include/xrRender/Kinematics.h"
// #include "PHShellSplitter.h"

#include "actor_anim_defs.h"
#include "game_object_space.h"
#include "CharacterPhysicsSupport.h"
#include "Inventory.h"

void CActor::attach_Vehicle(CHolderCustom* vehicle)
{
    if (!vehicle)
        return;

    if (m_holder)
        return;

    CCar* car = smart_cast<CCar*>(vehicle);
    if (!car)
        return;

    if (!vehicle->attach_Actor(this))
        return;

    character_physics_support()->movement()->DestroyCharacter();
    mstate_wishful = 0;
    m_holder = vehicle;
    m_holderID = car->ID();

    SetVehiclePose();

    SetWeaponHideState(INV_STATE_CAR, true);

    CStepManager::on_animation_start(MotionID(), 0);
}

void CActor::detach_Vehicle()
{
    if (!m_holder)
        return;
    CCar* car = smart_cast<CCar*>(m_holder);
    if (!car)
        return;

    // CPHShellSplitterHolder*sh= car->PPhysicsShell()->SplitterHolder();
    // if(sh)
    //	sh->Deactivate();
    car->PPhysicsShell()->SplitterHolderDeactivate();

    // the character is created where the movement was last placed: after a load in the car that is the seat, and the capsule pushed out
    // of the body threw the car up
    character_physics_support()->movement()->SetPosition(m_holder->ExitPosition());
    if (!character_physics_support()->movement()->ActivateBoxDynamic(0))
    {
        // if(sh)sh->Activate();
        car->PPhysicsShell()->SplitterHolderActivate();
        return;
    }
    // if(sh)
    //	sh->Activate();
    car->PPhysicsShell()->SplitterHolderActivate();
    m_holder->detach_Actor(); //

    character_physics_support()->movement()->SetPosition(m_holder->ExitPosition());
    character_physics_support()->movement()->SetVelocity(m_holder->ExitVelocity());

    r_model_yaw = -m_holder->Camera()->yaw;
    r_torso.yaw = r_model_yaw;
    r_model_yaw_dest = r_model_yaw;
    m_holder = nullptr;
    SetCallbacks();
    IKinematicsAnimated* V = smart_cast<IKinematicsAnimated*>(Visual());
    R_ASSERT(V);
    V->PlayCycle(m_anims->m_normal.legs_idle);
    V->PlayCycle(m_anims->m_normal.m_torso_idle);
    m_holderID = u16(-1);

    //.	SetWeaponHideState(whs_CAR, FALSE);
    SetWeaponHideState(INV_STATE_CAR, false);
}

bool CActor::use_Vehicle(CHolderCustom* object)
{
    //	CHolderCustom* vehicle=smart_cast<CHolderCustom*>(object);
    CHolderCustom* vehicle = object;
    Fvector center;
    Center(center);
    if (m_holder)
    {
        if (!vehicle && m_holder->Use(Device.vCameraPosition, Device.vCameraDirection, center))
            detach_Vehicle();
        else
        {
            if (m_holder == vehicle)
                if (m_holder->Use(Device.vCameraPosition, Device.vCameraDirection, center))
                    detach_Vehicle();
        }
        return true;
    }
    else
    {
        if (vehicle)
        {
            if (vehicle->Use(Device.vCameraPosition, Device.vCameraDirection, center))
            {
                if (pCamBobbing)
                {
                    Cameras().RemoveCamEffector(eCEBobbing);
                    pCamBobbing = nullptr;
                }

                attach_Vehicle(vehicle);
            }
            return true;
        }
        return false;
    }
}

void CActor::on_requested_spawn(CObject* object)
{
    CCar* car = smart_cast<CCar*>(object);
    attach_Vehicle(car);
}
// the driver animation and the head callback on the current visual: on getting in, and again when the visual changes in the car (the
// outfit is put on after a load: the new visual stood in its bind pose, crumpled, until a steer key played a cycle)
void CActor::SetVehiclePose()
{
    CCar* car = smart_cast<CCar*>(m_holder);
    IKinematicsAnimated* V = smart_cast<IKinematicsAnimated*>(Visual());
    if (!car || !V)
        return;

    const SVehicleAnimCollection& anims = m_vehicle_anims->m_vehicles_type_collections[car->DriverAnimationType()];
    V->PlayCycle(anims.idles[0], FALSE);
    V->PlayCycle(anims.idles[1], FALSE);
    // the head part (the face, the jaw) has no driving cycle: getting in on foot left the walking head idle on, after a load nothing played
    // it and the jaw stood in the model's bind pose
    if (m_anims->m_normal.m_head_idle)
        V->PlayCycle(m_anims->m_normal.m_head_idle);

    ResetCallbacks();
    IKinematics* K = V->dcast_PKinematics();
    const u16 head_bone = K->LL_BoneID("bip01_head");
    if (head_bone != BI_NONE)
        K->LL_GetBoneInstance(head_bone).set_callback(bctPhysics, VehicleHeadCallback, this);
}

// the head subtree collapses in rendering only: the bones the model keeps hidden stay hidden (LL_SetBoneVisible recursively showed
// something stuck in the jaw)
void CActor::SetHeadHidden(bool hidden)
{
    if (hidden == m_head_hidden)
        return;
    IKinematics* K = smart_cast<IKinematics*>(Visual());
    if (!K)
        return;
    const u16 head = K->LL_BoneID("bip01_head");
    if (head == BI_NONE)
        return;
    m_head_hidden = hidden;

    // render only: hiding the bones (LL_SetBoneVisible) zeroes their transforms, which breaks the items attached
    // to the head (the torch) and stays in the pooled visual after a load
    for (u16 id = 0; id < K->LL_BoneCount(); ++id)
    {
        u16 b = id;
        while (b != BI_NONE && b != head)
            b = K->LL_GetData(b).GetParentID();
        if (b == head)
            K->LL_SetBoneRenderHidden(id, hidden);
    }
    K->CalculateBones_Invalidate();
}
