#include "stdafx.h"
#include "UICellItem.h"
#include "../xr_level_controller.h"
#include "..\..\xr_3da\xr_input.h"
#include "../HUDManager.h"
#include "../level.h"
#include "../object_broker.h"
#include "UIDragDropListEx.h"
#include "../WeaponMagazinedWGrenade.h"
#include "UIProgressBar.h"
#include "UIXmlInit.h"
#include "UIInventoryWnd.h"
#include "../Weapon.h"
#include "../CustomOutfit.h"
#include "UICellCustomItems.h"
#include "UIModel.h"
#include "UIInventoryUtilities.h"
#include "UICursor.h"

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
    // HUD icons can be attached after their parent's Update: select the model (and hide 2D addons) before the first Draw.
    Update();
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

    // a grid cell is INV_GRID_WIDTH x kx wide and INV_GRID_HEIGHT high (as in the inventory), scaled to fit the parent
    const float kx = UI()->get_current_kx();
    float scale = std::min(parent->GetWidth() / (INV_GRID_WIDTH * kx * gs.x), parent->GetHeight() / (INV_GRID_HEIGHT * static_cast<float>(gs.y)));
    if (m_icon_max_scale > 0.f)
        scale = std::min(scale, m_icon_max_scale);
    scale = std::max(scale, 0.01f);

    const Fvector2 cell_size{INV_GRID_WIDTH * kx * scale, INV_GRID_HEIGHT * scale};
    SetWndSize(Fvector2().set(cell_size.x * gs.x, cell_size.y * gs.y));
    SetWndPos(Fvector2().set((parent->GetWidth() - GetWidth()) / 2, (parent->GetHeight() - GetHeight()) / 2));

    // the children laid out by the cell size again (a weapon's addon icons)
    LayoutCell(cell_size, vertical);
}

bool CUICellItem::HoverTest()
{
    if (CUIDragDropListEx::m_drag_item || !IsShown())
        return false;
    Frect r;
    GetAbsoluteRect(r);
    const Fvector2 cursor = GetUICursor()->GetCursorPosition();
    return !!r.in(cursor.x, cursor.y);
}

void CUICellItem::DrawIconHighlight()
{
    const int state = HighlightState();
    if (state < 0)
        return;
    // a 3D icon shows its highlight as an outline: the background only for a state without one
    if (GetModel() && cell_icons().outlines[state].set)
        return;

    // the list's cell texture of the state (CUICellContainer::CellTextureType: cursor hover, armament, untradable, equipped), one per grid cell
    constexpr u32 tex_of_state[]{1, 3, 4, 2};
    constexpr float tx{0.125f};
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
    UI()->ClientToScreenScaled(lt, r.x1, r.y1);
    UI()->ClientToScreenScaled(len, r.width() / gs.x, r.height() / gs.y);

    UIRender->StartPrimitive(gs.x * gs.y * 6, IUIRender::ptTriList, UI()->m_currentPointType);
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
    if (m_select_equipped)
        return 3;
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
        // static in a cell: no animation, no turning per second (a turning icon would render every frame); the outline mask from the start
        m.SetAnimated(false);
        m.SetRotationPerFrame(Fvector{});
        m.SetOutline(0, 0.f, 1.f);
        m.OrientIcon(static_cast<float>(m_grid_size.x), static_cast<float>(m_grid_size.y), cfg.tilt, vertical);
        m_icon3d_vertical = vertical;
        // the cells' own scale on top of the model's (ui3d_icon_scale, every view of the model): the item's ui3d_cell_scale
        m_icon3d_base_scale = m.GetScale();
        m_icon3d_cell_scale = ui3d_icon_fixes::cell_scale(section);
    }
    else if (vertical != m_icon3d_vertical)
    {
        m.OrientIcon(static_cast<float>(m_grid_size.x), static_cast<float>(m_grid_size.y), cfg.tilt, vertical);
        m_icon3d_vertical = vertical;
    }

    // the size in the cell: the model's scale x the item's ui3d_cell_scale x console ui3d_cell_icons_scale (a change: a new tile)
    const float scale = m_icon3d_base_scale * m_icon3d_cell_scale * g_ui3d_cell_icons_scale;
    if (!fsimilar(m.GetScale(), scale))
        m.SetScale(scale);

    // the outline of the highlight state, else the default one (changes cost nothing: the tile keeps its mask)
    const int state = HighlightState();
    const auto& o = state >= 0 && cfg.outlines[state].set ? cfg.outlines[state] : cfg.def;
    m.SetOutline(o.color, o.width, o.softness);

    // the cell under the cursor: the editor's "follow the hovered icon" (embedded_editor_ui3d)
    if (m_icon_only ? m_hovered : m_selected)
        m.MarkHovered();
}

CUICellItem* CUICellItem::m_mouse_selected_item = nullptr;

