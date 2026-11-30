#include "stdafx.h"
#include "UICellCustomItems.h"
#include "UIInventoryUtilities.h"
#include "../Weapon.h"
#include "UIDragDropListEx.h"
#include "UIProgressBar.h"
#include "UIModel.h"
#include "../../Include/xrRender/Kinematics.h"
#include "../../xr_3da/vismask.h"
#include "../game_object_space.h"
#include "../script_callback_ex.h"
#include "../script_game_object.h"
#include "../Actor.h"

namespace detail
{

struct is_helper_pred
{
    bool operator()(CUICellItem* child) { return child->IsHelper(); }

}; // struct is_helper_pred

} // namespace detail

namespace
{
// the icons made of an item (create_icon_cell_item): they forget it when it is destroyed (ForgetItem)
xr_set<CUIInventoryCellItem*> g_icon_cells;
} // namespace

CUIInventoryCellItem::CUIInventoryCellItem(CInventoryItem* itm, const bool icon)
{
    m_pData = (void*)itm;
    m_icon_of_item = icon;
    if (icon)
        g_icon_cells.insert(this);

    m_section = itm->object().cNameSect();
    m_icon_params = itm->m_icon_params;
    m_icon_params.set_shader(this);

    m_grid_size.set(itm->GetInvGridRect().rb);
}

CUIInventoryCellItem::CUIInventoryCellItem(const shared_str& section)
{
    m_pData = nullptr;
    m_section = section;
    m_icon_params.Load(section);
    m_icon_params.set_shader(this);

    m_grid_size.set(iFloor(m_icon_params.grid_width + .5f), iFloor(m_icon_params.grid_height + .5f));
}

CUIInventoryCellItem::~CUIInventoryCellItem()
{
    if (m_icon_of_item)
        g_icon_cells.erase(this);
}

void CUIInventoryCellItem::ForgetItem(const CInventoryItem* itm)
{
    for (CUIInventoryCellItem* cell : g_icon_cells)
        if (cell->m_pData == itm)
            cell->ForgetObject();
}

void CUIInventoryCellItem::OnFocusReceive()
{
    inherited::OnFocusReceive();

    // an icon outside the inventory: not the inventory's focus callback
    if (IsIconOnly())
        return;

    if (g_actor && object() && object()->object().spawned())
    {
        auto script_obj = object()->object().lua_game_object();
        g_actor->callback(GameObject::eCellItemFocus)(script_obj);
    }
}

void CUIInventoryCellItem::OnFocusLost()
{
    inherited::OnFocusLost();

    if (IsIconOnly())
        return;

    if (g_actor && object() && object()->object().spawned())
    {
        auto script_obj = object()->object().lua_game_object();
        g_actor->callback(GameObject::eCellItemFocusLost)(script_obj);
    }
}

bool CUIInventoryCellItem::OnMouseAction(float x, float y, EUIMessages action)
{
    const bool handled = inherited::OnMouseAction(x, y, action);

    if (!IsIconOnly() && g_actor && object() && object()->object().spawned())
    {
        g_actor->callback(GameObject::eOnCellItemMouse)(object()->object().lua_game_object(), x, y, action);
    }

    return handled;
}

bool CUIInventoryCellItem::EqualTo(CUICellItem* itm)
{
    CUIInventoryCellItem* ci = smart_cast<CUIInventoryCellItem*>(itm);
    if (!ci || !object() || !ci->object())
    {
        return false;
    }
    if (object()->object().cNameSect() != ci->object()->object().cNameSect())
    {
        return false;
    }
    if (!fsimilar(object()->GetCondition(), ci->object()->GetCondition(), 0.01f))
    {
        return false;
    }
    if (!object()->equal_upgrades(ci->object()->upgardes()))
    {
        return false;
    }
    return true;
}

bool CUIInventoryCellItem::IsHelperOrHasHelperChild() { return std::count_if(m_childs.begin(), m_childs.end(), detail::is_helper_pred()) > 0 || IsHelper(); }

