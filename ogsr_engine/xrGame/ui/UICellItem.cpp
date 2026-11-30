#include "stdafx.h"
#include "UICellItem.h"
#include "uicursor.h"
#include "../inventory_item.h"
#include "UIDragDropListEx.h"
#include "../xr_level_controller.h"
#include "../../xr_3da/xr_input.h"
#include "../Level.h"
#include "object_broker.h"
#include "UIXmlInit.h"
#include "UIProgressBar.h"

#include "UIHelper.h"
#include "CustomOutfit.h"
#include "UIModel.h"
#include "UIInventoryUtilities.h"
#include "../Include/xrRender/UIRender.h"
#include "../Include/xrRender/UIShader.h"

// console ui3d_cell_icons: 3D item icons in cells (with [ui3d_cell_icons] enabled)
BOOL g_ui3d_cell_icons = TRUE;
// console ui3d_cell_icons_scale: the size of every cell's 3D model in its cell (1 = fits), times the item's ui3d_cell_scale
float g_ui3d_cell_icons_scale = 1.45f;

const cell_settings_db::db& cell_settings_db::get()
{
    // для инита при первом вызове, а не сразу при запуске двига
    static const cell_settings_db::db cfgs;
    return cfgs;
}

namespace
{
cell_icons_settings::outline read_outline(LPCSTR sect, LPCSTR name, const cell_icons_settings::outline& def)
{
    if (!pSettings->line_exist(sect, name))
        return def;
    // r, g, b, a (0..255), width, softness (screen pixels)
    int c[4]{};
    float w{}, s{1.f};
    const int n = sscanf(pSettings->r_string(sect, name), "%d,%d,%d,%d,%f,%f", &c[0], &c[1], &c[2], &c[3], &w, &s);
    if (n < 5)
    {
        Msg("! [%s] [%s] wants r, g, b, a, width [, softness]", sect, name);
        return def;
    }
    return {color_argb(std::clamp(c[3], 0, 255), std::clamp(c[0], 0, 255), std::clamp(c[1], 0, 255), std::clamp(c[2], 0, 255)), w, s, true};
}
} // namespace

ui3d_cell_icons_settings& ui3d_cell_icons()
{
    static ui3d_cell_icons_settings s = [] {
        cell_icons_settings r;
        constexpr LPCSTR sect = "ui3d_cell_icons";
        if (!pSettings->section_exist(sect))
            return r;

        r.enabled = READ_IF_EXISTS(pSettings, r_bool, sect, "enabled", r.enabled);
        r.weapons = READ_IF_EXISTS(pSettings, r_bool, sect, "enabled_for_weapons", r.weapons);
        r.ammo = READ_IF_EXISTS(pSettings, r_bool, sect, "enabled_for_ammo", r.ammo);

        r.tilt = READ_IF_EXISTS(pSettings, r_float, sect, "tilt", r.tilt);

        r.def = read_outline(sect, "outline_default", r.def);
        for (u32 i = 0; i < std::size(r.outlines); ++i)
            r.outlines[i] = read_outline(sect, cell_icons_settings::outline_names[i], r.outlines[i]);
        return r;
    }();
    return s;
}

shared_str CUICellItem::Icon3DSection() const { return m_section; }

void CUICellItem::Setup3DModel(CUIModel& m) { m.SetFromSection(Icon3DSection().c_str()); }

void CUICellItem::Pose3DModel(CUIModel& m, const bool vertical)
{
    // static in a cell: no animation, no turning per second (a turning icon would render every frame)
    m.SetAnimated(false);
    m.SetRotationPerFrame(Fvector{});
    m.OrientIcon(static_cast<float>(m_grid_size.x), static_cast<float>(m_grid_size.y), cell_icons().tilt, vertical);
}

float CUICellItem::Cell3DScale() const { return g_ui3d_cell_icons_scale; }

namespace
{
constexpr LPCSTR highlight_names[] = {"hover", "selected", "untradable", "equipped"};
}

