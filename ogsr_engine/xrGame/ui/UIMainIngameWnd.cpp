#include "stdafx.h"

#include "UIMainIngameWnd.h"
#include "UIMessagesWindow.h"
#include "../UIZoneMap.h"

#include <dinput.h>
#include "../xr_3da/xr_input.h"
#include "../Actor.h"
#include "../ActorCondition.h"
#include "../EntityCondition.h"
#include "../CustomOutfit.h"
#include "../ActorHelmet.h"
#include "../PDA.h"
#include "../xrServerEntities/character_info.h"
#include "../Inventory.h"
#include "../UIGameSP.h"
#include "../WeaponMagazined.h"
#include "../Missile.h"
#include "../Grenade.h"
#include "../xrServerEntities/xrServer_objects_ALife.h"
#include "../alife_simulator.h"
#include "../alife_object_registry.h"
#include "../game_cl_base.h"
#include "../Level.h"
#include "../seniority_hierarchy_holder.h"

#include "date_time.h"
#include "../xrServerEntities/xrServer_Objects_ALife_Monsters.h"
#include "../../xr_3da/LightAnimLibrary.h"

#include "UIInventoryUtilities.h"
#include "UIHelper.h"
#include "UIMotionIcon.h"

#include "UIXmlInit.h"
#include "UIPdaMsgListItem.h"
#include "UIPdaWnd.h"
#include "../alife_registry_wrappers.h"

#include "../string_table.h"

#ifdef DEBUG
#include "../attachable_item.h"
#include "../../xr_3da/xr_input.h"
#endif

#include "UIScrollView.h"
#include "map_hint.h"
#include "../game_news.h"

#include "static_cast_checked.hpp"
#include "UIHudStatesWnd.h"
#include "UIActorMenu.h"
#include "UIMultiElement.h"

#include "../Include/xrRender/Kinematics.h"

using namespace InventoryUtilities;
// BOOL		g_old_style_ui_hud			= FALSE;
const u32 g_clWhite = 0xffffffff;

#define DEFAULT_MAP_SCALE 1.f

#define C_SIZE 0.025f
#define NEAR_LIM 0.5f

#define SHOW_INFO_SPEED 0.5f
#define HIDE_INFO_SPEED 10.f

constexpr auto C_ON_ENEMY = color_xrgb(0xff, 0, 0);
constexpr auto C_DEFAULT = color_xrgb(0xff, 0xff, 0xff);

#define MAININGAME_XML "maingame.xml"

CUIMainIngameWnd::CUIMainIngameWnd() : /*m_pGrenade(nullptr),m_pItem(nullptr),*/ m_pPickUpItem(nullptr), m_pMPChatWnd(nullptr), UIArtefactIcon(nullptr), m_pMPLogWnd(nullptr)
{
    UIZoneMap = xr_new<CUIZoneMap>();
}

#include "UIProgressShape.h"
#include "UICellItem.h"
#include "UICellItemFactory.h"

// the window in a HUD quick slot holding the item's cell (under the counter)
constexpr LPCSTR quick_slot_icon_holder_name = "item_icon_holder";
extern CUIProgressShape* g_MissileForceShape;

CUIMainIngameWnd::~CUIMainIngameWnd()
{
    DestroyFlashingIcons();
    xr_delete(UIZoneMap);
    HUD_SOUND_ITEM::DestroySound(m_contactSnd);
    xr_delete(g_MissileForceShape);
    xr_delete(UIWeaponJammedIcon);
    xr_delete(UIInvincibleIcon);
    xr_delete(UIArtefactIcon);
}