CUICellItem::CUICellItem()
{
    m_pParentList = NULL;
    m_pData = NULL;
    m_b_already_drawn = false;
    SetAccelerator(0);
    if (Core.Features.test(xrCore::Feature::show_inv_item_condition))
    {
        m_text = NULL;
        m_pConditionState = NULL;
        m_condition_auto_width = false;
        init();
    }
    m_selected = false;
    m_select_armament = false;
    m_select_equipped = false;
    m_select_untradable = false;
}

CUICellItem::~CUICellItem()
{
    delete_data(m_childs);
}

void CUICellItem::Draw()
{
    m_b_already_drawn = true;
    // outside a list (a list draws its cells' backgrounds): the cell's own highlight behind the icon
    if (!m_pParentList)
        DrawIconHighlight();
    inherited::Draw();
};

bool CUICellItem::OnMouse(float x, float y, EUIMessages mouse_action)
{
    if (mouse_action == WINDOW_LBUTTON_DOWN)
    {
        // GetMessageTarget()->SendMessage( this, DRAG_DROP_ITEM_LBUTTON_CLICK, NULL );
        GetMessageTarget()->SendMessage(this, DRAG_DROP_ITEM_SELECTED, NULL);
        m_mouse_selected_item = this;
        return false;
    }
    else if (mouse_action == WINDOW_MOUSE_MOVE)
    {
        if (pInput->iGetAsyncKeyState(MOUSE_1) && m_mouse_selected_item && m_mouse_selected_item == this)
        {
            if (pInput->iGetAsyncKeyState(MOUSE_1, true))
                GetMessageTarget()->SendMessage(this, DRAG_DROP_ITEM_DRAG, NULL);
            return true;
        }
    }
    else if (mouse_action == WINDOW_LBUTTON_DB_CLICK)
    {
        GetMessageTarget()->SendMessage(this, DRAG_DROP_ITEM_DB_CLICK, NULL);
        return true;
    }
    else if (mouse_action == WINDOW_RBUTTON_DOWN)
    {
        GetMessageTarget()->SendMessage(this, DRAG_DROP_ITEM_RBUTTON_CLICK, NULL);
        return true;
    }

    m_mouse_selected_item = NULL;
    return false;
};

bool CUICellItem::OnKeyboard(int dik, EUIMessages keyboard_action)
{
    if (WINDOW_KEY_PRESSED == keyboard_action)
    {
        if (GetAccelerator() == dik)
        {
            GetMessageTarget()->SendMessage(this, DRAG_DROP_ITEM_DB_CLICK, NULL);
            return true;
        }
    }
    return inherited::OnKeyboard(dik, keyboard_action);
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
        t2 = r.height() * UI()->get_current_kx();

        Fvector2 cp = GetUICursor()->GetCursorPosition();

        r.x1 = (cp.x - t2 / 2.0f);
        r.y1 = (cp.y - t1 / 2.0f);
        r.x2 = r.x1 + t2;
        r.y2 = r.y1 + t1;
    }
    tmp->Init(GetShader(), r, GetUIStaticItem().GetOriginalRect());
    return tmp;
}

void CUICellItem::SetOwnerList(CUIDragDropListEx* p) { m_pParentList = p; }

bool CUICellItem::EqualTo(CUICellItem* itm) { return (m_grid_size.x == itm->GetGridSize().x) && (m_grid_size.y == itm->GetGridSize().y); }

u32 CUICellItem::ChildsCount() { return m_childs.size(); }

void CUICellItem::PushChild(CUICellItem* c)
{
    R_ASSERT(c->ChildsCount() == 0);
    R_ASSERT(!c->GetParent());
    R_ASSERT(this != c);

    m_childs.push_back(c);
    UpdateItemText();
}

CUICellItem* CUICellItem::PopChild()
{
    CUICellItem* itm = m_childs.back();
    m_childs.pop_back();
    std::swap(itm->m_pData, m_pData);
    std::swap(itm->m_section, m_section);

    UpdateItemText();

    R_ASSERT(itm->ChildsCount() == 0);
    R_ASSERT(!itm->GetParent());
    R_ASSERT(this != itm);
 
    itm->SetOwnerList(nullptr);
    itm->SetParent(nullptr);

    return itm;
}

bool CUICellItem::HasChild(CUICellItem* item) { return (m_childs.end() != std::find(m_childs.begin(), m_childs.end(), item)); }

void CUICellItem::UpdateItemText()
{
    string32 str;
    if (Core.Features.test(xrCore::Feature::show_inv_item_condition))
    {
        if (ChildsCount())
        {
            sprintf_s(str, "x%d", ChildsCount() + 1);
            m_text->SetText(str);
            m_text->Show(true);
        }
        else
        {
            sprintf_s(str, "");
            m_text->Show(false);
        }
    }
    else
    {
        if (ChildsCount())
            sprintf_s(str, "x%d", ChildsCount() + 1);
        else
            sprintf_s(str, "");

        SetText(str);
    }
}

