#include "stdafx.h"
#include "UICellCustomItems.h"
#include "UIInventoryUtilities.h"
#include "../Weapon.h"
#include "UIDragDropListEx.h"

#include "../game_object_space.h"
#include "../script_callback_ex.h"
#include "../script_game_object.h"
#include "../Actor.h"
#include "UIInventoryWnd.h"
#include "UICursor.h"
#include "UIModel.h"
#include "../../Include/xrRender/Kinematics.h"
#include "../../xr_3da/vismask.h"

#define INV_GRID_WIDTHF 50.0f
#define INV_GRID_HEIGHTF 50.0f

namespace
{
// the icons made of an item, not bound to it (create_icon_cell_item): they forget it when it is destroyed (ForgetItem)
xr_set<CUIInventoryCellItem*> g_icon_cells;
} // namespace

CUIInventoryCellItem::CUIInventoryCellItem(CInventoryItem* itm, const bool bind)
{
    m_pData = (void*)itm;
    m_bound = bind;
    if (bind)
        itm->m_cell_item = this;
    else
        g_icon_cells.insert(this);

    m_section = itm->object().cNameSect();
    m_icon_params = itm->m_icon_params;
    m_icon_params.set_shader(this);

    m_grid_size.set(itm->GetGridWidth(), itm->GetGridHeight());
    b_auto_drag_childs = true;
}

CUIInventoryCellItem::CUIInventoryCellItem(const shared_str& section)
{
    m_pData = nullptr;
    m_section = section;
    m_icon_params.Load(section);
    m_icon_params.set_shader(this);

    m_grid_size.set(iFloor(m_icon_params.grid_width + .5f), iFloor(m_icon_params.grid_height + .5f));
    b_auto_drag_childs = true;
}

void CUIInventoryCellItem::ForgetItem(const CInventoryItem* itm)
{
    for (CUIInventoryCellItem* cell : g_icon_cells)
        if (cell->m_pData == itm)
            cell->ForgetObject();
}

bool CUIInventoryCellItem::EqualTo(CUICellItem* itm)
{
    CUIInventoryCellItem* ci = smart_cast<CUIInventoryCellItem*>(itm);
    if (!ci)
        return false;

    auto item1 = (CInventoryItem*)m_pData;
    auto item2 = (CInventoryItem*)itm->m_pData;
    if (!item1 || !item2)
        return false;

    if (item1->m_always_ungroupable || item2->m_always_ungroupable)
        return false;
    if (item1->m_flags.test(CInventoryItem::FIUngroupable) || item2->m_flags.test(CInventoryItem::FIUngroupable))
        return false;

    g_actor->callback(GameObject::eUIGroupItems)(item1->object().lua_game_object(), item2->object().lua_game_object());

    auto fl1 = item1->m_flags;
    auto fl2 = item2->m_flags;

    item1->m_flags.set(CInventoryItem::FIUngroupable, false);
    item2->m_flags.set(CInventoryItem::FIUngroupable, false);

    if (fl1.test(CInventoryItem::FIUngroupable) || fl2.test(CInventoryItem::FIUngroupable))
        return false;

    return (fsimilar(object()->GetCondition(), ci->object()->GetCondition(), 0.01f) && (object()->object().cNameSect() == ci->object()->object().cNameSect()));
}

CUIInventoryCellItem::~CUIInventoryCellItem()
{
    g_icon_cells.erase(this);
    if (auto item = object(); item && item->m_cell_item == this)
        item->m_cell_item = NULL;
}

void CUIInventoryCellItem::OnFocusReceive()
{
    // an icon outside the inventory (or a cell of no item): not the inventory's focus (slot highlight, the cell focus callback)
    if (IsIconOnly() || !object() || !OwnerList())
    {
        inherited::OnFocusReceive();
        return;
    }

    m_selected = true;

    if (auto InvWnd = smart_cast<CUIInventoryWnd*>(this->OwnerList()->GetTop()))
    {
        InvWnd->HideSlotsHighlight();
        InvWnd->ShowSlotsHighlight(object());
    }

    inherited::OnFocusReceive();

    if (object()->object().m_spawned)
    {
        auto script_obj = object()->object().lua_game_object();
        g_actor->callback(GameObject::eCellItemFocus)(script_obj);
    }
}