void CUIMainIngameWnd::Init()
{
    CUIXml uiXml;
    uiXml.Load(CONFIG_PATH, UI_PATH, MAININGAME_XML);

    CUIXmlInit xml_init;
    xml_init.InitWindow(uiXml, "main", 0, this);

    Enable(false);

    //	AttachChild					(&UIStaticHealth);	xml_init.InitStatic			(uiXml, "static_health", 0, &UIStaticHealth);
    //	AttachChild					(&UIStaticArmor);	xml_init.InitStatic			(uiXml, "static_armor", 0, &UIStaticArmor);
    //	AttachChild					(&UIWeaponBack);
    //	xml_init.InitStatic			(uiXml, "static_weapon", 0, &UIWeaponBack);

    /*	UIWeaponBack.AttachChild	(&UIWeaponSignAmmo);
        xml_init.InitStatic			(uiXml, "static_ammo", 0, &UIWeaponSignAmmo);
        UIWeaponSignAmmo.SetEllipsis	(CUIStatic::eepEnd, 2);

        UIWeaponBack.AttachChild	(&UIWeaponIcon);
        xml_init.InitStatic			(uiXml, "static_wpn_icon", 0, &UIWeaponIcon);
        UIWeaponIcon.SetShader		(GetEquipmentIconsShader());
        UIWeaponIcon_rect			= UIWeaponIcon.GetWndRect();
    */	//---------------------------------------------------------
    UIPickUpItemIcon = UIHelper::CreateStatic(uiXml, "pick_up_item", this);
    UIPickUpItemIcon->SetShader(GetEquipmentIconsShader());

    m_iPickUpItemIconWidth = UIPickUpItemIcon->GetWidth();
    m_iPickUpItemIconHeight = UIPickUpItemIcon->GetHeight();
    m_iPickUpItemIconX = UIPickUpItemIcon->GetWndRect().left;
    m_iPickUpItemIconY = UIPickUpItemIcon->GetWndRect().top;
    //---------------------------------------------------------

    // индикаторы
    UIZoneMap->Init();

    // Подсказки, которые возникают при наведении прицела на объект
    UIStaticQuickHelp = UIHelper::CreateTextWnd(uiXml, "quick_info", this);

    uiXml.SetLocalRoot(uiXml.GetRoot());

    m_UIIcons = xr_new<CUIScrollView>();
    m_UIIcons->SetAutoDelete(true);
    xml_init.InitScrollView(uiXml, "icons_scroll_view", 0, m_UIIcons);
    AttachChild(m_UIIcons);

    m_ind_position_set = UIHelper::CreateStatic(uiXml, "indicator_line", this, false);
    if (m_ind_block_icon = UIHelper::CreateStatic(uiXml, "indicator_block_icon", this, false))
        m_ind_block_icon->Show(false);
    i_ind_max_icons = uiXml.ReadAttribInt("indicator_line", 0, "max_icons", 50);
    b_ind_is_vertical_attrib = uiXml.ReadAttribInt("indicator_line", 0, "vertical", 1) == 1;
    b_ind_show_text = uiXml.ReadAttribInt("indicator_line", 0, "show_text", 0) == 1;
    f_ind_pos_shift_add = uiXml.ReadAttribInt("indicator_line", 0, "pos_shift_add", 0.f);
    b_ind_dir_left = uiXml.ReadAttribInt("indicator_line", 0, "dir_left", 0) == 1;
    b_ind_dir_bottom = uiXml.ReadAttribInt("indicator_line", 0, "dir_bottom", 0) == 1;
    b_ind_cop_textures = uiXml.ReadAttribInt("indicator_line", 0, "use_cop_textures", 1) == 1;
    m_ind_health = UIHelper::CreateMultiElement(uiXml, "indicator_health", this, false);
    m_ind_power = UIHelper::CreateMultiElement(uiXml, "indicator_power", this, false);
    m_ind_bleeding = UIHelper::CreateMultiElement(uiXml, "indicator_bleeding", this, false);
    m_ind_radiation = UIHelper::CreateMultiElement(uiXml, "indicator_radiation", this, false);
    m_ind_starvation = UIHelper::CreateMultiElement(uiXml, "indicator_starvation", this, false);
    m_ind_thirst = UIHelper::CreateMultiElement(uiXml, "indicator_thirst", this, false);
    m_ind_weapon_broken = UIHelper::CreateMultiElement(uiXml, "indicator_weapon_broken", this, false);
    m_ind_helmet_broken = UIHelper::CreateMultiElement(uiXml, "indicator_helmet_broken", this, false);
    m_ind_outfit_broken = UIHelper::CreateMultiElement(uiXml, "indicator_outfit_broken", this, false);
    m_ind_overweight = UIHelper::CreateMultiElement(uiXml, "indicator_overweight", this, false);


    m_ind_boost_position_set = UIHelper::CreateStatic(uiXml, "indicator_booster_line", this, false);
    m_ind_boost_is_vertical_attrib = uiXml.ReadAttribInt("indicator_booster_line", 0, "vertical", 0) == 1;
    m_ind_boost_show_seconds = uiXml.ReadAttribInt("indicator_booster_line", 0, "show_time", 0) == 1;
    f_ind_boost_pos_shift_add = uiXml.ReadAttribInt("indicator_booster_line", 0, "pos_shift_add", 0.f);
    m_ind_boost_dir_left = uiXml.ReadAttribInt("indicator_booster_line", 0, "dir_left", 0) == 1;
    m_ind_boost_dir_bottom = uiXml.ReadAttribInt("indicator_booster_line", 0, "dir_bottom", 0) == 1;
    if (m_ind_boost_psy = UIHelper::CreateMultiElement(uiXml, "indicator_booster_psy", this, false))
        m_ind_boost_psy->Show(false);
    if (m_ind_boost_radia = UIHelper::CreateMultiElement(uiXml, "indicator_booster_radia", this, false))
        m_ind_boost_radia->Show(false);
    if (m_ind_boost_chem = UIHelper::CreateMultiElement(uiXml, "indicator_booster_chem", this, false))
        m_ind_boost_chem->Show(false);
    if (m_ind_boost_wound = UIHelper::CreateMultiElement(uiXml, "indicator_booster_wound", this, false))
        m_ind_boost_wound->Show(false);
    if (m_ind_boost_weight = UIHelper::CreateMultiElement(uiXml, "indicator_booster_weight", this, false))
        m_ind_boost_weight->Show(false);
    if (m_ind_boost_health = UIHelper::CreateMultiElement(uiXml, "indicator_booster_health", this, false))
        m_ind_boost_health->Show(false);
    if (m_ind_boost_power = UIHelper::CreateMultiElement(uiXml, "indicator_booster_power", this, false))
        m_ind_boost_power->Show(false);
    if (m_ind_boost_rad = UIHelper::CreateMultiElement(uiXml, "indicator_booster_rad", this, false))
        m_ind_boost_rad->Show(false);
    if (m_ind_boost_satiety = UIHelper::CreateMultiElement(uiXml, "indicator_booster_satiety", this, false))
        m_ind_boost_satiety->Show(false);
    if (m_ind_boost_thirst = UIHelper::CreateMultiElement(uiXml, "indicator_booster_thirst", this, false))
        m_ind_boost_thirst->Show(false);

    UIWeaponJammedIcon = UIHelper::CreateStatic(uiXml, "weapon_jammed_static", nullptr);
    UIWeaponJammedIcon->Show(false);

    UIInvincibleIcon = UIHelper::CreateStatic(uiXml, "invincible_static", nullptr);
    UIInvincibleIcon->Show(false);

    shared_str warningStrings[7] = {"jammed",
                                    "radiation",
                                    "wounds",
                                    "starvation",
                                    "fatigue",
                                    "invincible"
                                    "artefact"};

    // Загружаем пороговые значения для индикаторов
    EWarningIcons j = ewiWeaponJammed;
    while (j < ewiInvincible)
    {
        // Читаем данные порогов для каждого индикатора
        shared_str cfgRecord = pSettings->r_string("main_ingame_indicators_thresholds", *warningStrings[static_cast<int>(j) - 1]);
        u32 count = _GetItemCount(*cfgRecord);

        char singleThreshold[8];
        float f = 0;
        for (u32 k = 0; k < count; ++k)
        {
            _GetItem(*cfgRecord, k, singleThreshold);
            sscanf(singleThreshold, "%f", &f);

            m_Thresholds[j].push_back(f);
        }

        j = static_cast<EWarningIcons>(j + 1);
    }

    // Flashing icons initialize
    uiXml.SetLocalRoot(uiXml.NavigateToNode("flashing_icons"));
    InitFlashingIcons(&uiXml);

    uiXml.SetLocalRoot(uiXml.GetRoot());

    UIMotionIcon = xr_new<CUIMotionIcon>();
    UIMotionIcon->SetAutoDelete(true);
    UIZoneMap->MapFrame()->AttachChild(UIMotionIcon);
    UIMotionIcon->Init(UIZoneMap->MapFrame()->GetWndRect());

    UIStaticDiskIO = UIHelper::CreateStatic(uiXml, "disk_io", this);

    m_ui_hud_states = xr_new<CUIHudStatesWnd>();
    m_ui_hud_states->SetAutoDelete(true);
    AttachChild(m_ui_hud_states);
    m_ui_hud_states->InitFromXml(uiXml, "hud_states");

    for (int i = 0; i < 4; i++)
    {
        m_quick_slots_icons.push_back(xr_new<CUIStatic>());
        m_quick_slots_icons.back()->SetAutoDelete(true);
        AttachChild(m_quick_slots_icons.back());
        string32 path;
        xr_sprintf(path, "quick_slot%d", i);
        CUIXmlInit::InitStatic(uiXml, path, 0, m_quick_slots_icons.back());
        // the holder of the item's cell (UpdateQuickSlots), before the counter: the counter is drawn over the icon
        CUIWindow* holder = xr_new<CUIWindow>();
        holder->SetAutoDelete(true);
        holder->SetWindowName(quick_slot_icon_holder_name);
        holder->SetWndSize(m_quick_slots_icons.back()->GetWndSize());
        m_quick_slots_icons.back()->AttachChild(holder);
        xr_sprintf(path, "%s:counter", path);
        UIHelper::CreateStatic(uiXml, path, m_quick_slots_icons.back());
    }
    m_QuickSlotText1 = UIHelper::CreateTextWnd(uiXml, "quick_slot0_text", this);
    m_QuickSlotText2 = UIHelper::CreateTextWnd(uiXml, "quick_slot1_text", this);
    m_QuickSlotText3 = UIHelper::CreateTextWnd(uiXml, "quick_slot2_text", this);
    m_QuickSlotText4 = UIHelper::CreateTextWnd(uiXml, "quick_slot3_text", this);

    HUD_SOUND_ITEM::LoadSound("maingame_ui", "snd_new_contact", m_contactSnd, SOUND_TYPE_IDLE);
}

