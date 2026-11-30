#pragma once

class CUICellItem;
class CInventoryItem;

// a cell of an inventory list
CUICellItem* create_cell_item(CInventoryItem* itm);
// a cell of an item that is not its list cell: an icon outside the lists (item info, HUD, scripts); it forgets the item when the item is
// destroyed and keeps showing its section
CUICellItem* create_icon_cell_item(CInventoryItem* itm);
// a cell of an item section without an object, the class (ammo, weapon, other) by the section's class; of a creature section (a mutant): its
// animated model (CUICreatureCellItem)
CUICellItem* create_cell_item(const shared_str& section);
// the section can make a cell (it exists and is an item: a class and an inventory grid, or a creature: species and visual)
bool is_cell_item_section(LPCSTR section);