int CUICellItem::HighlightByName(LPCSTR name)
{
    if (!name)
        return -1;
    for (int i = 0; i < static_cast<int>(std::size(highlight_names)); ++i)
        if (!xr_strcmp(name, highlight_names[i]))
            return i;
    return -1;
}

LPCSTR CUICellItem::HighlightName(const int state) { return state >= 0 && state < static_cast<int>(std::size(highlight_names)) ? highlight_names[state] : nullptr; }

bool CUICellItem::IsVertical() { return m_pParentList ? m_pParentList->GetVerticalPlacement() : m_params.VerticalPlacement; }

void CUICellItem::SetIconOnly(const bool v)
{
    m_icon_only = v;
    Enable(!v);
    if (v)
        m_selected = false;
}

void CUICellItem::InitIcon(CUIWindow* parent, const float max_scale)
{
    if (GetParent() != parent)
    {
        if (GetParent())
            GetParent()->DetachChild(this);
        parent->AttachChild(this);
    }
    SetIconOnly(true);
    m_icon_fit = true;
    m_icon_max_scale = max_scale;
    FitToParent();
}

void CUICellItem::FitToParent()
{
    const CUIWindow* parent = GetParent();
    if (!parent)
        return;
    m_fit_parent_size.set(parent->GetWidth(), parent->GetHeight());

    Ivector2 gs = m_grid_size;
    const bool vertical = IsVertical();
    if (vertical)
        std::swap(gs.x, gs.y);
    gs.x = std::max(gs.x, 1);
    gs.y = std::max(gs.y, 1);

    // a grid cell is inv_grid_kx x kx wide and inv_grid_kx high (as the icon in the atlas), scaled to fit the parent
    const float grid = UI().inv_grid_kx();
    const float kx = UI().get_current_kx();
    float scale = std::min(parent->GetWidth() / (grid * kx * gs.x), parent->GetHeight() / (grid * static_cast<float>(gs.y)));
    if (m_icon_max_scale > 0.f)
        scale = std::min(scale, m_icon_max_scale);
    scale = std::max(scale, 0.01f);

    SetWndSize(Fvector2().set(grid * kx * scale * gs.x, grid * scale * gs.y));
    SetWndPos(Fvector2().set((parent->GetWidth() - GetWidth()) / 2, (parent->GetHeight() - GetHeight()) / 2));

    // the children laid out by the new size again (a weapon's addon icons)
    LayoutCell(vertical);
}

bool CUICellItem::HoverTest()
{
    if (CUIDragDropListEx::m_drag_item || !IsShown())
        return false;
    Frect r;
    GetAbsoluteRect(r);
    return !!r.in(GetUICursor().GetCursorPosition());
}

void CUICellItem::DrawIconHighlight()
{
    const int state = HighlightState();
    if (state < 0)
        return;
    // a 3D icon shows its highlight as an outline: the background only for a state without one
    if (GetModel() && cell_icons().outlines[state].set)
        return;

    // the list's cell texture of the state (CUICellContainer::GetTexUVLT: 1 focused, 2 marked, 3 armament), one per grid cell
    constexpr u32 tex_of_state[]{1, 3, 2, 1};
    constexpr float tx{0.25f};
    constexpr Fvector2 pts[]{{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}};
    constexpr Fvector2 uvs[]{{0.0f, 0.0f}, {tx, 0.0f}, {tx, 1.0f}, {0.0f, 0.0f}, {tx, 1.0f}, {0.0f, 1.0f}};
    const float tp = tx * tex_of_state[state];

    Ivector2 gs = m_grid_size;
    if (IsVertical())
        std::swap(gs.x, gs.y);
    gs.x = std::max(gs.x, 1);
    gs.y = std::max(gs.y, 1);

    Frect r;
    GetAbsoluteRect(r);
    Fvector2 lt, len;
    UI().ClientToScreenScaled(lt, r.x1, r.y1);
    UI().ClientToScreenScaled(len, r.width() / gs.x, r.height() / gs.y);

    UIRender->StartPrimitive(gs.x * gs.y * 6, IUIRender::ptTriList, UI().m_currentPointType);
    for (int x = 0; x < gs.x; ++x)
        for (int y = 0; y < gs.y; ++y)
            for (u32 k = 0; k < 6; ++k)
                UIRender->PushPoint(iFloor(lt.x + len.x * (x + pts[k].x)) - 0.5f, iFloor(lt.y + len.y * (y + pts[k].y)) - 0.5f, 0, 0xffffffff, tp + uvs[k].x, uvs[k].y);
    UIRender->SetShader(*InventoryUtilities::GetCellGridShader());
    UIRender->FlushPrimitive();
}