float UIStaticDiskIO_start_time = 0.0f;
void CUIMainIngameWnd::Draw()
{
    CActor* pActor = smart_cast<CActor*>(Level().CurrentViewEntity());

    // show IO icon
    bool IOActive = (FS.dwOpenCounter > 0);
    if (IOActive)
        UIStaticDiskIO_start_time = Device.fTimeGlobal;

    if ((UIStaticDiskIO_start_time + 1.0f) < Device.fTimeGlobal)
        UIStaticDiskIO->Show(false);
    else
    {
        u32 alpha = clampr(iFloor(255.f * (1.f - (Device.fTimeGlobal - UIStaticDiskIO_start_time) / 1.f)), 0, 255);
        UIStaticDiskIO->Show(true);
        UIStaticDiskIO->SetTextureColor(color_rgba(255, 255, 255, alpha));
    }
    FS.dwOpenCounter = 0;

    if (!pActor || !pActor->g_Alive())
        return;

    UIMotionIcon->SetNoise((s16)(0xffff & iFloor(pActor->m_snd_noise * 100)));

    UIMotionIcon->Draw();

    UIZoneMap->visible = true;
    UIZoneMap->Render();

    bool tmp = UIMotionIcon->IsShown();
    UIMotionIcon->Show(false);
    CUIWindow::Draw();
    UIMotionIcon->Show(tmp);

    RenderQuickInfos();
    DrawCarUseProgress(pActor);
}

void CUIMainIngameWnd::SetMPChatLog(CUIWindow* pChat, CUIWindow* pLog)
{
    m_pMPChatWnd = pChat;
    m_pMPLogWnd = pLog;
}

void CUIMainIngameWnd::Update()
{
    CUIWindow::Update();
    CActor* pActor = smart_cast<CActor*>(Level().CurrentViewEntity());

    if (m_pMPChatWnd)
        m_pMPChatWnd->Update();

    if (m_pMPLogWnd)
        m_pMPLogWnd->Update();

    if (!pActor)
        return;

    UIZoneMap->Update();

    UpdatePickUpItem();

    if (Device.dwFrame % 10)
        return;

    if (GodMode())
    {
        SetWarningIconColor(ewiInvincible, 0xffffffff);
    }
    else
    {
        SetWarningIconColor(ewiInvincible, 0x00ffffff);
    }

    UpdateMainIndicators();
} // update

bool CUIMainIngameWnd::OnKeyboardPress(int dik)
{
    const bool shift = pInput->iGetAsyncKeyState(DIK_LSHIFT) || pInput->iGetAsyncKeyState(DIK_RSHIFT);
    const auto bind = get_binded_action(dik);

    if (bind == kHIDEHUD)
    {
        if (shift)
        {
            UIZoneMap->ZoomOut();
        }
        else
        {
            CurrentGameUI()->ShowGameIndicators(false);
        }
        return true;
    }
    else if (bind == kSHOWHUD)
    {
        if (shift)
        {
            UIZoneMap->ZoomIn();
        }
        else
        {
            CurrentGameUI()->ShowGameIndicators(true);
        }
        return true;
    }

    return false;
}

void CUIMainIngameWnd::RenderQuickInfos()
{
    CActor* pActor = smart_cast<CActor*>(Level().CurrentViewEntity());
    if (!pActor)
        return;

    static CGameObject* pObject = nullptr;
    LPCSTR actor_action = pActor->GetDefaultActionForObject();
    UIStaticQuickHelp->Show(nullptr != actor_action);

    if (nullptr != actor_action)
    {
        if (_stricmp(actor_action, UIStaticQuickHelp->GetText()))
            UIStaticQuickHelp->SetTextST(actor_action);
    }

    if (pObject != pActor->ObjectWeLookingAt())
    {
        UIStaticQuickHelp->SetTextST(actor_action ? actor_action : " ");
        UIStaticQuickHelp->ResetColorAnimation();
        pObject = pActor->ObjectWeLookingAt();
    }
}

