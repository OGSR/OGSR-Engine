#include "stdafx.h"

#include "UIMainIngameWnd.h"
#include "UIMessagesWindow.h"
#include "../UIZoneMap.h"

#include <dinput.h>
#include "../actor.h"
#include "../HUDManager.h"
#include "../PDA.h"
#include "../character_info.h"
#include "../inventory.h"
#include "../UIGameSP.h"
#include "../weaponmagazined.h"
#include "../missile.h"
#include "../Grenade.h"
#include "../xrServer_objects_ALife.h"
#include "../alife_simulator.h"
#include "../alife_object_registry.h"
#include "../game_cl_base.h"
#include "../level.h"
#include "../seniority_hierarchy_holder.h"

#include "../date_time.h"
#include "../xrServer_Objects_ALife_Monsters.h"
#include "../../xr_3da/LightAnimLibrary.h"

#include "UIInventoryUtilities.h"

#include "UIXmlInit.h"
#include "UIPdaMsgListItem.h"
#include "../alife_registry_wrappers.h"
#include "../actorcondition.h"

#include "../string_table.h"
#include "clsid_game.h"
#include "UIArtefactPanel.h"
#include "UICellItem.h"
#include "UICellItemFactory.h"
#include "UIMap.h"

#ifdef DEBUG
#include "../attachable_item.h"
#include "..\..\xr_3da\xr_input.h"
#endif

#include "UIScrollView.h"
#include "map_hint.h"
#include "UIColorAnimatorWrapper.h"
#include "../game_news.h"
#include "../xr_3da/xr_input.h"

using namespace InventoryUtilities;

#define DEFAULT_MAP_SCALE 1.f
#define MAININGAME_XML "maingame.xml"

static CUIMainIngameWnd* GetMainIngameWindow()
{
    if (g_hud)
    {
        CUI* pUI = g_hud->GetUI();
        if (pUI)
            return pUI->UIMainIngameWnd;
    }
    return nullptr;
}

static CUIStatic* warn_icon_list[8]{};

// alpet: для возможности внешнего контроля иконок (используется в NLC6 вместо типичных индикаторов). Никак не влияет на игру для остальных модов.
static bool external_icon_ctrl = false;

// позволяет расцветить иконку или изменить её размер
static bool SetupGameIcon(CUIMainIngameWnd::EWarningIcons icon, u32 cl, float width, float height)
{
    auto window = GetMainIngameWindow();
    if (!window)
    {
        Msg("!![SetupGameIcon] failed due GetMainIngameWindow() returned NULL");
        return false;
    }

    R_ASSERT(icon > 0 && icon < std::size(warn_icon_list), "!!Invalid first arg for setup_game_icon!");

    CUIStatic* sIcon = warn_icon_list[icon];

    if (width > 0 && height > 0)
    {
        sIcon->SetWidth(width);
        sIcon->SetHeight(height);
        sIcon->SetStretchTexture(cl > 0);
    }
    else
        window->SetWarningIconColor(icon, cl);

    external_icon_ctrl = true;
    return true;
}

CUIMainIngameWnd::CUIMainIngameWnd()
{
    m_pActor = NULL;
    m_pWeapon = NULL;
    m_pGrenade = NULL;
    m_pItem = NULL;
    UIZoneMap = xr_new<CUIZoneMap>();
    m_pPickUpItem = NULL;

    warn_icon_list[ewiWeaponJammed] = &UIWeaponJammedIcon;
    warn_icon_list[ewiRadiation] = &UIRadiaitionIcon;
    warn_icon_list[ewiWound] = &UIWoundIcon;
    warn_icon_list[ewiStarvation] = &UIStarvationIcon;
    warn_icon_list[ewiPsyHealth] = &UIPsyHealthIcon;
    warn_icon_list[ewiInvincible] = &UIInvincibleIcon;
    warn_icon_list[ewiThirst] = &UIThirstIcon;
}

#include "UIProgressShape.h"
extern CUIProgressShape* g_MissileForceShape;