int CUICellItem::HighlightState() const
{
    // an icon: only what its creator asked for
    if (m_icon_only)
    {
        if (m_hover_highlight && m_hovered)
            return 0;
        return m_script_highlight;
    }

    if (m_selected)
        return 0;
    if (m_select_armament)
        return 1;
    if (m_select_untradable)
        return 2;
    //if (m_select_equipped) //В ЗП не надо будто бы. Тут же при торговле и обыске предметы в слотах видны прямо в слотах, нету смысла их подсвечивать.
    //    return 3;
    return -1;
}

void CUICellItem::Restore2DIcon()
{
    RemoveModel();
    // the texture off when the item has no 2D icon (no inv_grid_x / inv_grid_y): a 3D model only
    m_icon_params.set_shader(this);
}

bool CUICellItem::Is3DIcon() const
{
    return g_ui3d_cell_icons && m_icon3d_allowed && !m_icon3d_failed && Allows3DIcon();
}

void CUICellItem::Update3DIcon()
{
    // another item section (the cell's data swapped): its own model, made again below
    const shared_str section = Icon3DSection();
    if (section != m_icon3d_section)
    {
        m_icon3d_section = section;
        m_icon3d_allowed = section.size() && READ_IF_EXISTS(pSettings, r_bool, section, "ui3d_icon", true);
        m_icon3d_failed = false;
        if (GetModel())
            Restore2DIcon();
    }

    if (!Is3DIcon())
    {
        // turned off (console): back to the 2D icon
        if (GetModel())
            Restore2DIcon();
        return;
    }

    const cell_icons_settings& cfg = cell_icons();
    CUIModel& m = Model();
    const bool vertical = IsVertical();
    // what the model shows changed (a weapon's addons or magazine), or the icon settings (the editor): made again
    const u64 model_state = Icon3DState();
    if (m.HasVisual() && (model_state != m_icon3d_state || m_icon3d_gen != g_ui3d_icons_gen))
        m.ModelClear();
    if (!m.HasVisual())
    {
        m_icon3d_state = model_state;
        m_icon3d_gen = g_ui3d_icons_gen;
        Setup3DModel(m);
        if (!m.HasVisual())
        {
            // no model file (logged by SetFromSection): the 2D icon for good
            m_icon3d_failed = true;
            Restore2DIcon();
            if (!m_icon_params.has_icon())
                Msg("! [%s] has no 3D model and no 2D icon (inv_grid_x / inv_grid_y or icon_name): the cell is empty", section.c_str());
            return;
        }
        // the outline mask from the start
        m.SetOutline(0, 0.f, 1.f);
        Pose3DModel(m, vertical);
        m_icon3d_vertical = vertical;
        // the cells' own scale on top of the model's (ui3d_icon_scale, every view of the model): the item's ui3d_cell_scale
        m_icon3d_base_scale = m.GetScale();
        m_icon3d_cell_scale = ui3d_icon_fixes::cell_scale(section);
    }
    else if (vertical != m_icon3d_vertical)
    {
        Pose3DModel(m, vertical);
        m_icon3d_vertical = vertical;
    }

    // the size in the cell: the model's scale x the item's ui3d_cell_scale x console ui3d_cell_icons_scale (a change: a new tile)
    const float scale = m_icon3d_base_scale * m_icon3d_cell_scale * Cell3DScale();
    if (!fsimilar(m.GetScale(), scale))
        m.SetScale(scale);

    // the outline of the highlight state, else the default one (changes cost nothing: the tile keeps its mask)
    const int state = HighlightState();
    const auto& o = state >= 0 && cfg.outlines[state].set ? cfg.outlines[state] : cfg.def;
    if (!m.IsAnimated()) //Чтоб на иконку мутанта в пда не добавлялся контур
        m.SetOutline(o.color, o.width, o.softness);
    else
        m.SetOutline(0, 0.f, 1.f);

    // the cell under the cursor: the editor's "follow the hovered icon" (embedded_editor_ui3d)
    if (m_icon_only ? m_hovered : m_selected)
        m.MarkHovered();
}