void CUIMainIngameWnd::ReceiveNews(GAME_NEWS_DATA* news)
{
    VERIFY(news->texture_name.size());

    CurrentGameUI()->m_pMessagesWnd->AddIconedPdaMessage(news);
    CurrentGameUI()->UpdatePda();
}

void CUIMainIngameWnd::SetWarningIconColorUI(CUIStatic* s, const u32 cl)
{
    int bOn = (cl >> 24);
    bool bIsShown = s->IsShown();

    if (bOn)
    {
        s->SetTextureColor(cl);
    }

    if (bOn && !bIsShown)
    {
        m_UIIcons->AddWindow(s, false);
        s->Show(true);
    }

    if (!bOn && bIsShown)
    {
        m_UIIcons->RemoveWindow(s);
        s->Show(false);
    }
}

void CUIMainIngameWnd::SetWarningIconColor(EWarningIcons icon, const u32 cl)
{
    bool bMagicFlag = true;

    // Задаем цвет требуемой иконки
    switch (icon)
    {
    case ewiAll: bMagicFlag = false;
    case ewiWeaponJammed:
        SetWarningIconColorUI(UIWeaponJammedIcon, cl);
        if (bMagicFlag)
            break;

        /*	case ewiRadiation:
                SetWarningIconColorUI	(&UIRadiaitionIcon, cl);
                if (bMagicFlag) break;
            case ewiWound:
                SetWarningIconColorUI	(&UIWoundIcon, cl);
                if (bMagicFlag) break;

            case ewiStarvation:
                SetWarningIconColorUI	(&UIStarvationIcon, cl);
                if (bMagicFlag) break;
            case ewiPsyHealth:
                SetWarningIconColorUI	(&UIPsyHealthIcon, cl);
                if (bMagicFlag) break;
        */
    case ewiInvincible:
        SetWarningIconColorUI(UIInvincibleIcon, cl);
        if (bMagicFlag)
            break;
        break;
    case ewiArtefact: SetWarningIconColorUI(UIArtefactIcon, cl); break;

    default: R_ASSERT(!"Unknown warning icon type");
    }
}

void CUIMainIngameWnd::TurnOffWarningIcon(EWarningIcons icon) { SetWarningIconColor(icon, 0x00ffffff); }

void CUIMainIngameWnd::SetFlashIconState_(EFlashingIcons type, bool enable, bool fatal /*= true*/)
{
    // Включаем анимацию требуемой иконки
    FlashingIcons_it icon = m_FlashingIcons.find(type);
    shared_str iconType{};

    switch (type)
    {
    case 0: iconType = "pda"; break;
    case 1: iconType = "encyclopedia"; break;
    case 2: iconType = "journal"; break;
    case 3: iconType = "mail"; break;
    default: Msg("! [%s]: Unknown flashing icon type: [%s]", __FUNCTION__, iconType.c_str());
    }

    if (icon == m_FlashingIcons.end())
    {
        if (fatal)
            R_ASSERT3(false, "Flashing icon with this type not existed!", iconType.c_str());

        return;
    }

    icon->second->Show(enable);
}

void CUIMainIngameWnd::InitFlashingIcons(CUIXml* node)
{
    const char* const flashingIconNodeName = "flashing_icon";
    int staticsCount = node->GetNodesNum("", 0, flashingIconNodeName);

    CUIXmlInit xml_init;
    CUIStatic* pIcon = nullptr;
    // Пробегаемся по всем нодам и инициализируем из них статики
    for (int i = 0; i < staticsCount; ++i)
    {
        pIcon = xr_new<CUIStatic>();
        xml_init.InitStatic(*node, flashingIconNodeName, i, pIcon);
        shared_str iconType = node->ReadAttrib(flashingIconNodeName, i, "type", "none");

        // Теперь запоминаем иконку и ее тип
        EFlashingIcons type = efiPdaTask;

        if (iconType == "pda")
            type = efiPdaTask;
        else if (iconType == "mail")
            type = efiMail;
        else if (iconType == "encyclopedia")
            type = efiEncyclopedia;
        else
            R_ASSERT(!"Unknown type of mainingame flashing icon");

        R_ASSERT2(m_FlashingIcons.find(type) == m_FlashingIcons.end(), "Flashing icon with this type already exists");

        CUIStatic*& val = m_FlashingIcons[type];
        val = pIcon;

        AttachChild(pIcon);
        pIcon->Show(false);
    }
}

void CUIMainIngameWnd::DestroyFlashingIcons()
{
    for (FlashingIcons_it it = m_FlashingIcons.begin(); it != m_FlashingIcons.end(); ++it)
    {
        DetachChild(it->second);
        xr_delete(it->second);
    }

    m_FlashingIcons.clear();
}

void CUIMainIngameWnd::UpdateFlashingIcons()
{
    for (FlashingIcons_it it = m_FlashingIcons.begin(); it != m_FlashingIcons.end(); ++it)
    {
        it->second->Update();
    }
}

void CUIMainIngameWnd::AnimateContacts(bool b_snd)
{
    UIZoneMap->Counter_ResetClrAnimation();

    if (b_snd)
        HUD_SOUND_ITEM::PlaySound(m_contactSnd, Fvector().set(0, 0, 0), 0, true);
}

void CUIMainIngameWnd::SetPickUpItem(CInventoryItem* PickUpItem) { m_pPickUpItem = PickUpItem; };

