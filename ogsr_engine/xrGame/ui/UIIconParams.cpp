#include "StdAfx.h"
#include "UIIconParams.h"
#include "UIInventoryUtilities.h"

void CIconParams::Load(const shared_str& item_section)
{
    // можно все описания иконок потом сгрудить в отдельный файл
    section = READ_IF_EXISTS(pSettings, r_string, item_section, "icon_section", item_section);
    icon_group = READ_IF_EXISTS(pSettings, r_u32, section, "icon_group", 0);
    name = READ_IF_EXISTS(pSettings, r_string, section, "icon_name", nullptr);
    grid_width = pSettings->r_float(section, "inv_grid_width");
    grid_height = pSettings->r_float(section, "inv_grid_height");
    // the place in the atlas is optional: an item with a 3D model (ui3d_cell_icons) needs no 2D icon
    has_position = pSettings->line_exist(section, "inv_grid_x") && pSettings->line_exist(section, "inv_grid_y");
    grid_x = has_position ? pSettings->r_float(section, "inv_grid_x") : 0.f;
    grid_y = has_position ? pSettings->r_float(section, "inv_grid_y") : 0.f;
    show_condition = READ_IF_EXISTS(pSettings, r_bool, section, "inv_show_condition", true);
    loaded = true;
}

ui_shader& CIconParams::get_shader() const { return InventoryUtilities::GetEquipmentIconsShader(icon_group); }

Frect& CIconParams::texture_rect() const
{
    static Frect rect;
    rect.x1 = UI().inv_grid_kx() * grid_x;
    rect.y1 = UI().inv_grid_kx() * grid_y;
    rect.x2 = rect.x1 + UI().inv_grid_kx() * grid_width;
    rect.y2 = rect.y1 + UI().inv_grid_kx() * grid_height;
    return rect;
}

void CIconParams::set_shader(CUIStatic* img) const
{
    if (!name.empty())
    {
        img->InitTexture(name.c_str());
    }
    else if (has_position)
    {
        img->SetShader(get_shader());
        img->GetUIStaticItem().SetTextureRect(texture_rect());
    }
    else
    {
        // no 2D icon (a 3D model only): nothing to draw
        img->TextureOff();
        return;
    }
    img->TextureOn();
    img->SetStretchTexture(true);
}

void CIconParams::set_shader(CUIStaticItem* img) const
{
    img->SetShader(get_shader());
    img->SetTextureRect(texture_rect());
}