CUIMainIngameWnd::~CUIMainIngameWnd()
{
    DestroyFlashingIcons();
    xr_delete(UIZoneMap);
    if (m_artefactPanel)
        xr_delete(m_artefactPanel);
    HUD_SOUND::DestroySound(m_contactSnd);
    xr_delete(g_MissileForceShape);
}

void CUIMainIngameWnd::Init()
{
    CUIXml uiXml;
    uiXml.Init(CONFIG_PATH, UI_PATH, MAININGAME_XML);

    CUIXmlInit xml_init;
    CUIWindow::Init(0, 0, UI_BASE_WIDTH, UI_BASE_HEIGHT);

    Enable(false);

    AttachChild(&UIStaticHealth);
    xml_init.InitStatic(uiXml, "static_health", 0, &UIStaticHealth);

    AttachChild(&UIStaticArmor);
    xml_init.InitStatic(uiXml, "static_armor", 0, &UIStaticArmor);

    AttachChild(&UIWeaponBack);
    xml_init.InitStatic(uiXml, "static_weapon", 0, &UIWeaponBack);

    UIWeaponBack.AttachChild(&UIWeaponSignAmmo);
    xml_init.InitStatic(uiXml, "static_ammo", 0, &UIWeaponSignAmmo);
    UIWeaponSignAmmo.SetElipsis(CUIStatic::eepEnd, 2);

    UIWeaponBack.AttachChild(&UIWeaponIcon);
    xml_init.InitStatic(uiXml, "static_wpn_icon", 0, &UIWeaponIcon);
    UIWeaponIcon.SetShader(GetEquipmentIconsShader());
    UIWeaponIcon_rect = UIWeaponIcon.GetWndRect();
    //---------------------------------------------------------
    AttachChild(&UIPickUpItemIcon);
    xml_init.InitStatic(uiXml, "pick_up_item", 0, &UIPickUpItemIcon);
    UIPickUpItemIcon.SetShader(GetEquipmentIconsShader());
    //	UIPickUpItemIcon.ClipperOn	();
    UIPickUpItemIcon.Show(false);

    m_iPickUpItemIconWidth = UIPickUpItemIcon.GetWidth();
    m_iPickUpItemIconHeight = UIPickUpItemIcon.GetHeight();
    m_iPickUpItemIconX = UIPickUpItemIcon.GetWndRect().left;
    m_iPickUpItemIconY = UIPickUpItemIcon.GetWndRect().top;
    //---------------------------------------------------------

    UIWeaponIcon.Enable(false);

    //индикаторы
    UIZoneMap->Init();
    UIZoneMap->SetScale(DEFAULT_MAP_SCALE);

    xml_init.InitStatic(uiXml, "static_pda_online", 0, &UIPdaOnline);
    UIZoneMap->Background()->AttachChild(&UIPdaOnline);

    //Полоса прогресса здоровья
    UIStaticHealth.AttachChild(&UIHealthBar);
    //.	xml_init.InitAutoStaticGroup(uiXml,"static_health", &UIStaticHealth);
    xml_init.InitProgressBar(uiXml, "progress_bar_health", 0, &UIHealthBar);

    //Полоса прогресса армора
    UIStaticArmor.AttachChild(&UIArmorBar);
    //.	xml_init.InitAutoStaticGroup(uiXml,"static_armor", &UIStaticArmor);
    xml_init.InitProgressBar(uiXml, "progress_bar_armor", 0, &UIArmorBar);

    // Подсказки, которые возникают при наведении прицела на объект
    AttachChild(&UIStaticQuickHelp);
    xml_init.InitStatic(uiXml, "quick_info", 0, &UIStaticQuickHelp);

    uiXml.SetLocalRoot(uiXml.GetRoot());

    m_UIIcons = xr_new<CUIScrollView>();
    m_UIIcons->SetAutoDelete(true);
    xml_init.InitScrollView(uiXml, "icons_scroll_view", 0, m_UIIcons);
    AttachChild(m_UIIcons);

    // Загружаем иконки
    xml_init.InitStatic(uiXml, "starvation_static", 0, &UIStarvationIcon);
    UIStarvationIcon.Show(false);

    xml_init.InitStatic(uiXml, "psy_health_static", 0, &UIPsyHealthIcon);
    UIPsyHealthIcon.Show(false);

    xml_init.InitStatic(uiXml, "weapon_jammed_static", 0, &UIWeaponJammedIcon);
    UIWeaponJammedIcon.Show(false);

    xml_init.InitStatic(uiXml, "radiation_static", 0, &UIRadiaitionIcon);
    UIRadiaitionIcon.Show(false);

    xml_init.InitStatic(uiXml, "wound_static", 0, &UIWoundIcon);
    UIWoundIcon.Show(false);

    xml_init.InitStatic(uiXml, "invincible_static", 0, &UIInvincibleIcon);
    UIInvincibleIcon.Show(false);

    if (Core.Features.test(xrCore::Feature::actor_thirst))
    {
        xml_init.InitStatic(uiXml, "thirst_static", 0, &UIThirstIcon);
        UIThirstIcon.Show(false);
    }

    constexpr const char* warningStrings[] = {
        "jammed",     "radiation", "wounds", "starvation",
        "fatigue", // PsyHealth ???
        "invincible", // Not used
        "thirst",
    };

    // Загружаем пороговые значения для индикаторов
    EWarningIcons i = ewiWeaponJammed;
    while (i <= (Core.Features.test(xrCore::Feature::actor_thirst) ? ewiThirst : ewiInvincible))
    {
        // Читаем данные порогов для каждого индикатора
        const char* cfgRecord = pSettings->r_string("main_ingame_indicators_thresholds", warningStrings[static_cast<int>(i) - 1]);
        u32 count = _GetItemCount(cfgRecord);

        char singleThreshold[8];
        float f = 0;
        for (u32 k = 0; k < count; ++k)
        {
            _GetItem(cfgRecord, k, singleThreshold);
            sscanf(singleThreshold, "%f", &f);

            m_Thresholds[i].push_back(f);
        }

        i = static_cast<EWarningIcons>(i + 1);

        if (i == ewiInvincible)
            i = static_cast<EWarningIcons>(i + 1);
    }

    // Flashing icons initialize
    uiXml.SetLocalRoot(uiXml.NavigateToNode("flashing_icons"));
    InitFlashingIcons(&uiXml);

    uiXml.SetLocalRoot(uiXml.GetRoot());

    AttachChild(&UICarPanel);
    xml_init.InitWindow(uiXml, "car_panel", 0, &UICarPanel);

    AttachChild(&UIMotionIcon);
    UIMotionIcon.Init();

    if (uiXml.NavigateToNode("artefact_panel"))
    {
        m_artefactPanel = xr_new<CUIArtefactPanel>();
        m_artefactPanel->InitFromXML(uiXml, "artefact_panel", 0);
        this->AttachChild(m_artefactPanel);
    }

    HUD_SOUND::LoadSound("maingame_ui", "snd_new_contact", m_contactSnd, SOUND_TYPE_IDLE);
}

