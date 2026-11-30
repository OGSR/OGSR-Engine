#include "stdafx.h"
#include "UIWpnParams.h"
#include "UIXmlInit.h"
#include "../Level.h"
#include "game_base_space.h"
#include "../ai_space.h"
#include "../../xrServerEntities/script_engine.h"
#include "inventory_item_object.h"
#include "UIInventoryUtilities.h"
#include "Weapon.h"
#include "WeaponKnife.h"
#include "UIIconParams.h"
#include "UICellItem.h"
#include "UICellItemFactory.h"

struct SLuaWpnParams
{
    luabind::functor<float> m_functorRPM;
    luabind::functor<float> m_functorAccuracy;
    luabind::functor<float> m_functorDamage;
    luabind::functor<float> m_functorDamageMP;
    luabind::functor<float> m_functorHandling;

    SLuaWpnParams();
    ~SLuaWpnParams();
};

SLuaWpnParams::SLuaWpnParams()
{
    bool functor_exists;
    functor_exists = ai().script_engine().functor("ui_wpn_params.GetRPM", m_functorRPM);
    VERIFY(functor_exists);
    functor_exists = ai().script_engine().functor("ui_wpn_params.GetDamage", m_functorDamage);
    VERIFY(functor_exists);
    functor_exists = ai().script_engine().functor("ui_wpn_params.GetDamageMP", m_functorDamageMP);
    VERIFY(functor_exists);
    functor_exists = ai().script_engine().functor("ui_wpn_params.GetHandling", m_functorHandling);
    VERIFY(functor_exists);
    functor_exists = ai().script_engine().functor("ui_wpn_params.GetAccuracy", m_functorAccuracy);
    VERIFY(functor_exists);
}

SLuaWpnParams::~SLuaWpnParams() {}

SLuaWpnParams* g_lua_wpn_params = nullptr;

void destroy_lua_wpn_params()
{
    if (g_lua_wpn_params)
        xr_delete(g_lua_wpn_params);
}

// =====================================================================

CUIWpnParams::CUIWpnParams()
{
    AttachChild(&m_Prop_line);

    AttachChild(&m_icon_acc);
    AttachChild(&m_icon_dam);
    AttachChild(&m_icon_han);
    AttachChild(&m_icon_rpm);

    AttachChild(&m_textAccuracy);
    AttachChild(&m_textDamage);
    AttachChild(&m_textHandling);
    AttachChild(&m_textRPM);

    AttachChild(&m_progressAccuracy);
    AttachChild(&m_progressDamage);
    AttachChild(&m_progressHandling);
    AttachChild(&m_progressRPM);

    AttachChild(&m_stAmmo);
    AttachChild(&m_textAmmoCount);
    AttachChild(&m_textAmmoCount2);
    AttachChild(&m_textAmmoTypes);
    AttachChild(&m_textAmmoUsedType);
    AttachChild(&m_stAmmoType1);
    AttachChild(&m_stAmmoType2);
}

CUIWpnParams::~CUIWpnParams() {}