void CUICellItem::init()
{
    static CUIXml uiXml;
    static bool is_xml_ready = false;
    if (!is_xml_ready)
    {
        bool xml_result = uiXml.Init(CONFIG_PATH, UI_PATH, "inventory_new.xml");
        R_ASSERT3(xml_result, "file parsing error ", uiXml.m_xml_file_name);
        is_xml_ready = true;
    }

    m_text = xr_new<CUIStatic>();
    m_text->SetAutoDelete(true);
    AttachChild(m_text);
    CUIXmlInit::InitStatic(uiXml, "cell_item_text", 0, m_text);
    m_text->Show(false);

    m_pConditionState = xr_new<CUIProgressBar>();
    m_pConditionState->SetAutoDelete(true);
    AttachChild(m_pConditionState);
    CUIXmlInit::InitProgressBar(uiXml, "condition_progess_bar", 0, m_pConditionState);
    m_pConditionState->Show(true);
}

void CUICellItem::UpdateConditionProgressBar()
{
    if (m_pData && m_pParentList && m_pParentList->GetConditionProgBarVisibility())
    {
        PIItem itm = (PIItem)m_pData;
        CWeapon* pWeapon = smart_cast<CWeapon*>(itm);
        CCustomOutfit* pOutfit = smart_cast<CCustomOutfit*>(itm);

        if (pWeapon || pOutfit || itm->GetInvShowCondition())
        {
            Ivector2 itm_grid_size = GetGridSize();
            if (m_pParentList->GetVerticalPlacement())
                std::swap(itm_grid_size.x, itm_grid_size.y);

            const Ivector2& cell_size = m_pParentList->CellSize();
            const Ivector2& cell_space = m_pParentList->CellsSpacing();
            float x = 1.f;
            if (m_condition_auto_width || fis_zero(m_pConditionState->GetWidth()))
            {
                x = 2.f;
                m_pConditionState->SetWidth((float)cell_size.x - 4.f);
                m_condition_auto_width = true;
            }
            else
                m_condition_auto_width = false;
            float y = itm_grid_size.y * (cell_size.y + cell_space.y) - m_pConditionState->GetHeight() - 2.f;
            m_pConditionState->SetWndPos({x, y});
            m_pConditionState->SetProgressPos(itm->GetCondition() * 100.0f);
            m_pConditionState->Show(true);
            return;
        }
    }
    m_pConditionState->Show(false);
}

CUIDragItem::CUIDragItem(CUICellItem* parent)
{
    m_back_list = NULL;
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
}

void CUIDragItem::Init(const ui_shader& sh, const Frect& rect, const Frect& text_rect)
{
    SetWndRect(rect);
    m_static.SetShader(sh);
    m_static.SetOriginalRect(text_rect);
    m_static.SetWndPos(0.0f, 0.0f);
    m_static.SetWndSize(GetWndSize());
    m_static.TextureAvailable(true);
    m_static.TextureOn();
    m_static.SetColor(color_rgba(255, 255, 255, 170));
    m_static.SetStretchTexture(true);
    m_pos_offset.sub(rect.lt, GetUICursor()->GetCursorPosition());
}

bool CUIDragItem::OnMouse(float x, float y, EUIMessages mouse_action)
{
    if (mouse_action == WINDOW_LBUTTON_UP)
    {
        m_pParent->GetMessageTarget()->SendMessage(m_pParent, DRAG_DROP_ITEM_DROP, NULL);
        return true;
    }
    return false;
}

void CUIDragItem::OnRender() { Draw(); }

void CUIDragItem::OnFrame() { Update(); }

void CUIDragItem::Draw()
{
    Fvector2 tmp;
    tmp.sub(GetWndPos(), GetUICursor()->GetCursorPosition());
    tmp.sub(m_pos_offset);
    tmp.mul(-1.0f);
    MoveWndDelta(tmp);
    UI()->PushScissor(UI()->ScreenRect(), true);

    inherited::Draw();

    UI()->PopScissor();
}

void CUIDragItem::SetBackList(CUIDragDropListEx* l)
{
    if (m_back_list != l)
    {
        m_back_list = l;
    }
}

Fvector2 CUIDragItem::GetPosition() { return Fvector2().add(m_pos_offset, GetUICursor()->GetCursorPosition()); }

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
    m_b_already_drawn = false;
}

