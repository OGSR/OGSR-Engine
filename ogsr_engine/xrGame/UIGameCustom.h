#pragma once

#include "script_export_space.h"
#include "object_interfaces.h"
#include "inventory_space.h"
#include "gametype_chooser.h"
#include "UIDialogHolder.h"
#include "../xr_3da/CustomHUD.h"
// refs
class CUI;
class CTeamBaseZone;
class game_cl_GameState;
class CUIDialogWnd;
class CUICaption;
class CUIStatic;
class CUIWindow;
class CUIXml;
class CUIActorMenu;
class CUIPdaWnd;
struct KillMessageStruct;
class CUIMainIngameWnd;
class CUIMessagesWindow;

struct StaticDrawableWrapper : public IPureDestroyableObject
{
    StaticDrawableWrapper();
    virtual void destroy();
    CUIStatic* m_static;
    float m_endTime;
    shared_str m_name;
    void Draw();
    void Update();
    CUIStatic* wnd() { return m_static; }
    bool IsActual() const;
    void SetText(LPCSTR);
};

struct SGameTypeMaps
{
    shared_str m_game_type_name;
    EGameIDs m_game_type_id;
    struct SMapItm
    {
        shared_str map_name;
        shared_str map_ver;
        bool operator==(const SMapItm& other) { return map_name == other.map_name && map_ver == other.map_ver; }
    };
    xr_vector<SMapItm> m_map_names;
};

struct SGameWeathers
{
    shared_str m_weather_name;
    shared_str m_start_time;
};
typedef xr_vector<SGameWeathers> GAME_WEATHERS;
typedef xr_vector<SGameWeathers>::iterator GAME_WEATHERS_IT;
typedef xr_vector<SGameWeathers>::const_iterator GAME_WEATHERS_CIT;

class CUIGameCustom : public DLL_Pure, public CDialogHolder, public CUIResetNotifier
{
protected:
    CUIWindow* m_window;
    CUIXml* m_msgs_xml;
    typedef xr_vector<StaticDrawableWrapper*> st_vec;
    typedef st_vec::iterator st_vec_it;
    st_vec m_custom_statics;

    CUIActorMenu* m_ActorMenu;
    CUIPdaWnd* m_PdaMenu;

    bool m_bShowGameIndicators;

public:
    CUIMainIngameWnd* UIMainIngameWnd;
    CUIMessagesWindow* m_pMessagesWnd;

    virtual void SetClGame(game_cl_GameState* g);
    virtual void OnInventoryAction(PIItem item, u16 action_type);

    CUIGameCustom();
    virtual ~CUIGameCustom();

    virtual void Init(int stage) {};

    virtual void Render();
    virtual void OnFrame();
    virtual void OnUIReset() override;
    IC CUIActorMenu& ActorMenu() const { return *m_ActorMenu; }
    IC CUIPdaWnd& PdaMenu() const { return *m_PdaMenu; }
    bool ShowActorMenu();
    void HideActorMenu();
    bool ShowPdaMenu();
    void HidePdaMenu();
    void ShowMessagesWindow();
    void HideMessagesWindow();

    void ShowGameIndicators(bool b) { m_bShowGameIndicators = b; };
    bool GameIndicatorsShown() { return m_bShowGameIndicators; };
    void ShowCrosshair(bool b) { psHUD_Flags.set(HUD_CROSSHAIR_RT, b); }
    bool CrosshairShown() { return !!psHUD_Flags.test(HUD_CROSSHAIR_RT); }

    virtual void HideShownDialogs() {}
    virtual void ReinitDialogs() {}
    StaticDrawableWrapper* AddCustomStatic(LPCSTR id, bool bSingleInstance);
    StaticDrawableWrapper* GetCustomStatic(LPCSTR id);
    void RemoveCustomStatic(LPCSTR id);

    void CommonMessageOut(LPCSTR text);

    virtual void ChangeTotalMoneyIndicator(LPCSTR newMoneyString) {};
    virtual void DisplayMoneyChange(LPCSTR deltaMoney) {};
    virtual void DisplayMoneyBonus(KillMessageStruct* bonus) {};

    virtual void UnLoad();
    void Load();

    void OnConnected();

    void UpdatePda();
    void update_fake_indicators(u8 type, float power);
    void enable_fake_indicators(bool enable);

    pcstr GetDebugType() override { return "CUIGameCustom"; }
    bool FillDebugTree(const CUIDebugState& debugState) override;
    void FillDebugInfo() override;

    DECLARE_SCRIPT_REGISTER_FUNCTION
}; // class CUIGameCustom
extern CUIGameCustom* CurrentGameUI();