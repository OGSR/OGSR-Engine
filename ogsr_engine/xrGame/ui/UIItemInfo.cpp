#include "stdafx.h"

#include "UIItemInfo.h"
#include "UIStatic.h"
#include "UIXmlInit.h"

#include "UIProgressBar.h"
#include "UIScrollView.h"
#include "UIFrameWindow.h"

#include "ai_space.h"
#include "alife_simulator.h"
#include "../string_table.h"
#include "../inventory_item.h"
#include "UIInventoryUtilities.h"
#include "../PhysicsShellHolder.h"
#include "UIWpnParams.h"
#include "ui_af_params.h"
#include "UIInvUpgradeProperty.h"
#include "UIOutfitInfo.h"
#include "UIBoosterInfo.h"
#include "../Weapon.h"
#include "../CustomOutfit.h"
#include "../ActorHelmet.h"
#include "../eatable_item.h"
#include "UICellItem.h"
#include "UICellItemFactory.h"

extern const LPCSTR g_inventory_upgrade_xml;

CUIItemInfo::CUIItemInfo()
{
    UIItemImageSize.set(0.0f, 0.0f);

    UICost = nullptr;
    UITradeTip = nullptr;
    UIWeight = nullptr;
    UIItemImage = nullptr;
    UIDesc = nullptr;
    //	UIConditionWnd				= nullptr;
    UIWpnParams = nullptr;
    UIWpnAddons = nullptr;
    UIProperties = nullptr;
    UIOutfitInfo = nullptr;
    UIBoosterInfo = nullptr;
    UIArtefactParams = nullptr;
    UIName = nullptr;
    UIBackground = nullptr;
    m_pInvItem = nullptr;
    m_b_FitToHeight = false;
    m_complex_desc = false;
}

CUIItemInfo::~CUIItemInfo()
{
    //	xr_delete	(UIConditionWnd);
    xr_delete(UIWpnParams);
    xr_delete(UIWpnAddons);
    xr_delete(UIArtefactParams);
    xr_delete(UIProperties);
    xr_delete(UIOutfitInfo);
    xr_delete(UIBoosterInfo);
}