void CUIMainIngameWnd::UpdatePickUpItem()
{
    if (!m_pPickUpItem || !Level().CurrentViewEntity() || !smart_cast<CActor*>(Level().CurrentViewEntity()))
    {
        if (UIPickUpItemIcon->IsShown())
        {
            UIPickUpItemIcon->Show(false);
            UIPickUpItemIcon->DetachAll();
        }
        return;
    }

    // the icon is the item's cell in icon mode (its 3D model, or the 2D icon with a weapon's addons), half transparent; made again for
    // another item (called every frame)
    auto* cell = smart_cast<CUICellItem*>(UIPickUpItemIcon->FindChild(item_icon_cell_name));
    if (!cell || cell->object() != m_pPickUpItem)
    {
        // the static takes the icon's inventory size, smaller to fit in its XML size, centred in it
        const float x_size = m_pPickUpItem->GetInvGridRect().x2 * UI().inv_grid_40_kx() * UI().get_current_kx();
        const float y_size = m_pPickUpItem->GetInvGridRect().y2 * UI().inv_grid_40_kx();
        UIPickUpItemIcon->SetWndSize(Fvector2().set(x_size, y_size));
        UIPickUpItemIcon->SetWndPos(Fvector2().set(m_iPickUpItemIconX + (m_iPickUpItemIconWidth - UIPickUpItemIcon->GetWidth()) / 2.0f,
                                                   m_iPickUpItemIconY + (m_iPickUpItemIconHeight - UIPickUpItemIcon->GetHeight()) / 2.0f));

        UIPickUpItemIcon->TextureOff();
        UIPickUpItemIcon->DetachAll();
        cell = create_icon_cell_item(m_pPickUpItem);
        cell->SetAutoDelete(true);
        cell->SetWindowName(item_icon_cell_name);
        cell->SetTextureColor(color_rgba(255, 255, 255, 192));
        cell->InitIcon(UIPickUpItemIcon);
    }

    UIPickUpItemIcon->Show(true);
};

void CUIMainIngameWnd::OnConnected()
{
    UIZoneMap->SetupCurrentMap();
    if (m_ui_hud_states)
    {
        m_ui_hud_states->on_connected();
    }
}

void CUIMainIngameWnd::OnSectorChanged(IRender_Sector::sector_id_t sector) { UIZoneMap->OnSectorChanged(sector); }

void CUIMainIngameWnd::reset_ui()
{
    m_pPickUpItem = nullptr;
    UIMotionIcon->ResetVisibility();
    if (m_ui_hud_states)
    {
        m_ui_hud_states->reset_ui();
    }
}

void CUIMainIngameWnd::ShowZoneMap(bool status) { UIZoneMap->visible = status; }

void CUIMainIngameWnd::DrawZoneMap() { UIZoneMap->Render(); }

void CUIMainIngameWnd::UpdateZoneMap() { UIZoneMap->Update(); }

void CUIMainIngameWnd::UpdateMainIndicators()
{
    CActor* pActor = smart_cast<CActor*>(Level().CurrentViewEntity());
    if (!pActor)
        return;

    UpdateQuickSlots();
    UpdateIndicatorsIcons(pActor);

    CurrentGameUI()->PdaMenu().UpdateRankingWnd();
}

void CUIMainIngameWnd::UpdateIndicatorsIcons(CActor* actor)
{
    Fvector2 pos{};
    float pos_shift = 0.0f, pos_fixed = 0.0f;
    int icons_count = 0;
    if (m_ind_position_set)
    {
        pos_shift = b_ind_is_vertical_attrib ? m_ind_position_set->GetWndPos().y : m_ind_position_set->GetWndPos().x;
        pos_fixed = b_ind_is_vertical_attrib ? m_ind_position_set->GetWndPos().x : m_ind_position_set->GetWndPos().y;
    }
    string64 temp{};

    u8 flags = 0;
    flags |= LA_CYCLIC;
    flags |= LA_ONLYALPHA;
    flags |= LA_TEXTURECOLOR;

    auto create_indicator = [&](CUIMultiElement* ind_name, float state, const char* texture, const float state_crit = 0.0f, const bool reverse = false,
                                const bool blink = false, const bool item = false) {
        if (ind_name)
        {
            float state_koef = fis_zero(state_crit, EPS) ? state : 
                (state - state_crit) / (state >= state_crit ? 1.0f - state_crit : state_crit); // div 0????

            bool state_hide = reverse ? state_koef > 0.5f : fis_zero(state_koef, EPS);
            bool state_green = reverse ? state_koef > 0.0f : state_koef < 0.35f;
            bool state_yellow = reverse ? state_koef > -0.5f : state_koef < 0.7f;

            if (ind_name == m_ind_overweight)
            {
                state_hide = state < (state_crit - 15.0f);
                state_green = state < (state_crit - 7.5f); // false; 
                state_yellow = state < state_crit;
            }

            if (item)
            {
                if (ind_name == m_ind_weapon_broken)
                {
                    u16 slot = actor->inventory().GetActiveSlot();
                    if (slot == KNIFE_SLOT || slot == INV_SLOT_2 || slot == INV_SLOT_3)
                    {
                        if (auto item_weapon = smart_cast<CWeapon*>(actor->inventory().ItemFromSlot(slot)))
                        {
                            state = item_weapon->GetCondition();
                            float start_misf_cond = item_weapon->GetMisfireStartCondition();
                            float end_misf_cond = item_weapon->GetMisfireEndCondition();

                            state_hide = state > start_misf_cond;
                            state_green = state > ((start_misf_cond + end_misf_cond) / 2);
                            state_yellow = state > end_misf_cond;
                        }
                    }
                }
                else
                {
                    if (ind_name == m_ind_helmet_broken)
                    {
                        if (auto item_helmet = actor->GetHelmet())
                            state = item_helmet->GetCondition();
                    }
                    else
                    {
                        if (auto item_outfit = actor->GetOutfit())
                            state = item_outfit->GetCondition();
                    }

                    state_hide = state > 0.75f;
                    state_green = state > 0.5f;
                    state_yellow = state > 0.25f;
                }
            }

            if (state_hide)
            {
                ind_name->Show(false);
                if (b_ind_cop_textures && blink)
                    ind_name->ResetColorAnimation();
            }
            else
            {
                ind_name->Show(true);
                if (b_ind_cop_textures)
                {
                    if (state_green)
                    {
                        xr_strconcat(temp, texture, "_green");
                        ind_name->InitTexture(temp);
                        if (blink)
                            ind_name->SetColorAnimation("ui_slow_blinking_alpha", flags);
                    }
                    else if (state_yellow)
                    {
                        xr_strconcat(temp, texture, "_yellow");
                        ind_name->InitTexture(temp);
                        if (blink)
                            ind_name->SetColorAnimation("ui_medium_blinking_alpha", flags);
                    }
                    else
                    {
                        xr_strconcat(temp, texture, "_red");
                        ind_name->InitTexture(temp);
                        if (blink)
                            ind_name->SetColorAnimation("ui_fast_blinking_alpha", flags);
                    }
                }
                ind_name->SetIconInfo(state, 1.0f);

                if (m_ind_position_set)
                {
                    //pos.set(ind_name->GetWndPos());
                    pos.x = b_ind_is_vertical_attrib ? pos_fixed : pos_shift;
                    pos.y = b_ind_is_vertical_attrib ? pos_shift : pos_fixed;

                    if ((icons_count < i_ind_max_icons))
                    {
                        if (m_ind_block_icon)
                            m_ind_block_icon->Show(false);

                        ind_name->SetWndPos(pos);
                        if (b_ind_show_text)
                        {
                            string16 buf = {};
                            xr_sprintf(buf, "%.0f", std::trunc(state * 100.f));
                            ind_name->TextItemControl()->SetText(buf);
                        }

                        if (b_ind_is_vertical_attrib)
                            (b_ind_dir_bottom) ? pos_shift += ((ind_name->GetWndSize().y) + f_ind_pos_shift_add) : pos_shift -= ((ind_name->GetWndSize().y) + f_ind_pos_shift_add);
                        else
                            (b_ind_dir_left) ? pos_shift -= ((ind_name->GetWndSize().x) + f_ind_pos_shift_add) : pos_shift += ((ind_name->GetWndSize().x) + f_ind_pos_shift_add);
                    }
                    else
                    {
                        if (m_ind_block_icon)
                        {
                            m_ind_block_icon->Show(true);
                            m_ind_block_icon->SetWndPos(pos);
                        }
                    }

                    // if (ind_name->IsShown())
                    icons_count += 1;
                }
            }
        }
    };

    create_indicator(m_ind_health, actor->conditions().GetHealth(), "ui_inGame2_circle_health", 0.0f);
    create_indicator(m_ind_power, actor->conditions().GetPower(), "ui_inGame2_circle_power", 0.0f);
    create_indicator(m_ind_bleeding, actor->conditions().BleedingSpeed(), "ui_inGame2_circle_bloodloose", 0.0f, false, true);
    create_indicator(m_ind_radiation, actor->conditions().GetRadiation(), "ui_inGame2_circle_radiation", 0.0f, false, true);
    create_indicator(m_ind_starvation, actor->conditions().GetSatiety(), "ui_inGame2_circle_hunger", actor->conditions().SatietyCritical(), true);
    create_indicator(m_ind_thirst, actor->conditions().GetThirst(), "ui_inGame2_circle_thirst", 0.0f, true);
    create_indicator(m_ind_outfit_broken, 1.0f, "ui_inGame2_circle_Armorbroken", 0.0f, true, false, true);
    create_indicator(m_ind_helmet_broken, 1.0f, "ui_inGame2_circle_Helmetbroken", 0.0f, true, false, true);
    create_indicator(m_ind_weapon_broken, 1.0f, "ui_inGame2_circle_Gunbroken", 0.0f, true, false, true);
    create_indicator(m_ind_overweight, actor->inventory().TotalWeight(), "ui_inGame2_circle_Overweight", actor->MaxWalkWeight());
}