void CUIWpnParams::InitFromXml(CUIXml& xml_doc)
{
    if (!xml_doc.NavigateToNode("wpn_params", 0))
        return;
    CUIXmlInit::InitWindow(xml_doc, "wpn_params", 0, this);
    CUIXmlInit::InitStatic(xml_doc, "wpn_params:prop_line", 0, &m_Prop_line);

    CUIXmlInit::InitStatic(xml_doc, "wpn_params:static_accuracy", 0, &m_icon_acc);
    CUIXmlInit::InitStatic(xml_doc, "wpn_params:static_damage", 0, &m_icon_dam);
    CUIXmlInit::InitStatic(xml_doc, "wpn_params:static_handling", 0, &m_icon_han);
    CUIXmlInit::InitStatic(xml_doc, "wpn_params:static_rpm", 0, &m_icon_rpm);

    CUIXmlInit::InitTextWnd(xml_doc, "wpn_params:cap_accuracy", 0, &m_textAccuracy);
    CUIXmlInit::InitTextWnd(xml_doc, "wpn_params:cap_damage", 0, &m_textDamage);
    CUIXmlInit::InitTextWnd(xml_doc, "wpn_params:cap_handling", 0, &m_textHandling);
    CUIXmlInit::InitTextWnd(xml_doc, "wpn_params:cap_rpm", 0, &m_textRPM);

    m_progressAccuracy.InitFromXml(xml_doc, "wpn_params:progress_accuracy");
    m_progressDamage.InitFromXml(xml_doc, "wpn_params:progress_damage");
    m_progressHandling.InitFromXml(xml_doc, "wpn_params:progress_handling");
    m_progressRPM.InitFromXml(xml_doc, "wpn_params:progress_rpm");

    CUIXmlInit::InitStatic(xml_doc, "wpn_params:static_ammo", 0, &m_stAmmo);
    CUIXmlInit::InitTextWnd(xml_doc, "wpn_params:cap_ammo_count", 0, &m_textAmmoCount);
    CUIXmlInit::InitTextWnd(xml_doc, "wpn_params:cap_ammo_count2", 0, &m_textAmmoCount2);
    CUIXmlInit::InitTextWnd(xml_doc, "wpn_params:cap_ammo_types", 0, &m_textAmmoTypes);
    CUIXmlInit::InitTextWnd(xml_doc, "wpn_params:cap_ammo_used_type", 0, &m_textAmmoUsedType);
    CUIXmlInit::InitStatic(xml_doc, "wpn_params:static_ammo_type1", 0, &m_stAmmoType1);
    CUIXmlInit::InitStatic(xml_doc, "wpn_params:static_ammo_type2", 0, &m_stAmmoType2);
}

void CUIWpnParams::SetInfo(CInventoryItem* slot_wpn, CInventoryItem& cur_wpn)
{
    if (!g_lua_wpn_params)
    {
        g_lua_wpn_params = xr_new<SLuaWpnParams>();
    }

    LPCSTR cur_section = cur_wpn.object().cNameSect().c_str();
    string2048 str_upgrades;
    str_upgrades[0] = 0;
    cur_wpn.get_upgrades_str(str_upgrades);

    float cur_rpm = iFloor(g_lua_wpn_params->m_functorRPM(cur_section, str_upgrades) * 53.0f) / 53.0f;
    float cur_accur = iFloor(g_lua_wpn_params->m_functorAccuracy(cur_section, str_upgrades) * 53.0f) / 53.0f;
    float cur_hand = iFloor(g_lua_wpn_params->m_functorHandling(cur_section, str_upgrades) * 53.0f) / 53.0f;
    float cur_damage = (GameID() == eGameIDSingle) ? iFloor(g_lua_wpn_params->m_functorDamage(cur_section, str_upgrades) * 53.0f) / 53.0f :
                                                     iFloor(g_lua_wpn_params->m_functorDamageMP(cur_section, str_upgrades) * 53.0f) / 53.0f;

    float slot_rpm = cur_rpm;
    float slot_accur = cur_accur;
    float slot_hand = cur_hand;
    float slot_damage = cur_damage;

    if (slot_wpn && (slot_wpn != &cur_wpn))
    {
        LPCSTR slot_section = slot_wpn->object().cNameSect().c_str();
        str_upgrades[0] = 0;
        slot_wpn->get_upgrades_str(str_upgrades);

        slot_rpm = iFloor(g_lua_wpn_params->m_functorRPM(slot_section, str_upgrades) * 53.0f) / 53.0f;
        slot_accur = iFloor(g_lua_wpn_params->m_functorAccuracy(slot_section, str_upgrades) * 53.0f) / 53.0f;
        slot_hand = iFloor(g_lua_wpn_params->m_functorHandling(slot_section, str_upgrades) * 53.0f) / 53.0f;
        slot_damage = (GameID() == eGameIDSingle) ? iFloor(g_lua_wpn_params->m_functorDamage(slot_section, str_upgrades) * 53.0f) / 53.0f :
                                                    iFloor(g_lua_wpn_params->m_functorDamageMP(slot_section, str_upgrades) * 53.0f) / 53.0f;
    }

    m_progressAccuracy.SetTwoPos(cur_accur, slot_accur);
    m_progressDamage.SetTwoPos(cur_damage, slot_damage);
    m_progressHandling.SetTwoPos(cur_hand, slot_hand);
    m_progressRPM.SetTwoPos(cur_rpm, slot_rpm);

    xr_vector<shared_str> ammo_types;

    CWeapon* weapon = cur_wpn.cast_weapon();

    const bool show_ammo = weapon && !smart_cast<CWeaponKnife*>(weapon);
    m_stAmmo.Show(show_ammo);
    m_textAmmoTypes.Show(show_ammo);
    m_textAmmoUsedType.Show(show_ammo);
    m_textAmmoCount.Show(show_ammo);
    m_textAmmoCount2.Show(show_ammo);
    m_stAmmoType1.Show(show_ammo);
    m_stAmmoType2.Show(show_ammo);

    if (!show_ammo)
        return;

    int ammo_count = weapon->GetAmmoMagSize();
    int ammo_count2 = ammo_count;

    if (slot_wpn)
    {
        CWeapon* slot_weapon = slot_wpn->cast_weapon();
        if (slot_weapon)
            ammo_count2 = slot_weapon->GetAmmoMagSize();
    }

    if (ammo_count == ammo_count2)
        m_textAmmoCount2.SetTextColor(color_rgba(170, 170, 170, 255));
    else if (ammo_count < ammo_count2)
        m_textAmmoCount2.SetTextColor(color_rgba(255, 0, 0, 255));
    else
        m_textAmmoCount2.SetTextColor(color_rgba(0, 255, 0, 255));

    string128 str;
    xr_sprintf(str, sizeof(str), "%d", ammo_count);
    m_textAmmoCount2.SetText(str);

    ammo_types = weapon->m_ammoTypes;
    if (ammo_types.empty())
        return;

    xr_sprintf(str, sizeof(str), "%s", pSettings->r_string(ammo_types[0].c_str(), "inv_name_short"));
    m_textAmmoUsedType.SetTextST(str);

    SetAmmoIcon(m_stAmmoType1, ammo_types[0]);
    SetAmmoIcon(m_stAmmoType2, ammo_types.size() > 1 ? ammo_types[1] : shared_str{});
}