void CUIItemInfo::InitItemInfo(LPCSTR xml_name)
{
    CUIXml uiXml;
    uiXml.Load(CONFIG_PATH, UI_PATH, xml_name);
    CUIXmlInit xml_init;

    if (uiXml.NavigateToNode("main_frame", 0))
    {
        Frect wnd_rect{};
        wnd_rect.x1 = uiXml.ReadAttribFlt("main_frame", 0, "x", 0);
        wnd_rect.y1 = uiXml.ReadAttribFlt("main_frame", 0, "y", 0);

        wnd_rect.x2 = uiXml.ReadAttribFlt("main_frame", 0, "width", 0);
        wnd_rect.y2 = uiXml.ReadAttribFlt("main_frame", 0, "height", 0);
        wnd_rect.x2 += wnd_rect.x1;
        wnd_rect.y2 += wnd_rect.y1;
        inherited::SetWndRect(wnd_rect);

        delay = uiXml.ReadAttribInt("main_frame", 0, "delay", 500);
    }
    if (uiXml.NavigateToNode("background_frame", 0))
    {
        UIBackground = xr_new<CUIFrameWindow>();
        UIBackground->SetAutoDelete(true);
        AttachChild(UIBackground);
        xml_init.InitFrameWindow(uiXml, "background_frame", 0, UIBackground);
    }
    m_complex_desc = false;
    if (uiXml.NavigateToNode("static_name", 0))
    {
        UIName = xr_new<CUITextWnd>();
        AttachChild(UIName);
        UIName->SetAutoDelete(true);
        xml_init.InitTextWnd(uiXml, "static_name", 0, UIName);
        m_complex_desc = (uiXml.ReadAttribInt("static_name", 0, "complex_desc", 0) == 1);
    }
    if (uiXml.NavigateToNode("static_weight", 0))
    {
        UIWeight = xr_new<CUITextWnd>();
        AttachChild(UIWeight);
        UIWeight->SetAutoDelete(true);
        xml_init.InitTextWnd(uiXml, "static_weight", 0, UIWeight);
    }

    if (uiXml.NavigateToNode("static_cost", 0))
    {
        UICost = xr_new<CUITextWnd>();
        AttachChild(UICost);
        UICost->SetAutoDelete(true);
        xml_init.InitTextWnd(uiXml, "static_cost", 0, UICost);
    }

    if (uiXml.NavigateToNode("static_no_trade", 0))
    {
        UITradeTip = xr_new<CUITextWnd>();
        AttachChild(UITradeTip);
        UITradeTip->SetAutoDelete(true);
        xml_init.InitTextWnd(uiXml, "static_no_trade", 0, UITradeTip);
    }

    if (uiXml.NavigateToNode("descr_list", 0))
    {
        //		UIConditionWnd					= xr_new<CUIConditionParams>();
        //		UIConditionWnd->InitFromXml		(uiXml);
        UIWpnParams = xr_new<CUIWpnParams>();
        UIWpnParams->InitFromXml(uiXml);

        UIWpnAddons = xr_new<CUIWpnAddons>();
        UIWpnAddons->InitFromXml(uiXml);

        UIArtefactParams = xr_new<CUIArtefactParams>();
        UIArtefactParams->InitFromXml(uiXml);

        UIBoosterInfo = xr_new<CUIBoosterInfo>();
        UIBoosterInfo->InitFromXml(uiXml);

        // UIDesc_line						= xr_new<CUIStatic>();
        // AttachChild						(UIDesc_line);
        // UIDesc_line->SetAutoDelete		(true);
        // xml_init.InitStatic				(uiXml, "description_line", 0, UIDesc_line);

        if (ai().get_alife()) // (-designer)
        {
            UIProperties = xr_new<UIInvUpgPropertiesWnd>();
            UIProperties->init_from_xml("actor_menu_item.xml");
        }

        UIDesc = xr_new<CUIScrollView>();
        AttachChild(UIDesc);
        UIDesc->SetAutoDelete(true);
        m_desc_info.bShowDescrText = !!uiXml.ReadAttribInt("descr_list", 0, "only_text_info", 1);
        m_b_FitToHeight = !!uiXml.ReadAttribInt("descr_list", 0, "fit_to_height", 0);
        xml_init.InitScrollView(uiXml, "descr_list", 0, UIDesc);
        xml_init.InitFont(uiXml, "descr_list:font", 0, m_desc_info.uDescClr, m_desc_info.pDescFont);
    }

    if (uiXml.NavigateToNode("image_static", 0))
    {
        UIItemImage = xr_new<CUIStatic>();
        AttachChild(UIItemImage);
        UIItemImage->SetAutoDelete(true);
        xml_init.InitStatic(uiXml, "image_static", 0, UIItemImage);
        UIItemImage->TextureOn();

        UIItemImage->TextureOff();
        UIItemImageSize.set(UIItemImage->GetWidth(), UIItemImage->GetHeight());
    }

    if (uiXml.NavigateToNode("outfit_info", 0))
    {
        UIOutfitInfo = xr_new<CUIOutfitInfo>();
        UIOutfitInfo->InitFromXml(uiXml);
    }

    xml_init.InitAutoStaticGroup(uiXml, "auto", 0, this);
}

void CUIItemInfo::InitItemInfo(Fvector2 pos, Fvector2 size, LPCSTR xml_name)
{
    inherited::SetWndPos(pos);
    inherited::SetWndSize(size);
    InitItemInfo(xml_name);
}