CUIDragItem* CUIInventoryCellItem::CreateDragItem() { return IsHelperOrHasHelperChild() ? nullptr : inherited::CreateDragItem(); }

bool CUIInventoryCellItem::IsHelper() { return object() && object()->is_helper_item(); }

void CUIInventoryCellItem::SetIsHelper(bool is_helper)
{
    if (object())
        object()->set_is_helper(is_helper);
}

void CUIInventoryCellItem::Update()
{
    inherited::Update();
    UpdateItemText();

    u32 color = GetTextureColor();
    if (IsHelper() && !ChildsCount())
    {
        color = 0xbbbbbbbb;
    }
    else if (IsHelperOrHasHelperChild())
    {
        color = 0xffffffff;
    }

    SetTextureColor(color);
}

void CUIInventoryCellItem::UpdateItemText()
{
    const u32 helper_count = (u32)std::count_if(m_childs.begin(), m_childs.end(), detail::is_helper_pred()) + IsHelper() ? 1 : 0;

    const u32 count = ChildsCount() + 1 - helper_count;

    string32 str;

    if (count > 1 || helper_count)
    {
        xr_sprintf(str, "x%d", count);
        m_text->TextItemControl()->SetText(str);
        m_text->Show(true);
    }
    else
    {
        xr_sprintf(str, "");
        m_text->TextItemControl()->SetText(str);
        m_text->Show(false);
    }
}

CUICreatureCellItem::CUICreatureCellItem(const shared_str& section)
{
    m_section = section;
    const Fvector2 cell = READ_IF_EXISTS(pSettings, r_fvector2, section, "ui3d_icon_cell", (Fvector2{2.f, 1.f}));
    m_grid_size.set(iFloor(cell.x + .5f), iFloor(cell.y + .5f));
}

void CUICreatureCellItem::Setup3DModel(CUIModel& m) { setup_creature_model(m, m_section.c_str()); }

void setup_creature_model(CUIModel& m, LPCSTR section)
{
    m.SetFromSection(section);
    if (!m.HasVisual())
        return;

    if (!pSettings->line_exist(section, "ui3d_icon_rotation"))
        m.SetHPB(Fvector{PI + deg2rad(35.f), 0.f, 0.f}); // facing the camera, turned a little
    if (!pSettings->line_exist(section, "ui3d_icon_projection"))
        m.SetProjection(false, READ_IF_EXISTS(pSettings, r_float, section, "ui3d_icon_fov", 25.f));

    // the motion: the config's, else the monsters' stand_idle_0, else the model's first idle one
    shared_str motion = READ_IF_EXISTS(pSettings, r_string, section, "ui3d_icon_anim", "stand_idle_0");
    if (!m.HasAnimation(motion.c_str()))
    {
        motion = nullptr;
        for (u32 i = 0, count = m.GetAnimationCount(); i < count && !motion.size(); ++i)
            if (strstr(m.GetAnimationName(i), "idle"))
                motion = m.GetAnimationName(i);
    }
    if (motion.size())
        m.PlayAnimation(motion.c_str(), true, 0.f, 1.f);
    else
        m.SetAnimated(true); // the motion ModelSet started
}

CUIAmmoCellItem::CUIAmmoCellItem(CWeaponAmmo* itm, const bool icon) : inherited(itm, icon) {}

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

CUIDragItem* CUIAmmoCellItem::CreateDragItem() { return IsHelper() ? nullptr : inherited::CreateDragItem(); }

u32 CUIAmmoCellItem::CalculateAmmoCount()
{
    xr_vector<CUICellItem*>::iterator it = m_childs.begin();
    xr_vector<CUICellItem*>::iterator it_e = m_childs.end();

    u32 total = IsHelper() || !object() ? 0 : object()->m_boxCurr;
    for (; it != it_e; ++it)
    {
        CUICellItem* child = *it;

        if (!child->IsHelper())
        {
            if (const CWeaponAmmo* ammo = ((CUIAmmoCellItem*)(*it))->object())
                total += ammo->m_boxCurr;
        }
    }

    return total;
}

