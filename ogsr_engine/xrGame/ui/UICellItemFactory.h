#pragma once

class CUICellItem;
class CInventoryItem;

// a cell of an inventory list: the item's m_cell_item
CUICellItem* create_cell_item(CInventoryItem* itm);
// a cell of an item that is not its list cell (the item's m_cell_item stays): an icon outside the lists (item info, HUD, scripts); it forgets
// the item when the item is destroyed and keeps showing its section
CUICellItem* create_icon_cell_item(CInventoryItem* itm);
// a cell of an item section without an object, the class (ammo, weapon, other) by the section's class
CUICellItem* create_cell_item(const shared_str& section);
// the section can make a cell (it exists, has a class and an inventory grid)
bool is_cell_item_section(LPCSTR section);