void CUIItemInfo::InitItem(CUICellItem* pCellItem, CInventoryItem* pCompareItem, u32 item_price, LPCSTR trade_tip)
{
    // the previous item's icon cell
    if (UIItemImage)
        UIItemImage->DetachAll();

    if (!pCellItem)
    {
        m_pInvItem = nullptr;
        Enable(false);
        return;
    }

    PIItem pInvItem = (PIItem)pCellItem->m_pData;
    m_pInvItem = pInvItem;
    Enable(nullptr != m_pInvItem);
    if (!m_pInvItem)
        return;

    Fvector2 pos{};
    pos.set(0.0f, 0.0f);
    if (UIName)
    {
        UIName->SetText(pInvItem->NameItem());
        UIName->AdjustHeightToText();
        pos.y = UIName->GetWndPos().y + UIName->GetHeight() + 4.0f;
    }
    if (UIWeight)
    {
        LPCSTR kg_str = CStringTable().translate("st_kg").c_str();
        float weight = pInvItem->Weight();

        if (!weight)
        {
            if (CWeaponAmmo* ammo = dynamic_cast<CWeaponAmmo*>(pInvItem))
            {
                // its helper item, m_boxCur is zero, so recalculate via CInventoryItem::Weight()
                weight = pInvItem->CInventoryItem::Weight();
                for (u32 j = 0; j < pCellItem->ChildsCount(); ++j)
                {
                    PIItem jitem = (PIItem)pCellItem->Child(j)->m_pData;
                    weight += jitem->CInventoryItem::Weight();
                }
            }
        }

        UIWeight->SetText(std::format("{:3.2f} {}", weight, kg_str).c_str());

        pos.x = UIWeight->GetWndPos().x;
        if (m_complex_desc)
        {
            UIWeight->SetWndPos(pos);
        }
    }
    if (UICost && item_price != u32(-1))
    {
        static const char* StMoneyDescr = CStringTable().translate("ui_st_money_descr").c_str();
        UICost->SetText(std::format("{} {}", item_price, StMoneyDescr).c_str());
        pos.x = UICost->GetWndPos().x;
        if (m_complex_desc)
        {
            UICost->SetWndPos(pos);
        }
        UICost->Show(true);
    }
    else
        UICost->Show(false);

    if (UITradeTip)
    {
        pos.y = UITradeTip->GetWndPos().y;
        if (UIWeight && m_complex_desc)
        {
            pos.y = UIWeight->GetWndPos().y + UIWeight->GetHeight() + 4.0f;
        }

        if (trade_tip == nullptr)
            UITradeTip->Show(false);
        else
        {
            UITradeTip->SetText(CStringTable().translate(trade_tip).c_str());
            UITradeTip->AdjustHeightToText();
            UITradeTip->SetWndPos(pos);
            UITradeTip->Show(true);
        }
    }

    if (UIDesc)
    {
        pos = UIDesc->GetWndPos();
        if (UIWeight)
            pos.y = UIWeight->GetWndPos().y + UIWeight->GetHeight() + 4.0f;

        if (UITradeTip && trade_tip != nullptr)
            pos.y = UITradeTip->GetWndPos().y + UITradeTip->GetHeight() + 4.0f;

        UIDesc->SetWndPos(pos);
        UIDesc->Clear();
        VERIFY(0 == UIDesc->GetSize());
        if (m_desc_info.bShowDescrText)
        {
            CUITextWnd* pItem = xr_new<CUITextWnd>();
            pItem->SetTextColor(m_desc_info.uDescClr);
            pItem->SetFont(m_desc_info.pDescFont);
            pItem->SetWidth(UIDesc->GetDesiredChildWidth());
            pItem->SetTextComplexMode(true);
            pItem->SetText(pInvItem->ItemDescription().c_str());
            pItem->AdjustHeightToText();
            UIDesc->AddWindow(pItem, true);
        }
        TryAddConditionInfo(*pInvItem, pCompareItem);
        TryAddWpnInfo(*pInvItem, pCompareItem);
        TryAddArtefactInfo(pInvItem->object().cNameSect());
        TryAddOutfitInfo(*pInvItem, pCompareItem);
        TryAddUpgradeInfo(*pInvItem);
        TryAddBoosterInfo(*pInvItem);

        if (m_b_FitToHeight)
        {
            UIDesc->SetWndSize(Fvector2().set(UIDesc->GetWndSize().x, UIDesc->GetPadSize().y));
            Fvector2 new_size{};
            new_size.x = GetWndSize().x;
            new_size.y = UIDesc->GetWndPos().y + UIDesc->GetWndSize().y + 20.0f;
            new_size.x = _max(105.0f, new_size.x);
            new_size.y = _max(105.0f, new_size.y);

            SetWndSize(new_size);
            if (UIBackground)
                UIBackground->SetWndSize(new_size);
        }

        UIDesc->ScrollToBegin();
    }
    if (UIItemImage)
    {
        // the item's icon is its cell in icon mode (the 3D model or the 2D icon with a weapon's addons, as in the inventory lists): the
        // static takes the icon's inventory size, smaller to fit in its XML size
        const Frect rect = pInvItem->m_icon_params.texture_rect();
        const float w = rect.width() * UI().get_current_kx(), h = rect.height();
        const float scale = std::min({1.f, UIItemImageSize.x / std::max(w, 1.f), UIItemImageSize.y / std::max(h, 1.f)});
        UIItemImage->TextureOff();
        UIItemImage->SetWidth(w * scale);
        UIItemImage->SetHeight(h * scale);

        CUICellItem* cell = create_icon_cell_item(pInvItem);
        cell->SetAutoDelete(true);
        cell->SetWindowName(item_icon_cell_name);
        cell->InitIcon(UIItemImage);
    }
}