void CUIInventoryCellItem::OnFocusLost()
{
    if (IsIconOnly() || !object() || !OwnerList())
    {
        inherited::OnFocusLost();
        return;
    }

    m_selected = false;

    if (auto InvWnd = smart_cast<CUIInventoryWnd*>(this->OwnerList()->GetTop()))
    {
        auto CellPos = this->m_pParentList->m_container->PickCell(GetUICursor()->GetCursorPosition());
        if (!this->m_pParentList->m_container->ValidCell(CellPos) || this->m_pParentList->m_container->GetCellAt(CellPos).Empty())
            InvWnd->HideSlotsHighlight();
    }

    inherited::OnFocusLost();

    if (object()->object().m_spawned)
    {
        auto script_obj = object()->object().lua_game_object();
        g_actor->callback(GameObject::eCellItemFocusLost)(script_obj);
    }
}

bool CUIInventoryCellItem::OnMouse(float x, float y, EUIMessages action)
{
    bool r = inherited::OnMouse(x, y, action);

    if (object() && g_actor)
        g_actor->callback(GameObject::eOnCellItemMouse)(object()->object().lua_game_object(), x, y, action);

    return r;
}

CUIDragItem* CUIInventoryCellItem::CreateDragItem()
{
    CUIDragItem* i = inherited::CreateDragItem();
    CUIStatic* s = NULL;
    if (!b_auto_drag_childs)
        return i;

    for (auto it = this->m_ChildWndList.begin(); it != this->m_ChildWndList.end(); ++it)
    {
        if (auto s_child = smart_cast<CUIStatic*>(*it))
        {
            if (Core.Features.test(xrCore::Feature::show_inv_item_condition))
                if (s_child == m_text)
                    continue;

            s = xr_new<CUIStatic>();
            s->SetAutoDelete(true);
            if (s_child->GetShader())
                s->SetShader(s_child->GetShader());

            s->SetWndRect(s_child->GetWndRect());
            s->SetOriginalRect(s_child->GetOriginalRect());

            s->SetStretchTexture(s_child->GetStretchTexture());
            s->SetText(s_child->GetText());

            if (auto text = s_child->GetTextureName())
                s->InitTextureEx(text, s_child->GetShaderName());

            s->SetColor(i->wnd()->GetColor());
            s->SetHeading(i->wnd()->Heading());
            i->wnd()->AttachChild(s);
        }
    }

    return i;
}

void CUIInventoryCellItem::Update()
{
    inherited::Update();
    if (Core.Features.test(xrCore::Feature::show_inv_item_condition))
        UpdateConditionProgressBar();
}

CUIAmmoCellItem::CUIAmmoCellItem(CWeaponAmmo* itm, const bool bind) : inherited(itm, bind) {}

CUIAmmoCellItem::CUIAmmoCellItem(const shared_str& section) : inherited(section) {}

bool CUIAmmoCellItem::EqualTo(CUICellItem* itm)
{
    if (!inherited::EqualTo(itm))
        return false;

    CUIAmmoCellItem* ci = smart_cast<CUIAmmoCellItem*>(itm);
    if (!ci || !object() || !ci->object())
        return false;

    return ((object()->cNameSect() == ci->object()->cNameSect()));
}

void CUIAmmoCellItem::Update()
{
    inherited::Update();
    UpdateItemText();
}

void CUIAmmoCellItem::UpdateItemText()
{
    {
        u16 total{};
        if (auto* curr_obj = object())
            total = curr_obj->m_boxCurr;

        for (auto* child : m_childs)
            if (auto* _child_obj = smart_cast<CUIAmmoCellItem*>(child))
                if (auto* child_obj = _child_obj->object())
                    total += child_obj->m_boxCurr;

        string32 str;
        // a cell of a section (no object): no count
        if (!object() && m_childs.empty())
            str[0] = 0;
        else
            sprintf_s(str, "%d", total);

        if (Core.Features.test(xrCore::Feature::show_inv_item_condition))
        {
            m_text->SetText(str);
            m_text->Show(true);
        }
        else
            SetText(str);
    }
}

CUIWeaponCellItem::CUIWeaponCellItem(CWeapon* itm, const bool bind) : inherited(itm, bind)
{
    b_auto_drag_childs = false;
    m_addons[eSilencer] = NULL;
    m_addons[eScope] = NULL;
    m_addons[eLauncher] = NULL;

    m_cell_size.set(INV_GRID_WIDTHF, INV_GRID_HEIGHTF);

    if (itm->SilencerAttachable())
    {
        m_addon_names[eSilencer] = itm->GetSilencerName();
        m_addon_offset[eSilencer].set(object()->GetSilencerX(), object()->GetSilencerY());
    }

    if (itm->ScopeAttachable())
    {
        m_addon_names[eScope] = itm->GetScopeName();
        m_addon_offset[eScope].set(object()->GetScopeX(), object()->GetScopeY());
    }

    if (itm->GrenadeLauncherAttachable())
    {
        m_addon_names[eLauncher] = itm->GetGrenadeLauncherName();
        m_addon_offset[eLauncher].set(object()->GetGrenadeLauncherX(), object()->GetGrenadeLauncherY());
    }
}