float UIStaticDiskIO_start_time = 0.0f;

void CUIMainIngameWnd::Draw()
{
    if (!m_pActor)
        return;

    UIMotionIcon.SetNoise((s16)(0xffff & iFloor(m_pActor->m_snd_noise * 100.0f)));
    CUIWindow::Draw();
    UIZoneMap->Render();

    RenderQuickInfos();
}

void CUIMainIngameWnd::SetAmmoIcon(const shared_str& sect_name)
{
    if (!sect_name.size())
    {
        UIWeaponIcon.Show(false);
        return;
    }

    UIWeaponIcon.Show(true);
    // the same icon: kept (called every frame)
    if (sect_name == m_ammo_icon_section)
        return;
    m_ammo_icon_section = sect_name;

    // properties used by inventory menu
    CIconParams icon_params(sect_name);

    const float iGridWidth = icon_params.grid_width;

    // Хорошо бы по дефолту вкл. это, но требуется чтобы статик был норм настроен по координатам в ui, а в ориге и большинстве модов он прилеплен как попало.
    static const bool scalable = READ_IF_EXISTS(pSettings, r_bool, "dragdrop", "scalable_static_wpn_icon", false);
    float x, w, h;
    if (scalable)
    {
        // Включаем растяжение текстуры, чтобы движок правильно масштабировал её под размеры окна
        UIWeaponIcon.SetStretchTexture(true);

        // если иконка меньше 2 ячеек в ширину (например, 1x1),
        // мы берем половину от ширины контейнера HUD, чтобы сохранить квадратные пропорции.
        // Если 2 ячейки и больше — берем полную ширину контейнера.
        w = ((iGridWidth < 2.f) ? 0.5f : 1.f) * UIWeaponIcon_rect.width();
        h = UIWeaponIcon_rect.height();

        // Корректно центрируем иконку по x, если она узкая (1 ячейка)
        x = UIWeaponIcon_rect.x1;
        if (iGridWidth < 2.f)
            x += (UIWeaponIcon_rect.width() - w) / 2.0f;
    }
    else
    {
        w = std::clamp(iGridWidth, 1.f, 2.f) * INV_GRID_WIDTH;
        h = INV_GRID_HEIGHT;
        w *= UI()->get_current_kx();

        x = UIWeaponIcon_rect.x1;
        if (iGridWidth < 2.f)
            x += w / 2.0f;
    }
    
    // Устанавливаем позицию
    UIWeaponIcon.SetWndPos(x, UIWeaponIcon_rect.y1);

    UIWeaponIcon.SetWidth(w);
    UIWeaponIcon.SetHeight(h);

    // the icon is the section's cell in icon mode (its 3D model or 2D icon), fitted into the static; a section that is not an item: the 2D icon
    UIWeaponIcon.DetachAll();
    if (is_cell_item_section(sect_name.c_str()))
    {
        UIWeaponIcon.TextureOff();
        CUICellItem* cell = create_cell_item(sect_name);
        cell->SetAutoDelete(true);
        cell->SetWindowName(item_icon_cell_name);
        cell->InitIcon(&UIWeaponIcon);
    }
    else
        icon_params.set_shader(&UIWeaponIcon);
}

