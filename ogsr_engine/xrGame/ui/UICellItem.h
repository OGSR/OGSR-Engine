#pragma once

#include "UIStatic.h"
#include "UIDialogWnd.h"
#include "UIIconParams.h"

class CInventoryItem;
class CUIDragItem;
class CUIDragDropListEx;
class CUICellItem;
class CUIProgressBar;
class CUIModel;

namespace cell_settings_db
{
struct db
{
    const u32 ClrAmmo{READ_IF_EXISTS(pSettings, r_color, "dragdrop", "color_ammo", color_argb(255, 0, 128, 0))};
    const u32 ClrEquipped{READ_IF_EXISTS(pSettings, r_color, "dragdrop", "color_equipped", color_argb(255, 255, 225, 0))};
    const u32 ClrUntradable{READ_IF_EXISTS(pSettings, r_color, "dragdrop", "color_untradable", color_argb(255, 124, 0, 0))};

    const bool Colorize3DIcons{!!READ_IF_EXISTS(pSettings, r_bool, "dragdrop", "colorize_3d_icons", false)};
    const bool SelectGridFor3DIcons{!!READ_IF_EXISTS(pSettings, r_bool, "dragdrop", "select_grid_for_3d_icons", false)};
};
const db& get();
} // namespace cell_settings_db

// [ui3d_cell_icons] of the configs (e.g. misc\ui3d_cell_icons.ltx), read once; without the section the defaults below. The editor
// (embedded_editor_ui3d) changes them live (a tilt change: bump g_ui3d_icons_gen)
//   enabled = true, weapons = true, tilt = 15 (degrees of the icon's turn for depth)
//   outline_default = r, g, b, a (0..255), width, softness (screen pixels, up to 8; softness 1: sharp line, more: glow); width 0: none
//   outline_focused / outline_selected / outline_untradable / outline_equipped: a highlighted cell's own outline, else the default one
struct ui3d_cell_icons_settings
{
    struct outline
    {
        u32 color{};
        float width{};
        float softness{1.f};
        bool set{}; // the line is in the config (or a default)
    };

    bool enabled{};
    bool weapons{}; // weapons too (their world model with the attached addons); false: their 2D icon with the addon icons
    bool ammo{};
    float tilt{0.f}; // degrees of the icon's turn for depth (CUIModel::OrientIcon)
    outline def{color_argb(230, 175, 180, 190), 1.5f, 1.f, true}; // outline_default: every 3D icon
    outline outlines[4]{{color_argb(255, 0, 94, 128), 5.f, 1.f, true}, // by CUICellItem::HighlightState; a state without one: the default
                        {cell_settings_db::get().ClrAmmo, 10.f, 10.f, true},
                        {cell_settings_db::get().ClrUntradable, 10.f, 10.f, true},
                        /*{cell_settings_db::get().ClrEquipped, 10.f, 10.f, true}*/};

    static constexpr LPCSTR outline_names[4]{"outline_focused", "outline_selected", "outline_untradable", "outline_equipped"};
};

ui3d_cell_icons_settings& ui3d_cell_icons();

using cell_icons_settings = ui3d_cell_icons_settings;
#define cell_icons ui3d_cell_icons

// the window name of an item icon cell in a static (XML <texture item_section>): replaced when the icon is set again
inline constexpr LPCSTR item_icon_cell_name = "item_icon_cell";

// what a cell shows besides its item section; a cell of an item takes it from the item (each update), a cell of a section from its
// creator (a script, XML <texture item_section>)
class CUICellItemParams
{
public:
    // the cell outside a list lies vertically (a list cell: the list's vertical_placement)
    bool VerticalPlacement{};

    // weapon icons: the attached addons
    bool is_scope{};
    bool is_silencer{};
    bool is_launcher{};
};

class ICustomDrawCellItem
{
public:
    virtual ~ICustomDrawCellItem() {};
    virtual void OnDraw(CUICellItem* cell) = 0;
};

class ICustomDrawDragItem
{
public:
    virtual ~ICustomDrawDragItem() {};
    virtual void OnDraw(CUIDragItem* drag_item) = 0;
};

class CUICellItem : public CUIStatic
{
private:
    typedef CUIStatic inherited;

protected:
    xr_vector<CUICellItem*> m_childs;

    // the item section (of the item, or the section the cell was made of) and its icon
    shared_str m_section;
    CIconParams m_icon_params;
    CUICellItemParams m_params;

