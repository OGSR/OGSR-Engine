#include "stdafx.h"
#include "ui_af_params.h"
#include "UIStatic.h"

#include "../Actor.h"
#include "../ActorCondition.h"
#include "object_broker.h"
#include "UIXmlInit.h"
#include "UIHelper.h"
#include "../string_table.h"

constexpr u32 red_clr = color_argb(255, 210, 50, 50);
constexpr u32 green_clr = color_argb(255, 170, 170, 170);

CUIArtefactParams::~CUIArtefactParams()
{
    delete_data(m_immunity_item);
    delete_data(m_restore_item);
    xr_delete(m_additional_weight);
    xr_delete(m_Prop_line);
}

LPCSTR af_immunity_section_names[] = // ALife::EInfluenceType
    {
        "radiation_immunity", // infl_rad=0
        "burn_immunity", // infl_fire=1
        "chemical_burn_immunity", // infl_acid=2
        "telepatic_immunity", // infl_psi=3
        "shock_immunity", // infl_electra=4

        "strike_immunity",
        "wound_immunity",
        "explosion_immunity",
        "fire_wound_immunity",
};

LPCSTR af_restore_section_names[] = // ALife::EConditionRestoreType
    {
        "health_restore_speed", // eHealthRestoreSpeed=0
        "satiety_restore_speed", // eSatietyRestoreSpeed=1
        "power_restore_speed", // ePowerRestoreSpeed=2
        "bleeding_restore_speed", // eBleedingRestoreSpeed=3
        "radiation_restore_speed", // eRadiationRestoreSpeed=4
        "thirst_restore_speed", // eThirstRestoreSpeed=5
};

LPCSTR af_immunity_caption[] = // ALife::EInfluenceType
    {
        "ui_inv_outfit_radiation_protection", // "(radiation_imm)",
        "ui_inv_outfit_burn_protection", // "(burn_imm)",
        "ui_inv_outfit_chemical_burn_protection", // "(chemical_burn_imm)",
        "ui_inv_outfit_telepatic_protection", // "(telepatic_imm)",
        "ui_inv_outfit_shock_protection", // "(shock_imm)",

        "ui_inv_outfit_strike_protection", // "(strike_imm)",
        "ui_inv_outfit_wound_protection", // "(wound_imm)",
        "ui_inv_outfit_explosion_protection", // "(explosion_imm)",
        "ui_inv_outfit_fire_wound_protection", // "(fire_wound_imm)",
};

LPCSTR af_restore_caption[] = // ALife::EConditionRestoreType
    {
        "ui_inv_health", "ui_inv_satiety", "ui_inv_power", "ui_inv_bleeding", "ui_inv_radiation", "ui_inv_thirst",
};

/*
LPCSTR af_actor_param_names[]=
{
    "satiety_health_v",
    "radiation_v",
    "satiety_v",
    "satiety_power_v",
    "wound_incarnation_v",
};
*/

constexpr LPCSTR af_params = "af_params";

bool CUIArtefactParams::InitFromXml(CUIXml& xml)
{
    XML_NODE* stored_root = xml.GetLocalRoot();
    XML_NODE* base_node = xml.NavigateToNode(af_params, 0);
    if (!base_node)
        return false;

    CUIXmlInit::InitWindow(xml, af_params, 0, this);
    xml.SetLocalRoot(base_node);

    if ((m_Prop_line = UIHelper::CreateStatic(xml, "prop_line", this, false)))
        m_Prop_line->SetAutoDelete(false);

    for (u32 i = 0; i < ALife::infl_max_count; ++i)
    {
        m_immunity_item[i] = xr_new<UIArtefactParamItem>();
        if (m_immunity_item[i]->Init(xml, af_immunity_section_names[i]))
        {
            LPCSTR name = CStringTable().translate(af_immunity_caption[i]).c_str();
            m_immunity_item[i]->SetCaption(name);

            m_immunity_item[i]->SetAutoDelete(false);
        }
        else
            xr_delete(m_immunity_item[i]);
    }

    for (u32 i = 0; i < ALife::eRestoreTypeMax; ++i)
    {
        m_restore_item[i] = xr_new<UIArtefactParamItem>();
        if (m_restore_item[i]->Init(xml, af_restore_section_names[i]))
        {
            LPCSTR name = CStringTable().translate(af_restore_caption[i]).c_str();
            m_restore_item[i]->SetCaption(name);

            m_restore_item[i]->SetAutoDelete(false);
        }
        else
            xr_delete(m_restore_item[i]);
    }

    {
        m_additional_weight = xr_new<UIArtefactParamItem>();
        if (m_additional_weight->Init(xml, "additional_weight"))
        {
            LPCSTR name = CStringTable().translate("ui_inv_weight").c_str();
            m_additional_weight->SetCaption(name);

            m_additional_weight->SetAutoDelete(false);
        }
        else
            xr_delete(m_additional_weight);
    }

    xml.SetLocalRoot(stored_root);
    return true;
}