void CUIMainIngameWnd::Update()
{
    m_pActor = smart_cast<CActor*>(Level().CurrentViewEntity());
    if (!m_pActor)
    {
        m_pItem = NULL;
        m_pWeapon = NULL;
        m_pGrenade = NULL;
        CUIWindow::Update();
        return;
    }

    if (!(Device.dwFrame % 30))
    {
        string256 text_str;
        CPda* _pda = m_pActor->GetPDA();
        u32 _cn = 0;
        if (_pda && 0 != (_cn = _pda->ActiveContactsNum()))
        {
            sprintf_s(text_str, "%d", _cn);
            UIPdaOnline.SetText(text_str);
        }
        else
        {
            UIPdaOnline.SetText("");
        }
    };

    if (!(Device.dwFrame % 5))
    {
        if (!(Device.dwFrame % 30))
        {
            bool b_God = GodMode();
            if (b_God)
                SetWarningIconColor(ewiInvincible, 0xffffffff);
            else if (!external_icon_ctrl)
                TurnOffWarningIcon(ewiInvincible);
        }

        // Armor indicator stuff
        PIItem pItem = m_pActor->inventory().ItemFromSlot(OUTFIT_SLOT);
        if (pItem)
        {
            UIArmorBar.Show(true);
            UIStaticArmor.Show(true);
            UIArmorBar.SetProgressPos(pItem->GetCondition() * 100);
        }
        else
        {
            UIArmorBar.Show(false);
            UIStaticArmor.Show(false);
        }

        UpdateActiveItemInfo();

        EWarningIcons i = ewiWeaponJammed;
        while (!external_icon_ctrl && i <= (Core.Features.test(xrCore::Feature::actor_thirst) ? ewiThirst : ewiInvincible))
        {
            float value{};
            switch (i)
            {
                // radiation
            case ewiRadiation: value = m_pActor->conditions().GetRadiation(); break;
            case ewiWound: value = m_pActor->conditions().BleedingSpeed(); break;
            case ewiWeaponJammed:
                if (m_pWeapon)
                    value = 1 - m_pWeapon->GetConditionToShow();
                break;
            case ewiStarvation: value = 1 - m_pActor->conditions().GetSatiety(); break;
            case ewiThirst: value = 1 - m_pActor->conditions().GetThirst(); break;
            case ewiPsyHealth: value = 1 - m_pActor->conditions().GetPsyHealth(); break;
            default: R_ASSERT(!"Unknown type of warning icon");
            }

            // Сначала проверяем на точное соответсвие
            auto rit = std::find(m_Thresholds[i].rbegin(), m_Thresholds[i].rend(), value);

            // Если его нет, то берем последнее меньшее значение ()
            if (rit == m_Thresholds[i].rend())
                rit = std::find_if(m_Thresholds[i].rbegin(), m_Thresholds[i].rend(), std::bind(std::less<float>(), std::placeholders::_1, value));

            if (rit != m_Thresholds[i].rend())
            {
                // Минимальное и максимальное значения границы
                const float min = m_Thresholds[i].front();
                const float max = m_Thresholds[i].back();

                const float v = *rit;
                const float t = std::clamp((v - min) / (max - min), 0.f, 1.f);

                static const auto min_clr{READ_IF_EXISTS(pSettings, r_fvector4, "warning_icon_color", "min", (Fvector4{255.f, 0.f, 255.f, 0.f}))};
                static const auto max_clr{READ_IF_EXISTS(pSettings, r_fvector4, "warning_icon_color", "max", (Fvector4{255.f, 255.f, 0.f, 0.f}))};

                auto to_u = [](const float x) { return static_cast<u32>(std::lround(std::clamp(x, 0.f, 255.f))); };

                SetWarningIconColor(i,
                                    color_argb(to_u(std::lerp(min_clr.x, max_clr.x, t)), to_u(std::lerp(min_clr.y, max_clr.y, t)), to_u(std::lerp(min_clr.z, max_clr.z, t)),
                                               to_u(std::lerp(min_clr.w, max_clr.w, t))));
            }
            else
                TurnOffWarningIcon(i);

            i = (EWarningIcons)(i + 1);

            if (i == ewiInvincible)
                i = (EWarningIcons)(i + 1);
        }
    }

    // health&armor
    UIHealthBar.SetProgressPos(m_pActor->GetfHealth() * 100.0f);
    UIMotionIcon.SetPower(m_pActor->conditions().GetPower() * 100.0f);

    UIZoneMap->UpdateRadar(Device.vCameraPosition);
    float h, p;
    Device.vCameraDirection.getHP(h, p);
    UIZoneMap->SetHeading(-h);

    UpdatePickUpItem();
    CUIWindow::Update();
}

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
            HUD().GetUI()->HideGameIndicators();
            HUD().GetUI()->hud_disabled_by_user = true;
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
            HUD().GetUI()->ShowGameIndicators();
            HUD().GetUI()->hud_disabled_by_user = false;
        }
        return true;
    }

    return false;
}