    CUIDragDropListEx* m_pParentList;
    CUIProgressBar* m_pConditionState;
    Ivector2 m_grid_size;
    ICustomDrawCellItem* m_custom_draw;
    int m_accelerator;
    CUIStatic* m_text;
    CUIStatic* m_upgrade;
    Fvector2 m_upgrade_pos;

    virtual void UpdateItemText();
    void init();

    // 3D icon (ported from NS_OGSR_Engine, game_PLAN_ui3d_cell_icons.md): the item's model in place of its 2D icon when [ui3d_cell_icons]
    // enabled (the default without the section), the console ui3d_cell_icons is on, the class allows it (Allows3DIcon) and the section too
    // (ui3d_icon, default true), and its model exists; highlighted cells get an outline ([ui3d_cell_icons] outline_* lines)
    shared_str m_icon3d_section; // the item section the state below is for
    bool m_icon3d_allowed{true};
    bool m_icon3d_failed{}; // the section's model is missing: the 2D icon
    bool m_icon3d_vertical{}; // the model was oriented for a vertical list
    u64 m_icon3d_state{}; // Icon3DState the model was made for
    u32 m_icon3d_gen{}; // g_ui3d_icons_gen the model was made for
    float m_icon3d_base_scale{1.f}; // the model's own scale (ui3d_icon_scale)
    float m_icon3d_cell_scale{1.f}; // the item's ui3d_cell_scale (cells only; times console ui3d_cell_icons_scale)
    void Update3DIcon();
    // a slot (a list with virtual_cells: one item centred in more cells than it takes): a 3D icon fills the whole list, the cells of the
    // item only (its 2D rect, kept here) are small there; the 2D rect back when the icon is 2D again
    bool m_slot_fit{};
    Frect m_slot_rect_2d{};
    void FitSlot3DIcon();
    // back to the item's 2D icon (the model removed)
    void Restore2DIcon();
    // the section of the cell's item (empty: no item)
    shared_str Icon3DSection() const;
    // the cell's model: the section's (SetFromSection); a weapon its world model with the attached addons
    virtual void Setup3DModel(CUIModel& m);
    // the model's pose in the cell, after Setup3DModel and when the list's direction changes: still, oriented by its box
    virtual void Pose3DModel(CUIModel& m, bool vertical);
    // the size of the model in the cell besides its own and the item's scale: console ui3d_cell_icons_scale
    virtual float Cell3DScale() const;
    // what the model shows besides the section (a weapon's addons and magazine): a change makes the model again
    virtual u64 Icon3DState() { return 0; }
    // the highlight of the cell: 0 focused (under the cursor), 1 selected (ammo / addons of the focused weapon), 2 untradable, 3 equipped,
    // -1 none (the order of the list's cell backgrounds); an icon: what its creator asked for (SetScriptHighlight, SetHoverHighlight)
    int HighlightState() const;
    // the cell's own highlight behind the icon (a cell outside a list: a list draws its cells' backgrounds itself): the list's cell texture
    // of the state; a 3D icon only for a state without an outline of its own ([ui3d_cell_icons] outline_*)
    void DrawIconHighlight();

    // icon mode (SetIconOnly, InitIcon)
    bool m_icon_only{};
    bool m_icon_fit{}; // InitIcon: fitted into the parent, again when its size changes
    float m_icon_max_scale{}; // InitIcon: not bigger than this times the inventory size (0: no limit)
    bool m_hover_highlight{};
    int m_script_highlight{-1};
    bool m_hovered{};
    Fvector2 m_fit_parent_size{};
    void FitToParent();
    // the cursor is over the cell (no drag going on)
    bool HoverTest();
    // the cell's children laid out for the cell's window size (a weapon's addon icons)
    virtual void LayoutCell(bool vertical) {}

public:
    bool Is3DIcon() const;

    CUICellItem();
    virtual ~CUICellItem();

    // the cell lies vertically: its list's vertical_placement, outside a list Params().VerticalPlacement
    bool IsVertical();

