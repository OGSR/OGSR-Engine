#pragma once

#include "script_export_space.h"
#include "script_game_object.h"
#include "../xrCDB/xr_collide_defs.h"

struct SGameMtl;

class script_rq_result
{
    float range;
    CScriptGameObject* object;
    int element;
    bool result;
    SGameMtl* mtl;

public:
    script_rq_result()
    {
        object = nullptr;
        range = 0.f;
        element = -1;
        result = false;
        mtl = nullptr;
    }

    void set_result(collide::rq_result _res);

    DECLARE_SCRIPT_REGISTER_FUNCTION
};

add_to_type_list(script_rq_result)
#undef script_type_list
#define script_type_list save_type_list(script_rq_result)