void CUICellItem::FitSlot3DIcon()
{
#pragma todo("SIMP: Добавить коэфф для уменьшения иконки в external и сделать чтоб при уменьшении она оставалась по центру, а то щас сильно огромная выходит, будто даже за границы слота выходит.")
    static const bool enabled = READ_IF_EXISTS(pSettings, r_bool, "item_icon_cell", "enable_icons_scale_in_slots", false);
    if (!enabled)
        return;

    CUIDragDropListEx* list = m_pParentList;
    const bool fit = list && list->GetVirtualCells() && GetParent() && GetModel() && !m_icon_only;
    const Frect slot{0.f, 0.f, list ? list->GetWidth() : 0.f, list ? list->GetHeight() : 0.f};
    const Frect cur{GetWndPos().x, GetWndPos().y, GetWndPos().x + GetWidth(), GetWndPos().y + GetHeight()};
    const bool is_slot_rect = fsimilar(cur.x1, slot.x1) && fsimilar(cur.y1, slot.y1) && fsimilar(cur.x2, slot.x2) && fsimilar(cur.y2, slot.y2);

    if (fit)
    {
        if (is_slot_rect)
            return;
        // the rect the list gave the item (placed again: the new one)
        m_slot_rect_2d = cur;
        m_slot_fit = true;
        SetWndRect(slot);
        LayoutCell(IsVertical());
    }
    else if (m_slot_fit)
    {
        m_slot_fit = false;
        // placed again meanwhile (another list): its rect stays
        if (!is_slot_rect)
            return;
        SetWndRect(m_slot_rect_2d);
        LayoutCell(IsVertical());
    }
}

CUICellItem* CUICellItem::m_mouse_selected_item = nullptr;

CUICellItem::CUICellItem()
{
    m_pParentList = nullptr;
    m_pData = nullptr;
    m_custom_draw = nullptr;
    m_text = nullptr;
    //-	m_mark				= nullptr;
    m_upgrade = nullptr;
    m_pConditionState = nullptr;
    m_drawn_frame = 0;
    SetAccelerator(0);
    m_b_destroy_childs = true;
    m_selected = false;
    m_select_armament = false;
    m_cur_mark = false;
    m_has_upgrade = false;

    init();
}

CUICellItem::~CUICellItem()
{
    if (m_b_destroy_childs)
        delete_data(m_childs);

    delete_data(m_custom_draw);
}