void CUIMainIngameWnd::UpdateQuickSlots()
{
    string32 tmp;
    LPCSTR str = CStringTable().translate("quick_use_str_1").c_str();
    strncpy_s(tmp, sizeof(tmp), str, 3);
    if (tmp[2] == ',')
        tmp[1] = '\0';
    m_QuickSlotText1->SetTextST(tmp);

    str = CStringTable().translate("quick_use_str_2").c_str();
    strncpy_s(tmp, sizeof(tmp), str, 3);
    if (tmp[2] == ',')
        tmp[1] = '\0';
    m_QuickSlotText2->SetTextST(tmp);

    str = CStringTable().translate("quick_use_str_3").c_str();
    strncpy_s(tmp, sizeof(tmp), str, 3);
    if (tmp[2] == ',')
        tmp[1] = '\0';
    m_QuickSlotText3->SetTextST(tmp);

    str = CStringTable().translate("quick_use_str_4").c_str();
    strncpy_s(tmp, sizeof(tmp), str, 3);
    if (tmp[2] == ',')
        tmp[1] = '\0';
    m_QuickSlotText4->SetTextST(tmp);

    CActor* pActor = smart_cast<CActor*>(Level().CurrentViewEntity());
    if (!pActor)
        return;

    for (u8 i = 0; i < 4; i++)
    {
        CUIStatic* wnd = smart_cast<CUIStatic*>(m_quick_slots_icons[i]->FindChild("counter"));
        CUIWindow* holder = m_quick_slots_icons[i]->FindChild(quick_slot_icon_holder_name);
        if (wnd && holder)
        {
            shared_str item_name = g_quick_use_slots[i];
            if (item_name.size())
            {
                u32 count = pActor->inventory().dwfGetSameItemCount(item_name.c_str(), true);
                string32 str;
                xr_sprintf(str, "x%d", count);
                wnd->TextItemControl()->SetText(str);
                wnd->Show(true);

                CUIStatic* main_slot = m_quick_slots_icons[i];
                const u32 icon_color = count ? color_rgba(255, 255, 255, 255) : color_rgba(255, 255, 255, 100);
                if (is_cell_item_section(item_name.c_str()))
                {
                    // the item's cell in icon mode (its 3D model or 2D icon, as in the inventory's quick slots), made again for another item
                    main_slot->TextureOff();
                    auto* cell = smart_cast<CUICellItem*>(holder->FindChild(item_icon_cell_name));
                    if (!cell || cell->object_section() != item_name)
                    {
                        holder->DetachAll();
                        cell = create_cell_item(item_name);
                        cell->SetAutoDelete(true);
                        cell->SetWindowName(item_icon_cell_name);
                        cell->InitIcon(holder);
                    }
                    cell->SetTextureColor(icon_color);
                }
                else
                {
                    holder->DetachAll();
                    main_slot->SetShader(InventoryUtilities::GetEquipmentIconsShader());
                    Frect texture_rect;
                    texture_rect.x1 = pSettings->r_float(item_name, "inv_grid_x") * UI().inv_grid_kx();
                    texture_rect.y1 = pSettings->r_float(item_name, "inv_grid_y") * UI().inv_grid_kx();
                    texture_rect.x2 = pSettings->r_float(item_name, "inv_grid_width") * UI().inv_grid_kx();
                    texture_rect.y2 = pSettings->r_float(item_name, "inv_grid_height") * UI().inv_grid_kx();
                    texture_rect.rb.add(texture_rect.lt);
                    main_slot->SetTextureRect(texture_rect);
                    main_slot->TextureOn();
                    main_slot->SetStretchTexture(true);
                }
                if (!count)
                {
                    wnd->SetTextureColor(color_rgba(255, 255, 255, 0));
                    wnd->TextItemControl()->SetTextColor(color_rgba(255, 255, 255, 0));
                }
                else
                {
                    wnd->SetTextureColor(color_rgba(255, 255, 255, 255));
                    wnd->TextItemControl()->SetTextColor(color_rgba(255, 255, 255, 255));
                }
                main_slot->SetTextureColor(icon_color);
            }
            else
            {
                wnd->Show(false);
                holder->DetachAll();
                m_quick_slots_icons[i]->SetTextureColor(color_rgba(255, 255, 255, 0));
                //				m_quick_slots_icons[i]->Show(false);
            }
        }
    }
}

