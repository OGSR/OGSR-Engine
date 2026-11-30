////////////////////////////////////////////////////////////////////////////
//	Module 		: alife_object.cpp
//	Created 	: 27.10.2005
//  Modified 	: 27.10.2005
//	Author		: Dmitriy Iassenev
//	Description : ALife object class
////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "xrServer_Objects_ALife.h"
#include "alife_simulator.h"
#include "xrServer_Objects_ALife_Items.h"

void CSE_ALifeObject::spawn_supplies() { spawn_supplies(*m_ini_string); }

void CSE_ALifeObject::spawn_supplies(LPCSTR ini_string)
{
    if (!ini_string)
        return;

    if (!xr_strlen(ini_string))
        return;

    IReader r((void*)(ini_string), strlen(ini_string));
    CInifile ini(&r, FS.get_path("$game_config$")->m_Path);

    if (ini.section_exist("spawn"))
    {
        LPCSTR N, V;
        float p;
        for (u32 k = 0, j; ini.r_line("spawn", k, &N, &V); k++)
        {
            VERIFY(xr_strlen(N));
            if (!pSettings->section_exist(N))
                continue;

            shared_str scope_name{};
            bool bScope{}, bSilencer{}, bLauncher{};

            float f_cond = 1.f;

            j = 1;
            p = 1.f;

            if (V && xr_strlen(V))
            {
                string64 buf;
                j = atoi(_GetItem(V, 0, buf));
                if (!j)
                    j = 1;

                bScope = (nullptr != strstr(V, "scope")) && pSettings->r_u8(N, "scope_status") == ALife::eAddonAttachable;
                bSilencer = (nullptr != strstr(V, "silencer"));
                bLauncher = (nullptr != strstr(V, "launcher"));

                if (bScope && nullptr != strstr(V, "scope="))
                    scope_name = (strstr(V, "scope=") + 6);
                else if (bScope)
                {
                    LPCSTR S = pSettings->r_string(N, "scopes_sect");
                    string128 _scopeItem;
                    if (S && S[0])
                    {
                        const int cnt = _GetItemCount(S);
                        _GetItem(S, Random.randI(cnt), _scopeItem);
                        scope_name = pSettings->r_string(_scopeItem, "scope_name");
                    }
                    else if (pSettings->line_exist(N, "scope_name"))
                        scope_name = pSettings->r_string(N, "scope_name");
                }

                // probability
                if (nullptr != strstr(V, "prob="))
                    p = (float)atof(strstr(V, "prob=") + 5);
                if (fis_zero(p))
                    p = 1.0f;
                if (nullptr != strstr(V, "cond="))
                    f_cond = (float)atof(strstr(V, "cond=") + 5);
            }
            for (u32 i = 0; i < j; ++i)
            {
                if (Random.randF(1.f) < p)
                {
                    CSE_Abstract* E = alife().spawn_item(N, o_Position, m_tNodeID, m_tGraphID, ID);
                    // подсоединить аддоны к оружию, если включены соответствующие флажки
                    CSE_ALifeItemWeapon* W = smart_cast<CSE_ALifeItemWeapon*>(E);
                    if (W)
                    {
                        if (bScope && !scope_name.empty())
                            W->m_addon_flags.set(CSE_ALifeItemWeapon::eWeaponAddonScope, true);
                        if (W->m_silencer_status == ALife::eAddonAttachable)
                            W->m_addon_flags.set(CSE_ALifeItemWeapon::eWeaponAddonSilencer, bSilencer);
                        if (W->m_grenade_launcher_status == ALife::eAddonAttachable)
                            W->m_addon_flags.set(CSE_ALifeItemWeapon::eWeaponAddonGrenadeLauncher, bLauncher);
                    }
                    CSE_ALifeInventoryItem* IItem = smart_cast<CSE_ALifeInventoryItem*>(E);
                    if (IItem)
                        IItem->m_fCondition = f_cond;
                }
            }
        }
    }
}

bool CSE_ALifeObject::keep_saved_data_anyway() const { return (false); }