void CUICellItem::init()
{
    static CUIXml uiXml;
    static bool is_xml_ready = false;

    if (!is_xml_ready)
    {
        bool xml_result = uiXml.Load(CONFIG_PATH, UI_PATH, "actor_menu_item.xml");
        R_ASSERT3(xml_result, "file parsing error ", uiXml.m_xml_file_name);
        is_xml_ready = true;
    }

    m_text = xr_new<CUIStatic>();
    m_text->SetAutoDelete(true);
    AttachChild(m_text);
    CUIXmlInit::InitStatic(uiXml, "cell_item_text", 0, m_text);
    m_text->Show(false);

    /*	m_mark					= xr_new<CUIStatic>();
        m_mark->SetAutoDelete	( true );
        AttachChild				( m_mark );
        CUIXmlInit::InitStatic	( uiXml, "cell_item_mark", 0, m_mark );
        m_mark->Show			( false );*/

    if (m_upgrade = UIHelper::CreateStatic(uiXml, "cell_item_upgrade", this, false))
    {
        m_upgrade_pos = m_upgrade->GetWndPos();
        m_upgrade->Show(false);
    }

    // Try progress first and then progess
    m_pConditionState = UIHelper::CreateProgressBar(uiXml, "condition_progress_bar", this, false);

    if (!m_pConditionState)
        m_pConditionState = UIHelper::CreateProgressBar(uiXml, "condition_progess_bar", this, false);

    if (m_pConditionState)
        m_pConditionState->Show(false);
}

void CUICellItem::Draw()
{
    m_drawn_frame = Device.dwFrame;

    // outside a list (a list draws its cells' backgrounds): the cell's own highlight behind the icon
    if (!m_pParentList)
        DrawIconHighlight();
    inherited::Draw();
    if (m_custom_draw)
        m_custom_draw->OnDraw(this);
};

void CUICellItem::Update()
{
    // an icon whose parent was resized (a script sizing the static after setting the icon): fitted again
    if (m_icon_fit)
    {
        if (const CUIWindow* parent = GetParent(); parent && (!fsimilar(parent->GetWidth(), m_fit_parent_size.x) || !fsimilar(parent->GetHeight(), m_fit_parent_size.y)))
            FitToParent();
    }

    // before anything reads the highlight this frame (Update3DIcon, Draw)
    m_hovered = m_icon_only && HoverTest();

    Update3DIcon();
    FitSlot3DIcon();

    // a vertical list (a vertical icon) turns the 2D icon; a 3D icon is turned in its model (OrientIcon), its tile has the window's shape
    EnableHeading(IsVertical() && !GetModel());
    if (Heading())
    {
        SetHeading(90.0f * (PI / 180.0f));
        SetHeadingPivot(Fvector2().set(0.0f, 0.0f), Fvector2().set(0.0f, GetWndSize().y), true);
    }
    else
        ResetHeadingPivot();

    inherited::Update();

    if (m_pParentList && CursorOverWindow())
    {
        Frect clientArea;
        m_pParentList->GetClientArea(clientArea);
        Fvector2 cp = GetUICursor().GetCursorPosition();
        if (clientArea.in(cp))
            GetMessageTarget()->SendMessage(this, DRAG_DROP_ITEM_FOCUSED_UPDATE, nullptr);
    }

    if (!m_upgrade)
        return;

    PIItem item = (PIItem)m_pData;
    // an icon: no upgrade mark
    m_has_upgrade = false;
    if (item && !m_icon_only)
    {
        m_has_upgrade = item->has_any_upgrades();

        //		Fvector2 size      = GetWndSize();
        //		Fvector2 up_size = m_upgrade->GetWndSize();
        //		pos.x = size.x - up_size.x - 4.0f;
        Fvector2 pos;
        pos.set(m_upgrade_pos);
        if (ChildsCount())
        {
            pos.x += m_text->GetWndSize().x + 2.0f;
        }
        m_upgrade->SetWndPos(pos);
    }
    m_upgrade->Show(m_has_upgrade);
}

