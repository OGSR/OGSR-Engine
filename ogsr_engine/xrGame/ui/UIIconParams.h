#pragma once
#include "UIStatic.h"
#include "../UIStaticItem.h"

// an item's inventory icon from its section (or icon_section): the grid size (inv_grid_width / inv_grid_height, needed) and the place in
// the icon atlas (inv_grid_x / inv_grid_y, optional: an item shown by its 3D model needs none) or a texture of its own (icon_name)
class CIconParams
{
    bool loaded{};
    bool has_position{}; // inv_grid_x and inv_grid_y are in the config

public:
    int icon_group{};
    float grid_x{}, grid_y{}, grid_width{}, grid_height{};
    bool show_condition{};
    shared_str name{}, section{};

    CIconParams() = default;
    CIconParams(const shared_str& section) { Load(section); }

    void Load(const shared_str& item_section);
    // there is a 2D icon: a place in the atlas or a texture of its own
    bool has_icon() const { return has_position || name.size(); }
    ui_shader& get_shader() const;
    // the icon's rect in the atlas; without inv_grid_x / inv_grid_y at 0, 0 (the size is the grid's)
    Frect& original_rect() const;
    // the icon to the static; no 2D icon: its texture off
    void set_shader(CUIStatic*) const;
    void set_shader(CUIStaticItem*) const;
};