void CUIMainIngameWnd::DrawMainIndicatorsForInventory()
{
    CActor* pActor = smart_cast<CActor*>(Level().CurrentViewEntity());
    if (!pActor)
        return;

    UpdateQuickSlots();
    UpdateBoosterIndicators(pActor->conditions().GetCurBoosterInfluences());

    for (int i = 0; i < 4; i++)
        m_quick_slots_icons[i]->Draw();

    m_QuickSlotText1->Draw();
    m_QuickSlotText2->Draw();
    m_QuickSlotText3->Draw();
    m_QuickSlotText4->Draw();

    if (m_ind_boost_psy->IsShown())
    {
        m_ind_boost_psy->Update();
        m_ind_boost_psy->Draw();
    }

    if (m_ind_boost_radia->IsShown())
    {
        m_ind_boost_radia->Update();
        m_ind_boost_radia->Draw();
    }

    if (m_ind_boost_chem->IsShown())
    {
        m_ind_boost_chem->Update();
        m_ind_boost_chem->Draw();
    }

    if (m_ind_boost_wound->IsShown())
    {
        m_ind_boost_wound->Update();
        m_ind_boost_wound->Draw();
    }

    if (m_ind_boost_weight->IsShown())
    {
        m_ind_boost_weight->Update();
        m_ind_boost_weight->Draw();
    }

    if (m_ind_boost_health->IsShown())
    {
        m_ind_boost_health->Update();
        m_ind_boost_health->Draw();
    }

    if (m_ind_boost_power->IsShown())
    {
        m_ind_boost_power->Update();
        m_ind_boost_power->Draw();
    }

    if (m_ind_boost_rad->IsShown())
    {
        m_ind_boost_rad->Update();
        m_ind_boost_rad->Draw();
    }

    if (m_ind_boost_satiety && m_ind_boost_satiety->IsShown())
    {
        m_ind_boost_satiety->Update();
        m_ind_boost_satiety->Draw();
    }

    if (m_ind_boost_thirst && m_ind_boost_thirst->IsShown())
    {
        m_ind_boost_thirst->Update();
        m_ind_boost_thirst->Draw();
    }
    m_ui_hud_states->DrawZoneIndicators();
}