void CUIAmmoCellItem::UpdateItemText()
{
    m_text->Show(false);
    // a cell of a section (no object): no count
    if (!m_custom_draw && (object() || !m_childs.empty()))
    {
        const u32 total = CalculateAmmoCount();

        string32 str;
        xr_sprintf(str, "%d", total);
        m_text->TextItemControl()->SetText(str);
        m_text->Show(true);
    }
}

CUIWeaponCellItem::CUIWeaponCellItem(CWeapon* itm, const bool icon) : inherited(itm, icon) {}

CUIWeaponCellItem::CUIWeaponCellItem(const shared_str& section) : inherited(section) { InitAddonsFromSection(section); }

void CUIWeaponCellItem::InitAddonsFromSection(const shared_str& section)
{
    // as CWeapon::Load: an attachable addon (*_status = 2) has its name and icon offset in the section; the scope: the first of scopes_sect
    const float k = UI().inv_grid_kx() / UI().inv_grid_50_kx();
    auto addon = [&](eAddonType t, LPCSTR status, LPCSTR sect, LPCSTR name, LPCSTR x, LPCSTR y) {
        if (READ_IF_EXISTS(pSettings, r_s32, section, status, 0) != ALife::eAddonAttachable || !pSettings->line_exist(sect, name))
            return;
        m_addon_names[t] = pSettings->r_string(sect, name);
        m_addon_offset[t].set(READ_IF_EXISTS(pSettings, r_s32, sect, x, 0) * k, READ_IF_EXISTS(pSettings, r_s32, sect, y, 0) * k);
    };

    shared_str scope_sect = section;
    if (pSettings->line_exist(section, "scopes_sect"))
    {
        string128 first;
        _GetItem(pSettings->r_string(section, "scopes_sect"), 0, first);
        if (pSettings->section_exist(first))
            scope_sect = first;
    }

    addon(eSilencer, "silencer_status", section.c_str(), "silencer_name", "silencer_x", "silencer_y");
    addon(eScope, "scope_status", scope_sect.c_str(), "scope_name", "scope_x", "scope_y");
    addon(eLauncher, "grenade_launcher_status", section.c_str(), "grenade_launcher_name", "grenade_launcher_x", "grenade_launcher_y");
}

shared_str CUIWeaponCellItem::AddonName(eAddonType t)
{
    if (auto* w = object())
    {
        switch (t)
        {
        case eSilencer: return w->GetSilencerName();
        case eScope: return w->GetScopeName();
        case eLauncher: return w->GetGrenadeLauncherName();
        }
    }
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
    m_addons[t]->SetTextureColor(GetTextureColor());
}

void CUIWeaponCellItem::DestroyIcon(eAddonType t)
{
    DetachChild(m_addons[t]);
    m_addons[t] = nullptr;
}

CUIStatic* CUIWeaponCellItem::GetIcon(eAddonType t) const { return m_addons[t]; }

