#pragma once
#include "UIWindow.h"

#include "UIDoubleProgressBar.h"

class CUIXml;
class CInventoryItem;

#include "../../xrServerEntities/script_export_space.h"

struct SLuaWpnParams;

class CUIWpnParams : public CUIWindow
{
public:
    CUIWpnParams();
    virtual ~CUIWpnParams();

    void InitFromXml(CUIXml& xml_doc);
    void SetInfo(CInventoryItem* slot_wpn, CInventoryItem& cur_wpn);
    bool Check(const shared_str& wpn_section);

protected:
    // the ammo type's icon: the section's cell (3D model or 2D icon), inv_grid_x / inv_grid_y optional; empty section: no icon
    void SetAmmoIcon(CUIStatic& st, const shared_str& section);

    CUIDoubleProgressBar m_progressAccuracy; // red or green
    CUIDoubleProgressBar m_progressHandling;
    CUIDoubleProgressBar m_progressDamage;
    CUIDoubleProgressBar m_progressRPM;

    CUIStatic m_icon_acc;
    CUIStatic m_icon_dam;
    CUIStatic m_icon_han;
    CUIStatic m_icon_rpm;

    CUIStatic m_stAmmo;
    CUITextWnd m_textAccuracy;
    CUITextWnd m_textHandling;
    CUITextWnd m_textDamage;
    CUITextWnd m_textRPM;
    CUITextWnd m_textAmmoTypes;
    CUITextWnd m_textAmmoUsedType;
    CUITextWnd m_textAmmoCount;
    CUITextWnd m_textAmmoCount2;
    CUIStatic m_stAmmoType1;
    CUIStatic m_stAmmoType2;
    CUIStatic m_Prop_line;
};

// -------------------------------------------------------------------------------------------------

// the addons that can be attached to the weapon (scopes, silencer, grenade launcher): a grid of their icons under a caption
class CUIWpnAddons : public CUIWindow
{
public:
    CUIWpnAddons();
    virtual ~CUIWpnAddons();

    void InitFromXml(CUIXml& xml_doc);
    // false: nothing to show (the weapon has no attachable addons, or the xml has no wpn_addons node)
    bool SetInfo(CInventoryItem& cur_wpn);

protected:
    CUIStatic m_Prop_line;
    CUITextWnd m_caption;
    CUIWindow m_grid;

    bool m_enabled{};
    Fvector2 m_cell_size{};
    xr_vector<shared_str> m_sections; // the addons in the grid: their icons stay while the list is the same
};

// -------------------------------------------------------------------------------------------------

class CUIConditionParams : public CUIWindow
{
public:
    CUIConditionParams();
    virtual ~CUIConditionParams();

    void InitFromXml(CUIXml& xml_doc);
    void SetInfo(CInventoryItem const* slot_wpn, CInventoryItem const& cur_wpn);

protected:
    CUIDoubleProgressBar m_progress; // red or green
    CUIStatic m_text;
};