CUIWeaponCellItem::CUIWeaponCellItem(const shared_str& section) : inherited(section)
{
    b_auto_drag_childs = false;
    m_addons[eSilencer] = NULL;
    m_addons[eScope] = NULL;
    m_addons[eLauncher] = NULL;

    m_cell_size.set(INV_GRID_WIDTHF, INV_GRID_HEIGHTF);

    InitAddonsFromSection(section);
}

void CUIWeaponCellItem::InitAddonsFromSection(const shared_str& section)
{
    // as CWeapon::Load: an attachable addon (*_status = 2) has its name and icon offset in the section
    struct addon_lines
    {
        eAddonType type;
        LPCSTR status, name, x, y;
    };
    constexpr addon_lines addons[]{{eSilencer, "silencer_status", "silencer_name", "silencer_x", "silencer_y"},
                                   {eScope, "scope_status", "scope_name", "scope_x", "scope_y"},
                                   {eLauncher, "grenade_launcher_status", "grenade_launcher_name", "grenade_launcher_x", "grenade_launcher_y"}};
    for (const auto& a : addons)
    {
        if (READ_IF_EXISTS(pSettings, r_s32, section, a.status, 0) != ALife::eAddonAttachable || !pSettings->line_exist(section, a.name))
            continue;
        m_addon_names[a.type] = pSettings->r_string(section, a.name);
        m_addon_offset[a.type].set(READ_IF_EXISTS(pSettings, r_float, section, a.x, 0.f), READ_IF_EXISTS(pSettings, r_float, section, a.y, 0.f));
    }
}

#include "../object_broker.h"
CUIWeaponCellItem::~CUIWeaponCellItem() {}

const shared_str& CUIWeaponCellItem::AddonName(eAddonType t)
{
    // the object's scope may be another of its scope_names
    if (t == eScope && object())
        return object()->GetScopeName();
    return m_addon_names[t];
}

bool CUIWeaponCellItem::is_scope()
{
    if (auto* w = object())
        return w->ScopeAttachable() && w->IsScopeAttached();
    return m_params.is_scope && m_addon_names[eScope].size();
}

bool CUIWeaponCellItem::is_silencer()
{
    if (auto* w = object())
        return w->SilencerAttachable() && w->IsSilencerAttached();
    return m_params.is_silencer && m_addon_names[eSilencer].size();
}

bool CUIWeaponCellItem::is_launcher()
{
    if (auto* w = object())
        return w->GrenadeLauncherAttachable() && w->IsGrenadeLauncherAttached();
    return m_params.is_launcher && m_addon_names[eLauncher].size();
}

void CUIWeaponCellItem::CreateIcon(eAddonType t, CIconParams& params)
{
    if (GetIcon(t))
        return;
    m_addons[t] = xr_new<CUIStatic>();
    m_addons[t]->SetAutoDelete(true);
    AttachChild(m_addons[t]);
    params.set_shader(m_addons[t]);
    // the cell's colour (an icon's transparency: the pick up icon)
    m_addons[t]->SetTextureColor(GetTextureColor());
}

void CUIWeaponCellItem::DestroyIcon(eAddonType t)
{
    DetachChild(m_addons[t]);
    m_addons[t] = NULL;
}

CUIStatic* CUIWeaponCellItem::GetIcon(eAddonType t) { return m_addons[t]; }

void CUIWeaponCellItem::UpdateAddon(eAddonType t, const bool attached, const bool reinit)
{
    if (attached)
    {
        if (!GetIcon(t) || reinit)
        {
            CIconParams params(AddonName(t));
            CreateIcon(t, params);
            InitAddon(GetIcon(t), params, m_addon_offset[t], Heading());
        }
    }
    else if (m_addons[t])
        DestroyIcon(t);
}