void CUIWpnParams::SetAmmoIcon(CUIStatic& st, const shared_str& section)
{
    // the icon is the section's cell in icon mode (its 3D model or 2D icon) at the inventory size of a 40 px grid; a section that is not an
    // item: its 2D icon; no section: an empty 1 px static, as the old layout
    auto* cell = smart_cast<CUICellItem*>(st.FindChild(item_icon_cell_name));
    if (cell && cell->object_section() == section)
        return;
    st.DetachAll();
    st.TextureOff();

    Fvector2 grid{1.f / UI().inv_grid_kx(), 1.f / UI().inv_grid_kx()};
    CIconParams icon;
    if (section.size())
    {
        icon.Load(section);
        grid.set(icon.grid_width, icon.grid_height);
    }
    st.SetWndSize(Fvector2().set(grid.x * UI().inv_grid_40_kx() * UI().get_current_kx(), grid.y * UI().inv_grid_40_kx()));

    if (!section.size())
        return;
    if (is_cell_item_section(section.c_str()))
    {
        cell = create_cell_item(section);
        cell->SetAutoDelete(true);
        cell->SetWindowName(item_icon_cell_name);
        cell->InitIcon(&st);
    }
    else
        icon.set_shader(&st);
}

bool CUIWpnParams::Check(const shared_str& wpn_section)
{
    if (pSettings->line_exist(wpn_section, "fire_dispersion_base"))
    {
        if (0 == xr_strcmp(wpn_section, "wpn_addon_silencer"))
            return false;
        if (0 == xr_strcmp(wpn_section, "wpn_binoc"))
            return false;
        if (0 == xr_strcmp(wpn_section, "mp_wpn_binoc"))
            return false;

        return true;
    }
    return false;
}

// -------------------------------------------------------------------------------------------------

CUIWpnAddons::CUIWpnAddons()
{
    AttachChild(&m_Prop_line);
    AttachChild(&m_caption);
    AttachChild(&m_grid);
}

CUIWpnAddons::~CUIWpnAddons() {}

