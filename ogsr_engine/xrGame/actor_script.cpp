////////////////////////////////////////////////////////////////////////////
//	Module 		: actor_script.cpp
//	Created 	: 17.01.2008
//  Modified 	: 17.01.2008
//	Author		: Dmitriy Iassenev
//	Description : actor script export
////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "Actor.h"
#include "level_changer.h"

using namespace luabind;

bool isGodMode() { return psActorFlags.test(AF_GODMODE); }


void CActor::script_register(lua_State* L)
{
    module(L)[
        class_<CActor, CGameObject>("CActor")
            .def(constructor<>())
            .def("get_body_state", &CActor::MovingState)
            .def("is_actor_normal", &CActor::is_actor_normal)
            .def("is_actor_crouch", &CActor::is_actor_crouch)
            .def("is_actor_creep", &CActor::is_actor_creep)
            .def("is_actor_climb", &CActor::is_actor_climb)
            .def("is_actor_walking", &CActor::is_actor_walking)
            .def("is_actor_running", &CActor::is_actor_running)
            .def("is_actor_sprinting", &CActor::is_actor_sprinting)
            .def("is_actor_crouching", &CActor::is_actor_crouching)
            .def("is_actor_creeping", &CActor::is_actor_creeping)
            .def("is_actor_climbing", &CActor::is_actor_climbing)
            .def("is_actor_moving", &CActor::is_actor_moving),
        class_<CLevelChanger, CGameObject>("CLevelChanger").def(constructor<>()),
        def("is_god_mode", isGodMode)
    ];
}