void CUIWeaponCellItem::Update()
{
    bool b = Heading();
    inherited::Update();
    bool bForceReInitAddons = (b != Heading());

    // the object's addons kept in the params: a script reads them, and a forgotten item (destroyed) keeps showing them
    if (object())
    {
        m_params.is_scope = is_scope();
        m_params.is_silencer = is_silencer();
        m_params.is_launcher = is_launcher();
    }

    UpdateAddon(eSilencer, is_silencer(), bForceReInitAddons);
    UpdateAddon(eScope, is_scope(), bForceReInitAddons);
    UpdateAddon(eLauncher, is_launcher(), bForceReInitAddons);

    // a 3D icon: the model shows the weapon with its addons; the addon icons hidden
    const bool model = GetModel() != nullptr;
    for (CUIStatic* addon : m_addons)
        if (addon)
            addon->Show(!model);
}

void CUIWeaponCellItem::Setup3DModel(CUIModel& m)
{
    // the world model with the attached addons and its visual's bone state (addons, magazine) as the object has them; a cell of a section
    // (or a forgotten item): the addon flags only
    const shared_str scope = is_scope() ? AddonName(eScope) : shared_str{};
    m.SetWeaponItem(m_section.c_str(), scope.size() ? scope.c_str() : "", is_silencer(), is_launcher());
    if (m.HasVisual() && object())
        m.CopyWeaponBones(PKinematics(object()->Visual()));
}

u64 CUIWeaponCellItem::Icon3DState()
{
    // the addons and the scope, and the object's bone state (an addon or the magazine shown or hidden)
    struct
    {
        u64 scope, bones[2];
        u32 flags;
    } s;
    std::memset(&s, 0, sizeof(s));
    s.flags = (is_scope() ? 1u : 0u) | (is_silencer() ? 2u : 0u) | (is_launcher() ? 4u : 0u);
    if (is_scope())
    {
        const shared_str& name = AddonName(eScope);
        s.scope = std::hash<std::string_view>{}(std::string_view{name.c_str(), name.size()});
    }
    if (object())
    {
        if (IKinematics* k = PKinematics(object()->Visual()))
        {
            const VisMask mask = k->LL_GetBonesVisible();
            s.bones[0] = mask._visimask.flags;
            s.bones[1] = mask._visimask_ex.flags;
        }
    }
    return std::hash<std::string_view>{}(std::string_view{reinterpret_cast<const char*>(&s), sizeof(s)});
}

void CUIWeaponCellItem::OnAfterChild(CUIDragDropListEx* parent_list)
{
    const Ivector2& cs = parent_list->CellSize();
    LayoutCell(Fvector2{(float)cs.x, (float)cs.y}, parent_list->GetVerticalPlacement());
}

void CUIWeaponCellItem::LayoutCell(const Fvector2& cell_size, const bool vertical)
{
    m_cell_size = cell_size;
    CUIStatic* s_silencer = is_silencer() ? GetIcon(eSilencer) : NULL;
    CUIStatic* s_scope = is_scope() ? GetIcon(eScope) : NULL;
    CUIStatic* s_launcher = is_launcher() ? GetIcon(eLauncher) : NULL;

    InitAllAddons(s_silencer, s_scope, s_launcher, vertical);
}

void CUIWeaponCellItem::InitAllAddons(CUIStatic* s_silencer, CUIStatic* s_scope, CUIStatic* s_launcher, bool b_vertical)
{
    CIconParams params;

    if (s_silencer)
    {
        params.Load(AddonName(eSilencer));
        params.set_shader(s_silencer);
        InitAddon(s_silencer, params, m_addon_offset[eSilencer], b_vertical);
    }
    if (s_scope)
    {
        params.Load(AddonName(eScope));
        params.set_shader(s_scope);
        InitAddon(s_scope, params, m_addon_offset[eScope], b_vertical);
    }
    if (s_launcher)
    {
        params.Load(AddonName(eLauncher));
        params.set_shader(s_launcher);
        InitAddon(s_launcher, params, m_addon_offset[eLauncher], b_vertical);
    }
}

