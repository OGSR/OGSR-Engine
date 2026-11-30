#pragma once

#include "WeaponShotgun.h"
#include "script_export_space.h"

class CWeaponBM16 : public CWeaponShotgun
{
    typedef CWeaponShotgun inherited;

public:
    virtual ~CWeaponBM16() = default;

protected:
    virtual bool GetSuffixMagSize() override { return true; };

    size_t GetWeaponTypeForCollision() const override { return BM_16; }

    DECLARE_SCRIPT_REGISTER_FUNCTION
};
add_to_type_list(CWeaponBM16)
#undef script_type_list
#define script_type_list save_type_list(CWeaponBM16)