void CUIMainIngameWnd::RenderQuickInfos()
{
    if (!m_pActor)
        return;

    static CGameObject* pObject = NULL;
    LPCSTR actor_action = m_pActor->GetDefaultActionForObject();
    UIStaticQuickHelp.Show(NULL != actor_action);

    if (NULL != actor_action)
    {
        if (_stricmp(actor_action, UIStaticQuickHelp.GetText()))
            UIStaticQuickHelp.SetTextST(actor_action);
    }

    if (pObject != m_pActor->ObjectWeLookingAt())
    {
        UIStaticQuickHelp.SetTextST(actor_action);
        UIStaticQuickHelp.ResetClrAnimation();
        pObject = m_pActor->ObjectWeLookingAt();
    }
}

void CUIMainIngameWnd::ReceiveNews(GAME_NEWS_DATA* news)
{
    VERIFY(news->texture_name.size());

    HUD().GetUI()->m_pMessagesWnd->AddIconedPdaMessage(*(news->texture_name), news->tex_rect, news->SingleLineText(), news->show_time);
}

void CUIMainIngameWnd::SetWarningIconColor(CUIStatic* s, const u32 cl)
{
    int bOn = (cl >> 24);
    bool bIsShown = s->IsShown();

    if (bOn)
        s->SetColor(cl);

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
        SetWarningIconColor(&UIWeaponJammedIcon, cl);
        if (bMagicFlag)
            break;
    case ewiRadiation:
        SetWarningIconColor(&UIRadiaitionIcon, cl);
        if (bMagicFlag)
            break;
    case ewiWound:
        SetWarningIconColor(&UIWoundIcon, cl);
        if (bMagicFlag)
            break;
    case ewiStarvation:
        SetWarningIconColor(&UIStarvationIcon, cl);
        if (bMagicFlag)
            break;
    case ewiThirst:
        SetWarningIconColor(&UIThirstIcon, cl);
        if (bMagicFlag)
            break;
    case ewiPsyHealth:
        SetWarningIconColor(&UIPsyHealthIcon, cl);
        if (bMagicFlag)
            break;
    case ewiInvincible:
        SetWarningIconColor(&UIInvincibleIcon, cl);
        if (bMagicFlag)
            break;
        break;

    default: R_ASSERT(!"Unknown warning icon type");
    }
}

