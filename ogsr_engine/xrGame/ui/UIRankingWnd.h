////////////////////////////////////////////////////////////////////////////
//	Module 		: UIRankingWnd.h
//	Created 	: 17.01.2008
//	Author		: Evgeniy Sokolov
//	Description : UI Ranking window class
////////////////////////////////////////////////////////////////////////////

#pragma once
#include "UIWindow.h"
#include "UIWndCallback.h"
// #include "UIRankFaction.h"
#include "UIAchievements.h"

class CUIStatic;
class CUIXml;
class CUIProgressBar;
class CUIFrameLineWnd;
class CUIFrameWindow;
class CUICharacterInfo;
class CUIScrollView;
class CUI3dStatic;

class CUIRankingWnd : public CUIWindow, public CUIWndCallback
{
private:
    typedef CUIWindow inherited;

    CUIFrameWindow* m_background;
    CUIFrameWindow* m_down_background;
    CUIFrameWindow* m_icon_overlay;

    CUICharacterInfo* m_actor_ch_info;

    CUITextWnd* m_money_caption;
    CUITextWnd* m_money_value;

    CUITextWnd* m_center_caption;

    CUIScrollView* m_achievements;
    CUIFrameWindow* m_achievements_background;
    CUIFrameWindow* m_monster_background;
    CUIFrameWindow* m_monster_over;
    CUIFrameWindow* m_favorite_weapon_ramka;
    CUIFrameWindow* m_favorite_weapon_over;
    CUIStatic* m_monster_icon_back;
    CUIStatic* m_monster_icon;
    // the best monster's model (ui3d_cell_icons: enabled_for_pda_monster_icon) over its picture: rotated by the mouse as the actor's in the
    // inventory - drag tilts it, the wheel turns it round
    CUI3dStatic* m_monster_model{};
    Fvector m_monster_model_hpb{}; // the model's view, the wheel changing its heading
    CUIStatic* m_favorite_weapon_bckgrnd;
    CUIStatic* m_favorite_weapon_icon;

    using ACHIEVES_VEC = xr_vector<CUIAchievements*>;
    using ACHIEVES_VEC_IT = ACHIEVES_VEC::iterator;

    ACHIEVES_VEC m_achieves_vec;

    enum
    {
        max_stat_info = 15
    };
    CUITextWnd* m_stat_caption[max_stat_info];
    CUITextWnd* m_stat_info[max_stat_info];

    u32 m_delay;
    u32 m_previous_time;
    u32 m_stat_count;
    LPCSTR m_last_monster_icon_back;
    LPCSTR m_last_monster_icon;
    shared_str m_last_weapon_icon;
    shared_str m_last_monster_section;

public:
    CUIRankingWnd();
    virtual ~CUIRankingWnd();

    virtual void Show(bool status);
    virtual void Update();
    virtual void DrawHint();
    virtual void ResetAll();
    bool OnMouseAction(float x, float y, EUIMessages mouse_action) override;

    void Init();
    void update_info();

protected:
    void add_achievement(CUIXml& xml, shared_str const& faction_id);
    void get_statistic();
    void get_best_monster();
    void get_favorite_weapon();

}; // class CUIRankingWnd