void CUIItemInfo::TryAddConditionInfo(CInventoryItem& pInvItem, CInventoryItem* pCompareItem)
{
    if (pInvItem.IsUsingCondition())
    {
        //		UIConditionWnd->SetInfo( pCompareItem, pInvItem );
        //		UIDesc->AddWindow( UIConditionWnd, false );
    }
}

void CUIItemInfo::TryAddWpnInfo(CInventoryItem& pInvItem, CInventoryItem* pCompareItem)
{
    if (UIWpnParams->Check(pInvItem.object().cNameSect()))
    {
        UIWpnParams->SetInfo(pCompareItem, pInvItem);
        UIDesc->AddWindow(UIWpnParams, false);

        if (UIWpnAddons->SetInfo(pInvItem))
            UIDesc->AddWindow(UIWpnAddons, false);
    }
}

void CUIItemInfo::TryAddArtefactInfo(const shared_str& af_section)
{
    if (UIArtefactParams->Check(af_section))
    {
        UIArtefactParams->SetInfo(af_section);
        UIDesc->AddWindow(UIArtefactParams, false);
    }
}

void CUIItemInfo::TryAddOutfitInfo(CInventoryItem& pInvItem, CInventoryItem* pCompareItem)
{
    CCustomOutfit* outfit = smart_cast<CCustomOutfit*>(&pInvItem);
    CHelmet* helmet = smart_cast<CHelmet*>(&pInvItem);
    if (outfit && UIOutfitInfo)
    {
        CCustomOutfit* comp_outfit = smart_cast<CCustomOutfit*>(pCompareItem);
        UIOutfitInfo->UpdateInfo(outfit, comp_outfit);
        UIDesc->AddWindow(UIOutfitInfo, false);
    }
    if (helmet && UIOutfitInfo)
    {
        CHelmet* comp_helmet = smart_cast<CHelmet*>(pCompareItem);
        UIOutfitInfo->UpdateInfo(helmet, comp_helmet);
        UIDesc->AddWindow(UIOutfitInfo, false);
    }
}

void CUIItemInfo::TryAddUpgradeInfo(CInventoryItem& pInvItem)
{
    if (pInvItem.upgardes().size() && UIProperties)
    {
        UIProperties->set_item_info(pInvItem);
        UIDesc->AddWindow(UIProperties, false);
    }
}

void CUIItemInfo::TryAddBoosterInfo(CInventoryItem& pInvItem)
{
    CEatableItem* food = smart_cast<CEatableItem*>(&pInvItem);
    if (food && UIBoosterInfo)
    {
        UIBoosterInfo->SetInfo(pInvItem.object().cNameSect());
        UIDesc->AddWindow(UIBoosterInfo, false);
    }
}

void CUIItemInfo::Draw()
{
    if (m_pInvItem)
        inherited::Draw();
}