void CUIWpnAddons::InitFromXml(CUIXml& xml_doc)
{
    if (!xml_doc.NavigateToNode("wpn_addons", 0))
        return;
    CUIXmlInit::InitWindow(xml_doc, "wpn_addons", 0, this);
    CUIXmlInit::InitStatic(xml_doc, "wpn_addons:prop_line", 0, &m_Prop_line);
    CUIXmlInit::InitTextWnd(xml_doc, "wpn_addons:caption", 0, &m_caption);
    CUIXmlInit::InitWindow(xml_doc, "wpn_addons:grid", 0, &m_grid);
    m_cell_size.set(xml_doc.ReadAttribFlt("wpn_addons:grid", 0, "cell_width", 52.f), xml_doc.ReadAttribFlt("wpn_addons:grid", 0, "cell_height", 26.f));
    m_enabled = true;
}

bool CUIWpnAddons::SetInfo(CInventoryItem& cur_wpn)
{
    CWeapon* weapon = cur_wpn.cast_weapon();
    if (!m_enabled || !weapon)
        return false;

    // the same addons as CWeaponMagazined::CanAttach; several scopes_sect entries can name one scope item
    xr_vector<shared_str> sections;
    const auto add = [&sections](const shared_str& section) {
        if (is_cell_item_section(section.c_str()) && std::find(sections.begin(), sections.end(), section) == sections.end())
            sections.push_back(section);
    };
    if (weapon->ScopeAttachable())
        for (const shared_str& scope : weapon->m_scopes)
            add(pSettings->r_string(scope, "scope_name"));
    if (weapon->SilencerAttachable())
        add(weapon->GetSilencerName());
    if (weapon->GrenadeLauncherAttachable())
        add(weapon->GetGrenadeLauncherName());

    if (sections.empty())
        return false;
    if (sections == m_sections)
        return true;
    m_sections = std::move(sections);

    m_grid.DetachAll();
    const int columns = std::max(iFloor(m_grid.GetWidth() / m_cell_size.x), 1);
    for (size_t i = 0; i < m_sections.size(); ++i)
    {
        auto* holder = xr_new<CUIWindow>();
        holder->SetAutoDelete(true);
        holder->SetWndPos(Fvector2().set(static_cast<float>(i % columns) * m_cell_size.x, static_cast<float>(i / columns) * m_cell_size.y));
        holder->SetWndSize(m_cell_size);
        m_grid.AttachChild(holder);

        CUICellItem* cell = create_cell_item(m_sections[i]);
        cell->SetAutoDelete(true);
        cell->SetWindowName(item_icon_cell_name);
        cell->InitIcon(holder);
    }

    const float grid_height = static_cast<float>((m_sections.size() + columns - 1) / columns) * m_cell_size.y;
    m_grid.SetHeight(grid_height);
    SetHeight(m_grid.GetWndPos().y + grid_height);
    return true;
}

// -------------------------------------------------------------------------------------------------

CUIConditionParams::CUIConditionParams()
{
    AttachChild(&m_progress);
    AttachChild(&m_text);
}

CUIConditionParams::~CUIConditionParams() {}

void CUIConditionParams::InitFromXml(CUIXml& xml_doc)
{
    if (!xml_doc.NavigateToNode("condition_params", 0))
        return;
    CUIXmlInit::InitWindow(xml_doc, "condition_params", 0, this);
    CUIXmlInit::InitStatic(xml_doc, "condition_params:caption", 0, &m_text);
    m_progress.InitFromXml(xml_doc, "condition_params:progress_state");
}

void CUIConditionParams::SetInfo(CInventoryItem const* slot_item, CInventoryItem const& cur_item)
{
    float cur_value = cur_item.GetConditionToShow() * 100.0f + 1.0f - EPS;
    float slot_value = cur_value;

    if (slot_item && (slot_item != &cur_item) /*&& (cur_item.object().cNameSect()._get() == slot_item->object().cNameSect()._get())*/)
    {
        slot_value = slot_item->GetConditionToShow() * 100.0f + 1.0f - EPS;
    }
    m_progress.SetTwoPos(cur_value, slot_value);
}