void CUIMainIngameWnd::UpdateBoosterIndicators(const xr_map<EBoostParams, SBooster>& influences)
{
    Fvector2 pos{};
    float pos_shift = 0.0f, pos_fixed = 0.0f;
    if (m_ind_boost_position_set)
    {
        pos_shift = m_ind_boost_is_vertical_attrib ? m_ind_boost_position_set->GetWndPos().y : m_ind_boost_position_set->GetWndPos().x;
        pos_fixed = m_ind_boost_is_vertical_attrib ? m_ind_boost_position_set->GetWndPos().x : m_ind_boost_position_set->GetWndPos().y;
    }

    if (m_ind_boost_psy)
        m_ind_boost_psy->Show(false);
    if (m_ind_boost_radia)
        m_ind_boost_radia->Show(false);
    if (m_ind_boost_chem)
        m_ind_boost_chem->Show(false);
    if (m_ind_boost_wound)
        m_ind_boost_wound->Show(false);
    if (m_ind_boost_weight)
        m_ind_boost_weight->Show(false);
    if (m_ind_boost_health)
        m_ind_boost_health->Show(false);
    if (m_ind_boost_power)
        m_ind_boost_power->Show(false);
    if (m_ind_boost_rad)
        m_ind_boost_rad->Show(false);
    if (m_ind_boost_satiety)
        m_ind_boost_satiety->Show(false);
    if (m_ind_boost_thirst)
        m_ind_boost_thirst->Show(false);

    LPCSTR str_flag = "ui_slow_blinking_alpha";
    u8 flags = 0;
    flags |= LA_CYCLIC;
    flags |= LA_ONLYALPHA;
    flags |= LA_TEXTURECOLOR;

    
    
    auto create_booster_indicator = [&](CUIMultiElement* ind_name, const float boost_time, const float boost_time_max) {
        if (ind_name)
        {
            ind_name->Show(true);
            if (m_ind_boost_show_seconds)
            {
                string16 buf = {};
                xr_sprintf(buf, "%.0f", boost_time);
                ind_name->TextItemControl()->SetText(buf);
            }
            if (boost_time <= 3.0f)
                ind_name->SetColorAnimation(str_flag, flags);
            else
                ind_name->ResetColorAnimation();

            ind_name->SetIconInfo(boost_time, boost_time_max);

            if (m_ind_boost_position_set)
            {
                //pos.set(ind_name->GetWndPos());
                pos.x = m_ind_boost_is_vertical_attrib ? pos_fixed : pos_shift;
                pos.y = m_ind_boost_is_vertical_attrib ? pos_shift : pos_fixed;
                ind_name->SetWndPos(pos);
                if (m_ind_boost_is_vertical_attrib)
                {
                    (m_ind_boost_dir_bottom) ? pos_shift += ((ind_name->GetWndSize().y) + f_ind_boost_pos_shift_add) :
                                              pos_shift -= ((ind_name->GetWndSize().y) + f_ind_boost_pos_shift_add);
                }
                else
                {
                    (m_ind_boost_dir_left) ? pos_shift -= ((ind_name->GetWndSize().x) + f_ind_boost_pos_shift_add) :
                                            pos_shift += ((ind_name->GetWndSize().x) + f_ind_boost_pos_shift_add);
                }
            }
        }
    };

    
    for (auto& booster : influences)
    {
        switch (booster.second.m_type)
        {
        case eBoostHpRestore: {
            create_booster_indicator(m_ind_boost_health, booster.second.fBoostTime, booster.second.fBoostTimeMax);
        }
        break;
        case eBoostPowerRestore: {
            create_booster_indicator(m_ind_boost_power, booster.second.fBoostTime, booster.second.fBoostTimeMax);
        }
        break;
        case eBoostRadiationRestore: {
            create_booster_indicator(m_ind_boost_rad, booster.second.fBoostTime, booster.second.fBoostTimeMax);
        }
        break;
        case eBoostBleedingRestore: {
            create_booster_indicator(m_ind_boost_wound, booster.second.fBoostTime, booster.second.fBoostTimeMax);
        }
        break;
        case eBoostMaxWeight: {
            create_booster_indicator(m_ind_boost_weight, booster.second.fBoostTime, booster.second.fBoostTimeMax);
        }
        break;
        case eBoostRadiationImmunity:
        case eBoostRadiationProtection: {
            create_booster_indicator(m_ind_boost_radia, booster.second.fBoostTime, booster.second.fBoostTimeMax);
        }
        break;
        case eBoostTelepaticImmunity:
        case eBoostTelepaticProtection: {
            create_booster_indicator(m_ind_boost_psy, booster.second.fBoostTime, booster.second.fBoostTimeMax);
        }
        break;
        case eBoostChemicalBurnImmunity:
        case eBoostChemicalBurnProtection: {
            create_booster_indicator(m_ind_boost_chem, booster.second.fBoostTime, booster.second.fBoostTimeMax);
        }
        break;
        case eBoostSatietyRestore: {
            create_booster_indicator(m_ind_boost_satiety, booster.second.fBoostTime, booster.second.fBoostTimeMax);
        }
        break;
        case eBoostThirstRestore: {
            create_booster_indicator(m_ind_boost_thirst, booster.second.fBoostTime, booster.second.fBoostTimeMax);
        }
        break;
        }
    }
}

void CUIMainIngameWnd::DrawCarUseProgress(CActor* actor)
{
    // shown from a quarter of the hold on: a tap (opens a door) doesn't flash it
    const float progress = actor->CarUseProgress();
    if (progress < 0.25f)
        return;

    if (!m_car_use_shader->inited())
        m_car_use_shader->create("hud\\crosshair");

    // a solid ring of triangles with a soft edge (a band on each side fading to transparent, the antialiasing); each triangle is pushed in
    // both windings: the crosshair shader is made for lines and culled the ring drawn one way
    constexpr float radius = 18.f, thickness = 3.5f; // in UI units (1024 x 768)
    constexpr float feather = 1.2f; // pixels
    constexpr int segments = 128; // for the whole circle

    Fvector2 center;
    UI().ClientToScreenScaled(center, UI_BASE_WIDTH / 2.f, UI_BASE_HEIGHT / 2.f);
    const float k = UI().ClientToScreenScaledY(1.f);
    const float r_out = radius * k, r_in = (radius - thickness) * k;

    // one band between two radii and two angles (clockwise from the top), its colours at the inner and the outer radius
    const auto band = [&center](float ri, float ro, float a0, float a1, u32 ci, u32 co) {
        const float s0 = _sin(a0), c0 = _cos(a0), s1 = _sin(a1), c1 = _cos(a1);
        const Fvector2 i0{center.x + s0 * ri, center.y - c0 * ri}, i1{center.x + s1 * ri, center.y - c1 * ri};
        const Fvector2 o0{center.x + s0 * ro, center.y - c0 * ro}, o1{center.x + s1 * ro, center.y - c1 * ro};
        const auto tri = [](const Fvector2& p0, u32 cp0, const Fvector2& p1, u32 cp1, const Fvector2& p2, u32 cp2) {
            UIRender->PushPoint(p0.x, p0.y, 0, cp0, 0, 0);
            UIRender->PushPoint(p1.x, p1.y, 0, cp1, 0, 0);
            UIRender->PushPoint(p2.x, p2.y, 0, cp2, 0, 0);
            UIRender->PushPoint(p0.x, p0.y, 0, cp0, 0, 0);
            UIRender->PushPoint(p2.x, p2.y, 0, cp2, 0, 0);
            UIRender->PushPoint(p1.x, p1.y, 0, cp1, 0, 0);
        };
        tri(o0, co, i0, ci, o1, co);
        tri(i0, ci, i1, ci, o1, co);
    };

    // an arc of the ring: the solid band and its two soft edges
    const auto arc = [&](float a_end, u32 alpha) {
        const int n = std::max(1, iCeil(segments * a_end / PI_MUL_2));
        const u32 solid = color_rgba(255, 255, 255, alpha), clear = color_rgba(255, 255, 255, 0);
        UIRender->StartPrimitive(n * 3 * 12, IUIRender::ptTriList, UI().m_currentPointType);
        for (int s = 0; s < n; ++s)
        {
            const float a0 = a_end * s / n, a1 = a_end * (s + 1) / n;
            band(r_in, r_out, a0, a1, solid, solid);
            band(r_out, r_out + feather, a0, a1, solid, clear);
            band(r_in - feather, r_in, a0, a1, clear, solid);
        }
        UIRender->SetShader(*m_car_use_shader);
        UIRender->FlushPrimitive();
    };

    arc(PI_MUL_2, 60); // the whole ring, dim
    arc(PI_MUL_2 * progress, 235); // the held part, bright
}