void CUIWeaponCellItem::Draw()
{
    inherited::Draw();

    if (m_upgrade && m_upgrade->IsShown())
        m_upgrade->Draw();
};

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

    // the object's addons and their offsets kept: a script reads them (Params), and a forgotten item (destroyed) keeps showing them
    if (auto* w = object())
    {
        m_params.is_scope = is_scope();
        m_params.is_silencer = is_silencer();
        m_params.is_launcher = is_launcher();
        m_addon_names[eSilencer] = w->GetSilencerName();
        m_addon_names[eScope] = w->GetScopeName();
        m_addon_names[eLauncher] = w->GetGrenadeLauncherName();
        m_addon_offset[eSilencer].set(w->GetSilencerX(), w->GetSilencerY());
        m_addon_offset[eScope].set(w->GetScopeX(), w->GetScopeY());
        m_addon_offset[eLauncher].set(w->GetGrenadeLauncherX(), w->GetGrenadeLauncherY());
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

void CUIWeaponCellItem::SetTextureColor(u32 color)
{
    inherited::SetTextureColor(color);
    if (m_addons[eSilencer])
        m_addons[eSilencer]->SetTextureColor(color);
    if (m_addons[eScope])
        m_addons[eScope]->SetTextureColor(color);
    if (m_addons[eLauncher])
        m_addons[eLauncher]->SetTextureColor(color);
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
        const shared_str name = AddonName(eScope);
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

void CUIWeaponCellItem::OnAfterChild(CUIDragDropListEx* parent_list) { LayoutCell(parent_list->GetVerticalPlacement()); }

void CUIWeaponCellItem::LayoutCell(const bool vertical)
{
    CUIStatic* s_silencer = is_silencer() ? GetIcon(eSilencer) : nullptr;
    CUIStatic* s_scope = is_scope() ? GetIcon(eScope) : nullptr;
    CUIStatic* s_launcher = is_launcher() ? GetIcon(eLauncher) : nullptr;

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
    Fvector2 base_scale{};

    if (Heading())
    {
        base_scale.x = GetHeight() / (UI().inv_grid_kx() * m_grid_size.x);
        base_scale.y = GetWidth() / (UI().inv_grid_kx() * m_grid_size.y);
    }
    else
    {
        base_scale.x = GetWidth() / (UI().inv_grid_kx() * m_grid_size.x);
        base_scale.y = GetHeight() / (UI().inv_grid_kx() * m_grid_size.y);
    }

    Fvector2 cell_size{};
    cell_size.x = params.grid_width * UI().inv_grid_kx();
    cell_size.y = params.grid_height * UI().inv_grid_kx();

    Frect tex_rect{};
    tex_rect.x1 = params.grid_x * UI().inv_grid_kx();
    tex_rect.y1 = params.grid_y * UI().inv_grid_kx();
    tex_rect.rb.add(tex_rect.lt, cell_size);

    cell_size.mul(base_scale);

    if (b_rotate)
    {
        s->SetWndSize(Fvector2().set(cell_size.y, cell_size.x));
        Fvector2 new_offset{};
        new_offset.x = addon_offset.y * base_scale.x;
        new_offset.y = GetHeight() - addon_offset.x * base_scale.x - cell_size.x;
        addon_offset = new_offset;
        addon_offset.x *= UI().get_current_kx();
    }
    else
    {
        s->SetWndSize(cell_size);
        addon_offset.mul(base_scale);
    }

    s->SetWndPos(addon_offset);
    s->SetTextureRect(tex_rect);
    s->SetStretchTexture(true);

    s->EnableHeading(b_rotate);

    if (b_rotate)
    {
        s->SetHeading(GetHeading());
        Fvector2 offs{};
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
    s->SetTextureColor(i->wnd()->GetTextureColor());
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

    InitAllAddons(s_silencer, s_scope, s_launcher, false);

    return i;
}

bool CUIWeaponCellItem::EqualTo(CUICellItem* itm)
{
    if (!inherited::EqualTo(itm))
        return false;

    CUIWeaponCellItem* ci = smart_cast<CUIWeaponCellItem*>(itm);
    if (!ci || !object() || !ci->object())
        return false;

    //	bool b_addons					= ( (object()->GetAddonsState() == ci->object()->GetAddonsState()) );
    if (object()->GetAddonsState() != ci->object()->GetAddonsState())
    {
        return false;
    }
    if (this->is_scope() && ci->is_scope())
    {
        if (object()->GetScopeName() != ci->object()->GetScopeName())
        {
            return false;
        }
    }
    //	bool b_place					= ( (object()->m_eItemCurrPlace == ci->object()->m_eItemCurrPlace) );

    return true;
}

CBuyItemCustomDrawCell::CBuyItemCustomDrawCell(LPCSTR str, CGameFont* pFont)
{
    m_pFont = pFont;
    VERIFY(xr_strlen(str) < 16);
    xr_strcpy(m_string, str);
}

void CBuyItemCustomDrawCell::OnDraw(CUICellItem* cell)
{
    Fvector2 pos;
    cell->GetAbsolutePos(pos);
    UI().ClientToScreenScaled(pos, pos.x, pos.y);
    m_pFont->Out(pos.x, pos.y, m_string);
    m_pFont->OnRender();
}