bool CUICellItem::OnMouseAction(float x, float y, EUIMessages mouse_action)
{
    if (mouse_action == WINDOW_LBUTTON_DOWN)
    {
        GetMessageTarget()->SendMessage(this, DRAG_DROP_ITEM_LBUTTON_CLICK, nullptr);
        GetMessageTarget()->SendMessage(this, DRAG_DROP_ITEM_SELECTED, nullptr);
        m_mouse_selected_item = this;
        return false;
    }
    else if (mouse_action == WINDOW_MOUSE_MOVE)
    {
        if (pInput->iGetAsyncKeyState(MOUSE_1) && m_mouse_selected_item && m_mouse_selected_item == this)
        {
            if (pInput->iGetAsyncKeyState(MOUSE_1, true))
                GetMessageTarget()->SendMessage(this, DRAG_DROP_ITEM_DRAG, nullptr);
            return true;
        }
    }
    else if (mouse_action == WINDOW_LBUTTON_DB_CLICK)
    {
        GetMessageTarget()->SendMessage(this, DRAG_DROP_ITEM_DB_CLICK, nullptr);
        return true;
    }
    else if (mouse_action == WINDOW_RBUTTON_DOWN)
    {
        GetMessageTarget()->SendMessage(this, DRAG_DROP_ITEM_RBUTTON_CLICK, nullptr);
        return true;
    }

    m_mouse_selected_item = nullptr;
    return false;
};

bool CUICellItem::OnKeyboardAction(int dik, EUIMessages keyboard_action)
{
    if (WINDOW_KEY_PRESSED == keyboard_action)
    {
        if (GetAccelerator() == dik)
        {
            GetMessageTarget()->SendMessage(this, DRAG_DROP_ITEM_DB_CLICK, nullptr);
            return true;
        }
    }
    return inherited::OnKeyboardAction(dik, keyboard_action);
}

CUIDragItem* CUICellItem::CreateDragItem()
{
    CUIDragItem* tmp;
    tmp = xr_new<CUIDragItem>(this);
    Frect r;
    GetAbsoluteRect(r);

    if (m_UIStaticItem.GetFixedLTWhileHeading())
    {
        float t1, t2;
        t1 = r.width();
        t2 = r.height() * UI().get_current_kx();

        Fvector2 cp = GetUICursor().GetCursorPosition();

        r.x1 = (cp.x - t2 / 2.0f);
        r.y1 = (cp.y - t1 / 2.0f);
        r.x2 = r.x1 + t2;
        r.y2 = r.y1 + t1;
    }
    tmp->Init(GetShader(), r, GetUIStaticItem().GetTextureRect());
    return tmp;
}

void CUICellItem::SetOwnerList(CUIDragDropListEx* p)
{
    m_pParentList = p;
    UpdateConditionProgressBar();
}

void CUICellItem::UpdateConditionProgressBar()
{
    if (!m_pData || !m_pConditionState)
        return;

    if (m_pParentList && m_pParentList->GetConditionProgBarVisibility())
    {
        PIItem itm = (PIItem)m_pData;
        if (itm && itm->IsUsingCondition() && itm->GetInvShowCondition())
        {
            Ivector2 itm_grid_size = GetGridSize();
            if (m_pParentList->GetVerticalPlacement())
                std::swap(itm_grid_size.x, itm_grid_size.y);

            Ivector2 cell_size = m_pParentList->CellSize();
            Ivector2 cell_space = m_pParentList->CellsSpacing();
            float x = 1.f;
            float y = itm_grid_size.y * (cell_size.y + cell_space.y) - m_pConditionState->GetHeight() - 2.f;

            m_pConditionState->SetWndPos(Fvector2().set(x, y));
            m_pConditionState->SetProgressPos(iCeil(itm->GetCondition() * 13.0f) / 13.0f);
            m_pConditionState->Show(true);
            return;
        }
    }
    m_pConditionState->Show(false);
}

bool CUICellItem::EqualTo(CUICellItem* itm) { return (m_grid_size.x == itm->GetGridSize().x) && (m_grid_size.y == itm->GetGridSize().y); }

u32 CUICellItem::ChildsCount() { return m_childs.size(); }

void CUICellItem::PushChild(CUICellItem* c)
{
    R_ASSERT(c->ChildsCount() == 0);
    VERIFY(this != c);
    m_childs.push_back(c);
    UpdateItemText();
}

