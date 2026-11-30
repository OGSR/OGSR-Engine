#pragma once
#include "UIWindow.h"

#include "../HudSound.h"
#include "../../xrServerEntities/alife_space.h"
#include "../EntityCondition.h"

class CUIPdaMsgListItem;
class CLAItem;
class CUIZoneMap;
class CUIScrollView;
struct GAME_NEWS_DATA;
class CMissile;
class CInventoryItem;
class CUIHudStatesWnd;
class CUIMotionIcon;
class CActor;

class CUIStatic;
class CUIMultiElement;
class CUITextWnd;
class CUIXml;

class CUIMainIngameWnd : public CUIWindow
{
public:
    CUIMainIngameWnd();
    virtual ~CUIMainIngameWnd();

    virtual void Init();
    virtual void Draw();
    virtual void Update();

protected:
    // the ring around the crosshair while holding use on a car (DayZ style get in / out)
    ui_shader m_car_use_shader;
    void DrawCarUseProgress(CActor* actor);

    CUIStatic* UIStaticDiskIO{};
    CUITextWnd* UIStaticQuickHelp{};
    CUIMotionIcon* UIMotionIcon{};
    CUIZoneMap* UIZoneMap{};

    CUIHudStatesWnd* m_ui_hud_states{};

    CUIStatic* m_ind_position_set{};
    CUIStatic* m_ind_block_icon{};
    int i_ind_max_icons{};
    bool b_ind_is_vertical_attrib{};
    bool b_ind_show_text{};
    float f_ind_pos_shift_add{};
    bool b_ind_dir_left{};
    bool b_ind_dir_bottom{};
    bool b_ind_cop_textures{};
    CUIMultiElement* m_ind_health{};
    CUIMultiElement* m_ind_power{};
    CUIMultiElement* m_ind_bleeding{};
    CUIMultiElement* m_ind_radiation{};
    CUIMultiElement* m_ind_starvation{};
    CUIMultiElement* m_ind_thirst{};
    CUIMultiElement* m_ind_weapon_broken{};
    CUIMultiElement* m_ind_helmet_broken{};
    CUIMultiElement* m_ind_outfit_broken{};
    CUIMultiElement* m_ind_overweight{};

public:
    CUIStatic* m_ind_boost_position_set{};
    bool m_ind_boost_is_vertical_attrib{};
    bool m_ind_boost_show_seconds{};
    float f_ind_boost_pos_shift_add{};
    bool m_ind_boost_dir_left{};
    bool m_ind_boost_dir_bottom{};
    CUIMultiElement* m_ind_boost_psy{};
    CUIMultiElement* m_ind_boost_radia{};
    CUIMultiElement* m_ind_boost_chem{};
    CUIMultiElement* m_ind_boost_wound{};
    CUIMultiElement* m_ind_boost_weight{};
    CUIMultiElement* m_ind_boost_health{};
    CUIMultiElement* m_ind_boost_power{};
    CUIMultiElement* m_ind_boost_rad{};
    CUIMultiElement* m_ind_boost_satiety{};
    CUIMultiElement* m_ind_boost_thirst{};

public:
    void ShowZoneMap(bool status);
    void DrawZoneMap();
    void UpdateZoneMap();

    void DrawMainIndicatorsForInventory();

    CUIHudStatesWnd* get_hud_states() { return m_ui_hud_states; } // temp
    void OnSectorChanged(IRender_Sector::sector_id_t sector);

    xr_vector<CUIStatic*> m_quick_slots_icons;
    CUITextWnd* m_QuickSlotText1;
    CUITextWnd* m_QuickSlotText2;
    CUITextWnd* m_QuickSlotText3;
    CUITextWnd* m_QuickSlotText4;

protected:
    // 5 статиков для отображения иконок:
    // - сломанного оружия(only mp)
    // - радиации
    // - ранения
    // - голода
    // - усталости
    CUIStatic* UIWeaponJammedIcon;
    //	CUIStatic			UIRadiaitionIcon;
    //	CUIStatic			UIWoundIcon;
    //	CUIStatic			UIStarvationIcon;
    //	CUIStatic			UIPsyHealthIcon;
    CUIStatic* UIInvincibleIcon;
    //	CUIStatic			UISleepIcon;
    CUIStatic* UIArtefactIcon;

    CUIScrollView* m_UIIcons;
    CUIWindow* m_pMPChatWnd;
    CUIWindow* m_pMPLogWnd;

public:
    // Енумы соответсвующие предупреждающим иконкам
    enum EWarningIcons
    {
        ewiAll = 0,
        ewiWeaponJammed,
        //		ewiRadiation,
        //		ewiWound,
        //		ewiStarvation,
        //		ewiPsyHealth,
        //		ewiSleep,
        ewiInvincible,
        ewiArtefact,
    };

    void SetMPChatLog(CUIWindow* pChat, CUIWindow* pLog);

    // Задаем цвет соответствующей иконке
    void SetWarningIconColor(EWarningIcons icon, const u32 cl);
    void TurnOffWarningIcon(EWarningIcons icon);

    // Пороги изменения цвета индикаторов, загружаемые из system.ltx
    typedef xr_map<EWarningIcons, xr_vector<float>> Thresholds;
    typedef Thresholds::iterator Thresholds_it;
    Thresholds m_Thresholds;

    // Енум перечисления возможных мигающих иконок
    enum EFlashingIcons
    {
        efiPdaTask = 0,
        efiEncyclopedia = 1,
        efiMail
    };

    void SetFlashIconState_(EFlashingIcons type, bool enable, bool fatal = true);

    void AnimateContacts(bool b_snd);
    HUD_SOUND_ITEM m_contactSnd;

    void ReceiveNews(GAME_NEWS_DATA* news);
    void UpdateMainIndicators();
    void UpdateIndicatorsIcons(CActor* actor);
    void UpdateBoosterIndicators(const xr_map<EBoostParams, SBooster>& influences);

    virtual bool OnKeyboardPress(int dik);

protected:
    void UpdateQuickSlots();
    void SetWarningIconColorUI(CUIStatic* s, const u32 cl);
    void InitFlashingIcons(CUIXml* node);
    void DestroyFlashingIcons();
    void UpdateFlashingIcons();
    //	void				UpdateActiveItemInfo			();

    //	void				SetAmmoIcon						(const shared_str& seсt_name);

    // first - иконка, second - анимация
    using FlashingIcons = xr_map<EFlashingIcons, CUIStatic*>;
    using FlashingIcons_it = FlashingIcons::iterator;

    FlashingIcons m_FlashingIcons;

    //	CMissile*			m_pGrenade;
    //	CInventoryItem*		m_pItem;

    // Отображение подсказок при наведении прицела на объект
    void RenderQuickInfos();

public:
    CUIMotionIcon* MotionIcon() { return UIMotionIcon; }
    void OnConnected();
    void reset_ui();

protected:
    CInventoryItem* m_pPickUpItem;
    CUIStatic* UIPickUpItemIcon;

    float m_iPickUpItemIconX;
    float m_iPickUpItemIconY;
    float m_iPickUpItemIconWidth;
    float m_iPickUpItemIconHeight;

    void UpdatePickUpItem();

public:
    void SetPickUpItem(CInventoryItem* PickUpItem);
};