    // icon mode for UI outside the inventory lists (item info, HUD, PDA, talk rows, scripts): the cell only shows the item (its 3D model,
    // or the 2D icon with a weapon's addons). Disabled (the window under it gets the mouse and keys), no focus callbacks, no highlight of
    // its own: its creator asks for one (SetScriptHighlight) or for the hover one (SetHoverHighlight)
    void SetIconOnly(bool v);
    bool IsIconOnly() const { return m_icon_only; }
    // into parent as an icon: icon mode, fitted into the parent keeping the item's grid shape, centred, not bigger than max_scale times its
    // inventory size (0: no limit); fitted again when the parent's size changes (a script sizing its static after setting the icon)
    void InitIcon(CUIWindow* parent, float max_scale = 0.f);
    void SetHoverHighlight(bool v) { m_hover_highlight = v; }
    bool GetHoverHighlight() const { return m_hover_highlight; }
    // the highlight asked for, in HighlightState's order (0 hover .. 3 equipped), -1 none
    void SetScriptHighlight(int state) { m_script_highlight = std::clamp(state, -1, 3); }
    int GetScriptHighlight() const { return m_script_highlight; }
    // "hover", "selected", "untradable", "equipped" <-> 0 .. 3; -1 / nullptr for none or an unknown name
    static int HighlightByName(LPCSTR name);
    static LPCSTR HighlightName(int state);
    // the cursor is over the cell this frame (tested in Update)
    bool IsHovered() const { return m_hovered; }

    CInventoryItem* object() const { return static_cast<CInventoryItem*>(m_pData); }
    const shared_str& object_section() const { return m_section; }
    // the item is being destroyed: the cell no longer points to it and keeps showing its section (a cell outside a list)
    virtual void ForgetObject() { m_pData = nullptr; }

    CUICellItemParams& Params() { return m_params; }
    CIconParams& IconParams() { return m_icon_params; }

    DECLARE_SCRIPT_REGISTER_FUNCTION

    virtual bool OnKeyboardAction(int dik, EUIMessages keyboard_action);
    virtual bool OnMouseAction(float x, float y, EUIMessages mouse_action);
    virtual void Draw();
    virtual void Update();
    virtual void OnAfterChild(CUIDragDropListEx* parent_list) {};

    u32 ChildsCount();
    void PushChild(CUICellItem*);
    CUICellItem* PopChild(CUICellItem*);
    CUICellItem* Child(u32 idx) { return m_childs[idx]; };
    bool HasChild(CUICellItem* item);
    virtual bool EqualTo(CUICellItem* itm);
    IC const Ivector2& GetGridSize() { return m_grid_size; }; // size in grid
    IC void SetAccelerator(int dik) { m_accelerator = dik; };
    IC int GetAccelerator() const { return m_accelerator; };

    virtual CUIDragItem* CreateDragItem();

    // the cell may show the item's 3D model
    virtual bool Allows3DIcon() const { return cell_icons().enabled; }

    CUIDragDropListEx* OwnerList() { return m_pParentList; }
    void SetOwnerList(CUIDragDropListEx* p);
    void UpdateConditionProgressBar();
    void SetCustomDraw(ICustomDrawCellItem* c);
    void Mark(bool status);
    CUIStatic& get_ui_text() const { return *m_text; }

    virtual bool IsHelper() { return false; }
    virtual void SetIsHelper(bool is_helper) { ; }

public:
    static CUICellItem* m_mouse_selected_item;
    void* m_pData;
    int m_index;
    u32 m_drawn_frame;
    bool m_b_destroy_childs;
    bool m_selected;
    bool m_select_armament;
    bool m_select_untradable{};
    bool m_cur_mark;
    bool m_has_upgrade;
};

class CUIDragItem : public CUIWindow, public pureRender, public pureFrame
{
    typedef CUIWindow inherited;
    CUIStatic m_static;
    CUICellItem* m_pParent;
    Fvector2 m_pos_offset;
    CUIDragDropListEx* m_back_list;
    ICustomDrawDragItem* m_custom_draw;

public:
    CUIDragItem(CUICellItem* parent);
    virtual void Init(const ui_shader& sh, const Frect& rect, const Frect& text_rect);
    virtual ~CUIDragItem();
    void SetCustomDraw(ICustomDrawDragItem* c);

    CUIStatic* wnd() { return &m_static; }
    virtual bool OnMouseAction(float x, float y, EUIMessages mouse_action);
    virtual void Draw();

    virtual void OnRender();
    virtual void OnFrame();

    CUICellItem* ParentItem() { return m_pParent; }
    void SetBackList(CUIDragDropListEx* l);
    CUIDragDropListEx* BackList() { return m_back_list; }
    Fvector2 GetPosition();
};