void CUIMainIngameWnd::TurnOffWarningIcon(EWarningIcons icon) { SetWarningIconColor(icon, 0x00ffffff); }

void CUIMainIngameWnd::SetFlashIconState_(EFlashingIcons type, bool enable)
{
    // Включаем анимацию требуемой иконки
    FlashingIcons_it icon = m_FlashingIcons.find(type);
    R_ASSERT2(icon != m_FlashingIcons.end(), "Flashing icon with this type not existed");
    icon->second->Show(enable);
}

void CUIMainIngameWnd::InitFlashingIcons(CUIXml* node)
{
    const char* const flashingIconNodeName = "flashing_icon";
    int staticsCount = node->GetNodesNum("", 0, flashingIconNodeName);

    CUIXmlInit xml_init;
    CUIStatic* pIcon = NULL;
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
    UIPdaOnline.ResetClrAnimation();

    if (b_snd)
        HUD_SOUND::PlaySound(m_contactSnd, Fvector().set(0, 0, 0), 0, true);
}

void CUIMainIngameWnd::SetPickUpItem(CInventoryItem* PickUpItem)
{
    //	m_pPickUpItem = PickUpItem;
    if (m_pPickUpItem != PickUpItem)
    {
        m_pPickUpItem = PickUpItem;
        UIPickUpItemIcon.Show(false);
        UIPickUpItemIcon.DetachAll();
    }
};

#include "UICellCustomItems.h"
#include "../game_object_space.h"
#include "../script_callback_ex.h"
#include "../script_game_object.h"
#include "../Actor.h"

void CUIMainIngameWnd::UpdatePickUpItem()
{
    if (!m_pPickUpItem || !Level().CurrentViewEntity() || Level().CurrentViewEntity()->CLS_ID != CLSID_OBJECT_ACTOR)
    {
        if (UIPickUpItemIcon.IsShown())
        {
            UIPickUpItemIcon.Show(false);
            UIPickUpItemIcon.DetachAll();
        }

        return;
    };
    if (UIPickUpItemIcon.IsShown())
        return;

    // the static takes the icon's inventory size, smaller to fit in its XML size, centred in it
    const Frect rect = m_pPickUpItem->m_icon_params.original_rect();
    const float w = rect.width() * UI()->get_current_kx(), h = rect.height();
    const float scale = std::min({1.f, m_iPickUpItemIconWidth / std::max(w, 1.f), m_iPickUpItemIconHeight / std::max(h, 1.f)});

    UIPickUpItemIcon.SetWidth(w * scale);
    UIPickUpItemIcon.SetHeight(h * scale);

    UIPickUpItemIcon.SetWndPos(m_iPickUpItemIconX + (m_iPickUpItemIconWidth - UIPickUpItemIcon.GetWidth()) / 2,
                               m_iPickUpItemIconY + (m_iPickUpItemIconHeight - UIPickUpItemIcon.GetHeight()) / 2);

    // the icon is the item's cell in icon mode (its 3D model, or the 2D icon with a weapon's addons), half transparent
    UIPickUpItemIcon.TextureOff();
    UIPickUpItemIcon.DetachAll();
    CUICellItem* cell = create_icon_cell_item(m_pPickUpItem);
    cell->SetAutoDelete(true);
    cell->SetWindowName(item_icon_cell_name);
    cell->SetTextureColor(color_rgba(255, 255, 255, 192));
    cell->InitIcon(&UIPickUpItemIcon);

    // Real Wolf: Колбек для скриптового добавления своих иконок. 10.08.2014.
    g_actor->callback(GameObject::eUIPickUpItemShowing)(m_pPickUpItem->object().lua_game_object(), &UIPickUpItemIcon);

    UIPickUpItemIcon.Show(true);
};