bool CUIArtefactParams::Check(const shared_str& af_section) { return !!pSettings->line_exist(af_section, "af_actor_properties"); }

void CUIArtefactParams::SetInfo(shared_str const& af_section)
{
    DetachAll();
    if (m_Prop_line)
        AttachChild(m_Prop_line);

    const CActor* actor = smart_cast<CActor*>(Level().CurrentViewEntity());
    if (!actor)
        return;

    float h = 0.0f;

    if (m_Prop_line)
        h = m_Prop_line->GetWndPos().y + m_Prop_line->GetWndSize().y;

    const auto setValue = [&](UIArtefactParamItem* item, const float val)
    {
        item->SetValue(val);

        Fvector2 pos = item->GetWndPos();
        pos.y = h;
        item->SetWndPos(pos);

        h += item->GetWndSize().y;
        AttachChild(item);
    };

    for (u32 i = 0; i < ALife::infl_max_count; ++i)
    {
        if (!m_immunity_item[i])
            continue;

        shared_str const& sect = pSettings->r_string(af_section, "hit_absorbation_sect");
        float val = READ_IF_EXISTS(pSettings, r_float, sect, af_immunity_section_names[i], 0.0f);
        if (fis_zero(val))
            continue;

        const float max_val = actor->conditions().GetZoneMaxPower((ALife::EInfluenceType)i);
        val /= max_val;

        setValue(m_immunity_item[i], val);
    }

    for (u32 i = 0; i < ALife::eRestoreTypeMax; ++i)
    {
        if (!m_restore_item[i])
            continue;

        float val = READ_IF_EXISTS(pSettings, r_float, af_section, af_restore_section_names[i], 0.0f);
        if (!fis_zero(val))
            setValue(m_restore_item[i], val);
    }

    {
        float val = READ_IF_EXISTS(pSettings, r_float, af_section, "additional_inventory_weight", 0.0f);
        if (!fis_zero(val))
            setValue(m_additional_weight, val);
    }

    SetHeight(h);
}

/// ----------------------------------------------------------------

UIArtefactParamItem::UIArtefactParamItem()
{
    m_caption = nullptr;
    m_value = nullptr;
    m_magnitude = 1.0f;
    m_sign_inverse = false;

    m_unit_str._set("");
    m_texture_minus._set("");
    m_texture_plus._set("");
}

bool UIArtefactParamItem::Init(CUIXml& xml, LPCSTR section)
{
    if (!CUIXmlInit::InitWindow(xml, section, 0, this, false))
        return false;

    XML_NODE* base_node = xml.GetLocalRoot();
    xml.SetLocalRoot(xml.NavigateToNode(section));

    m_caption = UIHelper::CreateStatic(xml, "caption", this);
    m_value = UIHelper::CreateTextWnd(xml, "value", this);
    m_magnitude = xml.ReadAttribFlt("value", 0, "magnitude", 1.0f);
    m_sign_inverse = (xml.ReadAttribInt("value", 0, "sign_inverse", 0) == 1);

    LPCSTR unit_str = xml.ReadAttrib("value", 0, "unit_str", "");
    m_unit_str._set(CStringTable().translate(unit_str));

    LPCSTR texture_minus = xml.Read("texture_minus", 0, "");
    if (texture_minus && xr_strlen(texture_minus))
    {
        m_texture_minus._set(texture_minus);

        LPCSTR texture_plus = xml.Read("caption:texture", 0, "");
        m_texture_plus._set(texture_plus);
        VERIFY(m_texture_plus.size());
    }
    xml.SetLocalRoot(base_node);
    return true;
}

void UIArtefactParamItem::SetCaption(LPCSTR name) { m_caption->TextItemControl()->SetText(name); }

void UIArtefactParamItem::SetValue(float value)
{
    value *= m_magnitude;
    string32 buf;
    xr_sprintf(buf, "%+.0f", value);

    string256 str;
    if (m_unit_str.size())
    {
        xr_strconcat(str, buf, " ", m_unit_str.c_str());
    }
    else // = ""
    {
        xr_strconcat(str, buf);
    }
    m_value->SetText(str);

    const bool positive = m_sign_inverse ? ::negative(value) : ::positive(value);
    m_value->SetTextColor(positive ? green_clr : red_clr);

    if (m_texture_minus.size())
    {
        if (positive)
        {
            m_caption->InitTexture(m_texture_plus.c_str());
        }
        else
        {
            m_caption->InitTexture(m_texture_minus.c_str());
        }
    }
}
