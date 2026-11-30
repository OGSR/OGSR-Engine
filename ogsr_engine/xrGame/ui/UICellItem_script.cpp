#include "stdafx.h"
#include "UICellItem.h"
#include "UICellItemFactory.h"
#include "../inventory_item.h"
#include "../PhysicsShellHolder.h"
#include "../script_game_object.h"

using namespace luabind;

namespace
{
// CreateCellItem(game_object): a cell of the item, not its inventory list cell: an icon for script UI
CUICellItem* CreateCellItem_object(CScriptGameObject* obj)
{
    auto* item = obj ? smart_cast<CInventoryItem*>(&obj->object()) : nullptr;
    if (!item)
        return nullptr;
    CUICellItem* cell = create_icon_cell_item(item);
    cell->SetAutoDelete(true);
    return cell;
}

// CreateCellItem(section): a cell of an item section (the class by the section's class: ammo, weapon, other) or a creature section (its
// animated model)
CUICellItem* CreateCellItem_section(LPCSTR section)
{
    if (!is_cell_item_section(section))
    {
        Msg("! [CreateCellItem] [%s] is not an item section (class, inv_grid_width, inv_grid_height) or a creature section (species, visual)", section ? section : "");
        return nullptr;
    }
    CUICellItem* cell = create_cell_item(shared_str{section});
    cell->SetAutoDelete(true);
    return cell;
}

CScriptGameObject* CUICellItem_get_object(CUICellItem* self)
{
    if (CInventoryItem* item = self->object())
        return item->object().lua_game_object();
    return nullptr;
}

LPCSTR CUICellItem_object_section(CUICellItem* self) { return self->object_section().c_str(); }

// SetHighlight(name): "hover", "selected", "untradable", "equipped"; nil (or another value) for none
void CUICellItem_SetHighlight(CUICellItem* self, const luabind::object& state)
{
    int s = -1;
    if (state.type() == LUA_TSTRING)
    {
        const LPCSTR name = luabind::object_cast<LPCSTR>(state);
        s = CUICellItem::HighlightByName(name);
        if (s < 0)
            Msg("! [CUICellItem:SetHighlight] unknown highlight [%s] (hover, selected, untradable, equipped)", name);
    }
    self->SetScriptHighlight(s);
}

LPCSTR CUICellItem_GetHighlight(CUICellItem* self) { return CUICellItem::HighlightName(self->GetScriptHighlight()); }
} // namespace

void CUICellItem::script_register(lua_State* L)
{
    module(L)[(def("CreateCellItem", &CreateCellItem_object), def("CreateCellItem", &CreateCellItem_section),

               class_<CUICellItemParams>("CUICellItemParams")
                   .def_readwrite("VerticalPlacement", &CUICellItemParams::VerticalPlacement)
                   // weapon icons: the attached addons (a cell of a section; a cell of an object shows the object's)
                   .def_readwrite("is_scope", &CUICellItemParams::is_scope)
                   .def_readwrite("is_silencer", &CUICellItemParams::is_silencer)
                   .def_readwrite("is_launcher", &CUICellItemParams::is_launcher),

               class_<CUICellItem, CUIStatic>("CUICellItem")
                   .def("object_section", &CUICellItem_object_section)
                   .def("get_object", &CUICellItem_get_object)
                   .def("GetGridSize", [](CUICellItem* self) { return Fvector2{static_cast<float>(self->GetGridSize().x), static_cast<float>(self->GetGridSize().y)}; })
                   .def("ChildsCount", &CUICellItem::ChildsCount)

                   // icon mode: the cell in a static of a script window
                   .def("InitIcon", &CUICellItem::InitIcon)
                   .def("InitIcon", [](CUICellItem* self, CUIWindow* parent) { self->InitIcon(parent); })
                   .def("SetIconOnly", &CUICellItem::SetIconOnly)
                   .def("IsIconOnly", &CUICellItem::IsIconOnly)
                   .def("SetHoverHighlight", &CUICellItem::SetHoverHighlight)
                   .def("GetHoverHighlight", &CUICellItem::GetHoverHighlight)
                   .def("SetHighlight", &CUICellItem_SetHighlight)
                   .def("GetHighlight", &CUICellItem_GetHighlight)
                   .def("IsHovered", &CUICellItem::IsHovered)

                   .def("GetParams", [](CUICellItem* self) { return &self->Params(); })
                   .def("GetIcon", [](CUICellItem* self) { return &self->IconParams(); }))];
}