void CUIMainIngameWnd::UpdateActiveItemInfo()
{
    PIItem item = m_pActor->inventory().ActiveItem();
    if (item && item->NeedBriefInfo())
    {
        xr_string str_name;
        xr_string icon_sect_name;
        xr_string str_count;
        item->GetBriefInfo(str_name, icon_sect_name, str_count);

        UIWeaponSignAmmo.Show(true);
        UIWeaponBack.SetText(str_name.c_str());
        UIWeaponSignAmmo.SetText(str_count.c_str());
        SetAmmoIcon(icon_sect_name.c_str());

        //-------------------
        m_pWeapon = smart_cast<CWeapon*>(item);
    }
    else
    {
        UIWeaponIcon.Show(false);
        UIWeaponSignAmmo.Show(false);
        UIWeaponBack.SetText("");
        m_pWeapon = item ? smart_cast<CWeapon*>(item) : nullptr;
    }
}

void CUIMainIngameWnd::OnConnected() { UIZoneMap->SetupCurrentMap(); }

void CUIMainIngameWnd::reset_ui()
{
    m_pActor = NULL;
    m_pWeapon = NULL;
    m_pGrenade = NULL;
    m_pItem = NULL;
    m_pPickUpItem = NULL;
    UIMotionIcon.ResetVisibility();
}

using namespace luabind::detail;

template <typename T>
bool test_push_window(lua_State* L, CUIWindow* wnd)
{
    T* derived = smart_cast<T*>(wnd);
    if (derived)
    {
        convert_to_lua<T*>(L, derived);
        return true;
    }
    return false;
}

void GetStaticRaw(CUIMainIngameWnd* wnd, lua_State* L)
{
    // wnd->GetChildWndList();
    shared_str name = lua_tostring(L, 2);
    CUIWindow* child = wnd->FindChild(name, 2);
    if (!child)
    {
        CUIStatic* src = wnd->GetUIZoneMap()->Background();
        child = src->FindChild(name, 5);

        if (!child)
        {
            src = wnd->GetUIZoneMap()->ClipFrame();
            child = src->FindChild(name, 5);
        }
        if (!child)
        {
            src = wnd->GetUIZoneMap()->Compass();
            child = src->FindChild(name, 5);
        }
    }

    if (child)
    {
        // if (test_push_window<CUIMotionIcon>  (L, child)) return;
        if (test_push_window<CUIProgressBar>(L, child))
            return;
        if (test_push_window<CUIStatic>(L, child))
            return;
        if (test_push_window<CUIWindow>(L, child))
            return;
    }
    lua_pushnil(L);
}

using namespace luabind;


void CUIMainIngameWnd::script_register(lua_State* L)
{
    module(L)[(
        class_<CUIMainIngameWnd, CUIWindow>("CUIMainIngameWnd")
            .def("GetStatic", &GetStaticRaw, raw<2>()),

        def("get_main_window", &GetMainIngameWindow), // get_mainingame_window better??
        def("setup_game_icon", &SetupGameIcon)
    )];
}