void CUIWeaponCellItem::InitAddon(CUIStatic* s, CIconParams& params, Fvector2 addon_offset, bool b_rotate)
{
    Fvector2 base_scale;
    Fvector2 inventory_size;
    Fvector2 expected_size;
    static int method = 1;

    inventory_size.x = INV_GRID_WIDTHF * m_grid_size.x;
    inventory_size.y = INV_GRID_HEIGHTF * m_grid_size.y;

    expected_size.x = m_cell_size.x * m_grid_size.x; // vert: cell_size = 40x50, grid_size = 5x2
    expected_size.y = m_cell_size.y * m_grid_size.y;
    if (Heading())
    { // h = 250, w = 80, i.x = 300, i.y = 100
        if (1 == method)
        {
            expected_size.x = m_cell_size.y * m_grid_size.x;
            expected_size.y = m_cell_size.x * m_grid_size.y;
        }
        if (2 == method)
        {
            expected_size.x = m_cell_size.y * m_grid_size.y;
            expected_size.y = m_cell_size.x * m_grid_size.x;
        }

        base_scale.x = GetHeight() / inventory_size.x;
        base_scale.y = GetWidth() / inventory_size.y;
    }
    else
    {
        base_scale.x = GetWidth() / inventory_size.x;
        base_scale.y = GetHeight() / inventory_size.y;
    }

    if (method > 0)
    {
        base_scale.x = expected_size.x / inventory_size.x;
        base_scale.y = expected_size.y / inventory_size.y;
    }

    Fvector2 cell_size;
    cell_size.x = params.grid_width * INV_GRID_WIDTHF;
    cell_size.y = params.grid_height * INV_GRID_HEIGHTF;
    cell_size.mul(base_scale);

    if (b_rotate)
    {
        s->SetWndSize(Fvector2().set(cell_size.y, cell_size.x));
        Fvector2 new_offset;
        new_offset.x = addon_offset.y * base_scale.x;
        new_offset.y = GetHeight() - addon_offset.x * base_scale.x - cell_size.x;
        addon_offset = new_offset;
        addon_offset.x *= UI()->get_current_kx();
    }
    else
    {
        s->SetWndSize(cell_size);
        addon_offset.mul(base_scale);
    }
    s->SetWndPos(addon_offset);
    s->SetStretchTexture(true);

    s->EnableHeading(b_rotate);

    if (b_rotate)
    {
        s->SetHeading(GetHeading());
        Fvector2 offs;
        offs.set(0.0f, s->GetWndSize().y);
        s->SetHeadingPivot(Fvector2().set(0.0f, 0.0f), /*Fvector2().set(0.0f,0.0f)*/ offs, true);
    }

    s->SetWindowName("wpn_addon");
}

CUIStatic* MakeAddonStatic(CUIDragItem* i, CIconParams& params)
{
    CUIStatic* s = xr_new<CUIStatic>();
    params.set_shader(s);
    s->SetAutoDelete(true);
    s->SetColor(i->wnd()->GetColor());
    i->wnd()->AttachChild(s);
    return s;
}

CUIDragItem* CUIWeaponCellItem::CreateDragItem()
{
    // a 3D icon: the drag static shows the cell's tile (the model with its addons), no addon icons
    if (GetModel())
        return inherited::CreateDragItem();

    CUIDragItem* i = inherited::CreateDragItem();

    CIconParams params;

    CUIStatic* s_silencer = nullptr;
    CUIStatic* s_scope = nullptr;
    CUIStatic* s_launcher = nullptr;

    if (GetIcon(eSilencer))
    {
        params.Load(AddonName(eSilencer));
        s_silencer = MakeAddonStatic(i, params);
    }

    if (GetIcon(eScope))
    {
        params.Load(AddonName(eScope));
        s_scope = MakeAddonStatic(i, params);
    }

    if (GetIcon(eLauncher))
    {
        params.Load(AddonName(eLauncher));
        s_launcher = MakeAddonStatic(i, params);
    }

    /*
    CUIStatic* s_silencer = GetIcon(eSilencer) ? MakeAddonStatic(i, params) : NULL;
    CUIStatic* s_scope = GetIcon(eScope) ? MakeAddonStatic(i, params) : NULL;
    CUIStatic* s_launcher = GetIcon(eLauncher) ? MakeAddonStatic(i, params) : NULL;
    */

    if (Heading())
        m_cell_size.set(m_cell_size.y, m_cell_size.x); // swap before
    InitAllAddons(s_silencer, s_scope, s_launcher, false);
    if (Heading())
        m_cell_size.set(m_cell_size.y, m_cell_size.x); // swap after

    return i;
}

bool CUIWeaponCellItem::EqualTo(CUICellItem* itm)
{
    if (!inherited::EqualTo(itm))
        return false;

    CUIWeaponCellItem* ci = smart_cast<CUIWeaponCellItem*>(itm);
    if (!ci || !object() || !ci->object())
        return false;

    bool b_addons = ((object()->GetAddonsState() == ci->object()->GetAddonsState()));
    bool b_place = ((object()->m_eItemPlace == ci->object()->m_eItemPlace));

    return b_addons && b_place;
}