CUICellItem* CUICellItem::PopChild(CUICellItem* needed)
{
    CUICellItem* itm = m_childs.back();
    m_childs.pop_back();

    if (needed)
    {
        if (itm != needed)
        {
            std::swap(itm->m_pData, needed->m_pData);
            std::swap(itm->m_section, needed->m_section);
        }
    }
    else
    {
        std::swap(itm->m_pData, m_pData);
        std::swap(itm->m_section, m_section);
    }
    UpdateItemText();
    R_ASSERT(itm->ChildsCount() == 0);
    itm->SetOwnerList(nullptr);
    return itm;
}

bool CUICellItem::HasChild(CUICellItem* item) { return (m_childs.end() != std::find(m_childs.begin(), m_childs.end(), item)); }

void CUICellItem::UpdateItemText()
{
    if (ChildsCount())
    {
        string32 str;
        xr_sprintf(str, "x%d", ChildsCount() + 1);
        m_text->TextItemControl()->SetText(str);
        m_text->Show(true);
    }
    else
    {
        m_text->TextItemControl()->SetText("");
        m_text->Show(false);
    }
}

void CUICellItem::Mark(bool status) { m_cur_mark = status; }

void CUICellItem::SetCustomDraw(ICustomDrawCellItem* c)
{
    if (m_custom_draw)
        xr_delete(m_custom_draw);
    m_custom_draw = c;
}

// -------------------------------------------------------------------------------------------------

CUIDragItem::CUIDragItem(CUICellItem* parent)
{
    m_custom_draw = nullptr;
    m_back_list = nullptr;
    m_pParent = parent;
    AttachChild(&m_static);
    Device.seqRender.Add(this, REG_PRIORITY_LOW - 5000);
    Device.seqFrame.Add(this, REG_PRIORITY_LOW - 5000);
    VERIFY(m_pParent->GetMessageTarget());
}

CUIDragItem::~CUIDragItem()
{
    Device.seqRender.Remove(this);
    Device.seqFrame.Remove(this);
    delete_data(m_custom_draw);
}

void CUIDragItem::SetCustomDraw(ICustomDrawDragItem* c)
{
    if (m_custom_draw)
        xr_delete(m_custom_draw);
    m_custom_draw = c;
}

void CUIDragItem::Init(const ui_shader& sh, const Frect& rect, const Frect& text_rect)
{
    SetWndRect(rect);
    m_static.SetShader(sh);
    m_static.SetTextureRect(text_rect);
    m_static.SetWndPos(Fvector2().set(0.0f, 0.0f));
    m_static.SetWndSize(GetWndSize());
    m_static.TextureOn();
    m_static.SetTextureColor(color_rgba(255, 255, 255, 170));
    m_static.SetStretchTexture(true);
    m_pos_offset.sub(rect.lt, GetUICursor().GetCursorPosition());
}

bool CUIDragItem::OnMouseAction(float x, float y, EUIMessages mouse_action)
{
    if (mouse_action == WINDOW_LBUTTON_UP)
    {
        m_pParent->GetMessageTarget()->SendMessage(m_pParent, DRAG_DROP_ITEM_DROP, nullptr);
        return true;
    }
    return false;
}

void CUIDragItem::OnRender() { Draw(); }

void CUIDragItem::OnFrame() { Update(); }

void CUIDragItem::Draw()
{
    Fvector2 tmp;
    tmp.sub(GetWndPos(), GetUICursor().GetCursorPosition());
    tmp.sub(m_pos_offset);
    tmp.mul(-1.0f);
    MoveWndDelta(tmp);
    inherited::Draw();
    if (m_custom_draw)
        m_custom_draw->OnDraw(this);
}

void CUIDragItem::SetBackList(CUIDragDropListEx* l)
{
    if (m_back_list)
        m_back_list->OnDragEvent(this, false);

    m_back_list = l;

    if (m_back_list)
        l->OnDragEvent(this, true);
}

Fvector2 CUIDragItem::GetPosition() { return Fvector2().add(m_pos_offset, GetUICursor().GetCursorPosition()); }