void CUICellItem::ColorizeItems(std::initializer_list<CUIDragDropListEx*> args)
{
    auto inventoryitem = static_cast<CInventoryItem*>(this->m_pData);
    if (!inventoryitem)
        return;

    static const bool colorize_ammo = Core.Features.test(xrCore::Feature::colorize_ammo);

    if (inventoryitem->m_cell_item)
        inventoryitem->m_cell_item->SetClrLightAnim(NULL);

    auto ProcessColorize = [](CUICellItem* Itm, u32 Clr) {
        if (Itm->Is3DIcon() && !cell_settings_db::get().Colorize3DIcons)
            Clr = 0xffffffff;

        Itm->SetTextureColor(Clr);
        if (auto WpnCell = smart_cast<CUIWeaponCellItem*>(Itm))
            for (auto* Child : WpnCell->m_addons)
                if (Child)
                    Child->SetTextureColor(Clr);
    };

    for (auto* DdListEx : args)
    {
        if (!DdListEx)
            continue;
        DdListEx->clear_select_armament();
        if (!colorize_ammo)
            continue;
        for (u32 i = 0, item_count = DdListEx->ItemsCount(); i < item_count; ++i)
        {
            CUICellItem* CellItem = DdListEx->GetItemIdx(i);
            if (CellItem->GetTextureColor() == cell_settings_db::get().ClrAmmo)
            {
                if (CellItem->m_select_untradable)
                    ProcessColorize(CellItem, cell_settings_db::get().ClrUntradable);
                else if (CellItem->m_select_equipped)
                    ProcessColorize(CellItem, cell_settings_db::get().ClrEquipped);
                else
                    ProcessColorize(CellItem, 0xffffffff);
            }
        }
    }

    xr_vector<shared_str> ColorizeSects;

    auto WpnScanner = [&ColorizeSects](CWeaponMagazined* Wpn) {
        ColorizeSects.clear();

        std::copy(Wpn->m_ammoTypes.begin(), Wpn->m_ammoTypes.end(), std::back_inserter(ColorizeSects));
        if (auto WpnGl = smart_cast<CWeaponMagazinedWGrenade*>(Wpn); WpnGl && WpnGl->IsGrenadeLauncherAttached())
            std::copy(WpnGl->m_ammoTypes2.begin(), WpnGl->m_ammoTypes2.end(), std::back_inserter(ColorizeSects));
        if (Wpn->SilencerAttachable())
            ColorizeSects.push_back(Wpn->GetSilencerName());
        if (Wpn->ScopeAttachable())
            ColorizeSects.push_back(Wpn->GetScopeName());
        if (Wpn->GrenadeLauncherAttachable())
            ColorizeSects.push_back(Wpn->GetGrenadeLauncherName());
        std::copy(Wpn->m_highlightAddons.begin(), Wpn->m_highlightAddons.end(), std::back_inserter(ColorizeSects));
    };

    auto ColorizeAmmoAddons = [&] {
        for (auto* DdListEx : args)
        {
            if (!DdListEx)
                continue;
            for (u32 i = 0, item_count = DdListEx->ItemsCount(); i < item_count; ++i)
            {
                CUICellItem* CellItem = DdListEx->GetItemIdx(i);
                auto invitem = static_cast<CInventoryItem*>(CellItem->m_pData);
                if (invitem && std::find(ColorizeSects.begin(), ColorizeSects.end(), invitem->object().cNameSect()) != ColorizeSects.end())
                {
                    CellItem->m_select_armament = true;
                    if (colorize_ammo)
                        ProcessColorize(CellItem, cell_settings_db::get().ClrAmmo);
                }
            }
        }
    };

    auto ColorizeWeapons = [&](const shared_str& Sect) {
        for (auto* DdListEx : args)
        {
            if (!DdListEx)
                continue;
            for (u32 i = 0, item_count = DdListEx->ItemsCount(); i < item_count; ++i)
            {
                CUICellItem* CellItem = DdListEx->GetItemIdx(i);
                auto invitem = static_cast<CInventoryItem*>(CellItem->m_pData);
                if (invitem)
                {
                    if (auto Wpn = smart_cast<CWeaponMagazined*>(invitem))
                    {
                        WpnScanner(Wpn);
                        if (std::find(ColorizeSects.begin(), ColorizeSects.end(), Sect) != ColorizeSects.end())
                        {
                            CellItem->m_select_armament = true;
                            if (colorize_ammo)
                                ProcessColorize(CellItem, cell_settings_db::get().ClrAmmo);
                        }
                    }
                }
            }
        }
    };

    //Подкраска выбранного предмета
    if (colorize_ammo && this->m_select_armament)
        ProcessColorize(this, cell_settings_db::get().ClrAmmo);

    if (auto Wpn = smart_cast<CWeaponMagazined*>(inventoryitem))
    {
        WpnScanner(Wpn);
        ColorizeAmmoAddons();
    }
    else
    { //Надо подумать, какое условие тут сделать. Аддоны например, могут быть не именно аддонами, а фейк-предметами, например. Лушчше наверно вообще без каких-либо условий.
        ColorizeWeapons(inventoryitem->object().cNameSect());
    }
}
