#pragma once

#include "embedded_editor_window.h"

class CUIModel;

// 3D models in UI and the inventory's 3D icons (ui/UIModel.h, xrRenderPC_R4/r4_ui_models.h):
// - Atlas: the pages (colour or outline mask) with their tiles drawn over them, a tile's owners under the cursor, click selects its model
// - Icon: the models alive (or the inventory cell under the cursor), a model's tile magnified, its orientation and size fixes per item
//   section (ui3d_icon_turn / ui3d_icon_scale / ui3d_cell_scale / ui3d_icon_up_axis), saved to app data for the item configs
// - Settings: [ui3d_cell_icons] (tilt, outlines), the ui3d_* console values and the light rig (r_ui3d_*)
class CImGuiUI3dWnd : public CImGuiEditorWnd
{
public:
    CImGuiUI3dWnd() : CImGuiEditorWnd("3D Icons###UI3d") {}

    void Render() override;

private:
    void RenderAtlas();
    void RenderIcon();
    void RenderSettings();

    CUIModel* m_selected{}; // checked against CUIModel::Live() every frame
    bool m_follow_hovered{true};

    int m_page{};
    bool m_mask{};
    float m_zoom{0.5f};
    float m_preview_zoom{2.f};
    ImVec4 m_background{0.12f, 0.12f, 0.14f, 1.f};

    char m_filter[64]{};
    xr_string m_status;
};
