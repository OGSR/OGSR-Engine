#include "stdafx.h"
#include "UICellItemFactory.h"
#include "UICellCustomItems.h"
#include "object_factory.h"

namespace
{
CUICellItem* create_item_cell(CInventoryItem* itm, const bool icon)
{
    VERIFY(itm);
    CUICellItem* cell_item;

    CWeaponAmmo* pAmmo = smart_cast<CWeaponAmmo*>(itm);
    CWeapon* pWeapon = smart_cast<CWeapon*>(itm);
    if (pAmmo)
    {
        cell_item = xr_new<CUIAmmoCellItem>(pAmmo, icon);
    }
    else if (pWeapon)
    {
        cell_item = xr_new<CUIWeaponCellItem>(pWeapon, icon);
    }
    else
    {
        cell_item = xr_new<CUIInventoryCellItem>(itm, icon);
    }
    return cell_item;
}

enum class cell_kind
{
    item,
    ammo,
    weapon
};

// the cell class of a section's class (as NS_OGSR_Engine's object_factory tests): an object of the class made once, kept (never spawned)
cell_kind kind_of(const CLASS_ID clsid)
{
    static xr_map<CLASS_ID, cell_kind> kinds;
    if (const auto it = kinds.find(clsid); it != kinds.end())
        return it->second;
    auto* object = smart_cast<CObject*>(object_factory().client_object(clsid));
    const cell_kind kind = smart_cast<CWeaponAmmo*>(object) ? cell_kind::ammo : smart_cast<CWeapon*>(object) ? cell_kind::weapon : cell_kind::item;
    kinds.emplace(clsid, kind);
    return kind;
}
} // namespace

CUICellItem* create_cell_item(CInventoryItem* itm) { return create_item_cell(itm, false); }

CUICellItem* create_icon_cell_item(CInventoryItem* itm) { return create_item_cell(itm, true); }

namespace
{
bool is_item_section(LPCSTR section) { return pSettings->line_exist(section, "class") && pSettings->line_exist(section, "inv_grid_width") && pSettings->line_exist(section, "inv_grid_height"); }

// a creature with a model of its own (a mutant; a stalker's model comes from its character profile)
bool is_creature_section(LPCSTR section) { return pSettings->line_exist(section, "species") && pSettings->line_exist(section, "visual"); }
} // namespace

bool is_cell_item_section(LPCSTR section) { return section && section[0] && pSettings->section_exist(section) && (is_item_section(section) || is_creature_section(section)); }

CUICellItem* create_cell_item(const shared_str& section)
{
    if (!is_item_section(section.c_str()))
        return xr_new<CUICreatureCellItem>(section);

    switch (kind_of(pSettings->r_clsid(section, "class")))
    {
    case cell_kind::ammo: return xr_new<CUIAmmoCellItem>(section);
    case cell_kind::weapon: return xr_new<CUIWeaponCellItem>(section);
    default: return xr_new<CUIInventoryCellItem>(section);
    }
}
