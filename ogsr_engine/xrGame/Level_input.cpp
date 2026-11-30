#include "stdafx.h"
#include <dinput.h>
#include "../xr_3da/XR_IOConsole.h"
#include "entity_alive.h"
#include "game_sv_single.h"
#include "alife_simulator.h"
#include "alife_simulator_header.h"
#include "level_graph.h"
#include "../xr_3da/FDemoRecord.h"
#include "Level.h"
#include "xr_level_controller.h"
#include "game_cl_base.h"
#include "stalker_movement_manager_smart_cover.h"
#include "Inventory.h"
#include "xrServer.h"
#include "autosave_manager.h"

#include "Actor.h"
#include "HudItem.h"
#include "UIGameCustom.h"
#include "ui/UIDialogWnd.h"
#include "../xr_3da/xr_input.h"
#include "saved_game_wrapper.h"
#include "ui/UIMainIngameWnd.h"

#include "../Include/xrRender/DebugRender.h"

#include "ingame_editors/embedded_editor_main.h"

#ifdef DEBUG
#include "ai/monsters/BaseMonster/base_monster.h"

// Lain: add
#include "level_debug.h"
#endif

#ifdef DEBUG
extern void try_change_current_entity();
extern void restore_actor();
#endif

bool g_bDisableAllInput = false;
extern float g_fTimeFactor;

#define CURRENT_ENTITY() (game ? CurrentEntity() : nullptr)

void CLevel::IR_OnMouseWheel(int direction)
{
    if (CImGuiEditor::Get().Editor_MouseWheel(direction))
        return;

    if (g_bDisableAllInput)
        return;

    if (CurrentGameUI()->IR_UIOnMouseWheel(direction))
        return;
    if (Device.Paused()
#ifdef DEBUG
        && !psActorFlags.test(AF_NO_CLIP)
#endif // DEBUG
    )
        return;

    if (CURRENT_ENTITY())
    {
        IInputReceiver* IR = smart_cast<IInputReceiver*>(smart_cast<CGameObject*>(CURRENT_ENTITY()));
        if (IR)
            IR->IR_OnMouseWheel(direction);
    }
}

constexpr int mouse_button_2_key[]{MOUSE_1, MOUSE_2, MOUSE_3, MOUSE_4, MOUSE_5, MOUSE_6, MOUSE_7, MOUSE_8};

void CLevel::IR_OnMousePress(int btn) { IR_OnKeyboardPress(mouse_button_2_key[btn]); }
void CLevel::IR_OnMouseRelease(int btn) { IR_OnKeyboardRelease(mouse_button_2_key[btn]); }
void CLevel::IR_OnMouseHold(int btn) { IR_OnKeyboardHold(mouse_button_2_key[btn]); }

void CLevel::IR_OnMouseMove(int dx, int dy)
{
    if (CImGuiEditor::Get().Editor_MouseMove(dx, dy))
        return;

    if (g_bDisableAllInput)
        return;
    if (CurrentGameUI()->IR_UIOnMouseMove(dx, dy))
        return;
    if (Device.Paused() && !psActorFlags.test(AF_NO_CLIP))
        return;
    if (CURRENT_ENTITY())
    {
        IInputReceiver* IR = smart_cast<IInputReceiver*>(smart_cast<CGameObject*>(CURRENT_ENTITY()));
        if (IR)
            IR->IR_OnMouseMove(dx, dy);
    }
}

// Обработка нажатия клавиш
extern bool g_block_pause;
extern bool g_block_all_except_movement;

// Lain: added TEMP!!!
extern float g_separate_factor;
extern float g_separate_radius;

#include "script_engine.h"
#include "ai_space.h"
#include "script_callback_ex.h"

void CLevel::IR_OnKeyboardPress(int key)
{
    if (CImGuiEditor::Get().Editor_KeyPress(key))
        return;

    if (Device.dwPrecacheFrame)
        return;

    bool b_ui_exist = (!!CurrentGameUI());

    EGameActions _curr = get_binded_action(key);

    if (g_block_all_except_movement)
    {
        if (!(_curr < kCAM_1 || _curr == kPAUSE || _curr == kSCREENSHOT || _curr == kQUIT || _curr == kCONSOLE))
            return;
    }

    if (_curr == kPAUSE)
    {
        if (!g_block_pause)
        {
#ifdef DEBUG
            if (psActorFlags.test(AF_NO_CLIP))
                Device.Pause(!Device.Paused(), TRUE, TRUE, "li_pause_key_no_clip");
            else
#endif // DEBUG
                Device.Pause(!Device.Paused(), TRUE, TRUE, "li_pause_key");
        }
        return;
    }

    if (g_bDisableAllInput)
        return;

    if (g_block_all_except_movement)
    {
        if (!(_curr < kCAM_1 || _curr == kPAUSE || _curr == kSCREENSHOT || _curr == kQUIT || _curr == kCONSOLE))
            return;
    }

    switch (_curr)
    {
    case kSCREENSHOT:
        Render->Screenshot();
        return;
        break;

    case kCONSOLE:
        Console->Show();
        return;
        break;

    case kQUIT: {
        if (b_ui_exist && CurrentGameUI()->TopInputReceiver())
        {
            if (CurrentGameUI()->IR_UIOnKeyboardPress(key))
                return; // special case for mp and main_menu
            CurrentGameUI()->TopInputReceiver()->HideDialog();
        }
        else
        {
            Console->Execute("main_menu");
        }
        return;
    }
    break;
    };

    if (!bReady || !b_ui_exist)
        return;

    if (Actor())
    {
        Actor()->callback(GameObject::eOnKeyPress)(key, _curr);

        if (g_bDisableAllInput)
            return;
    }

    if (b_ui_exist && CurrentGameUI()->IR_UIOnKeyboardPress(key))
        return;

    if (CurrentGameUI()->UIMainIngameWnd->OnKeyboardPress(key))
        return;

    if (Device.Paused() && !psActorFlags.test(AF_NO_CLIP))
        return;

    if (game && game->OnKeyboardPress(get_binded_action(key)))
        return;

    if (_curr == kQUICK_SAVE)
    {
        Console->Execute("save");
        return;
    }
    if (_curr == kQUICK_LOAD)
    {
#ifdef DEBUG
        FS.get_path("$game_config$")->m_Flags.set(FS_Path::flNeedRescan, TRUE);
        FS.get_path("$game_scripts$")->m_Flags.set(FS_Path::flNeedRescan, TRUE);
        FS.rescan_physical_pathes();
#endif // DEBUG
        string_path saved_game, command;
        xr_strconcat(saved_game, Core.UserName, " - ", "quicksave");
        if (!CSavedGameWrapper::valid_saved_game(saved_game))
            return;

        xr_strconcat(command, "load ", saved_game);
        Console->Execute(command);
        return;
    }

#ifndef MASTER_GOLD
    switch (key)
    {
    case DIK_DIVIDE: {
        if (!Server)
            break;

        SetGameTimeFactor(g_fTimeFactor);
        break;
    }
    case DIK_MULTIPLY: 
    {
        if (!Server)
            break;

        SetGameTimeFactor(1000.f);
        break;
    }
#ifdef DEBUG
    case DIK_SUBTRACT: {
        if (!Server)
            break;

        m_bEnvPaused = !m_bEnvPaused;
        break;
    }
#endif // DEBUG
    case DIK_NUMPAD5: {
        if (!pInput->iGetAsyncKeyState(DIK_LSHIFT))
        {
            Console->Hide();
            Console->Execute("demo_record 1");
        }
    }
    break;

#ifdef DEBUG

    // Lain: added TEMP!!!
    case DIK_UP: {
        g_separate_factor /= 0.9f;
        break;
    }
    case DIK_DOWN: {
        g_separate_factor *= 0.9f;
        if (g_separate_factor < 0.1f)
        {
            g_separate_factor = 0.1f;
        }
        break;
    }
    case DIK_LEFT: {
        g_separate_radius *= 0.9f;
        if (g_separate_radius < 0)
        {
            g_separate_radius = 0;
        }
        break;
    }
    case DIK_RIGHT: {
        g_separate_radius /= 0.9f;
        break;
    }

    case DIK_RETURN: {
        bDebug = !bDebug;
        return;
    }
    case DIK_BACK:
        if (GameID() == eGameIDSingle)
            DRender->NextSceneMode();
        return;

    case DIK_F4: {
        if (pInput->iGetAsyncKeyState(DIK_LALT))
            break;

        if (pInput->iGetAsyncKeyState(DIK_RALT))
            break;

        bool bOk = false;
        u32 i = 0, j, n = Objects.o_count();
        if (pCurrentEntity)
            for (; i < n; ++i)
                if (Objects.o_get_by_iterator(i) == pCurrentEntity)
                    break;
        if (i < n)
        {
            j = i;
            bOk = false;
            for (++i; i < n; ++i)
            {
                CEntityAlive* tpEntityAlive = smart_cast<CEntityAlive*>(Objects.o_get_by_iterator(i));
                if (tpEntityAlive)
                {
                    bOk = true;
                    break;
                }
            }
            if (!bOk)
                for (i = 0; i < j; ++i)
                {
                    CEntityAlive* tpEntityAlive = smart_cast<CEntityAlive*>(Objects.o_get_by_iterator(i));
                    if (tpEntityAlive)
                    {
                        bOk = true;
                        break;
                    }
                }
            if (bOk)
            {
                CObject* tpObject = CurrentEntity();
                CObject* __I = Objects.o_get_by_iterator(i);
                CObject** I = &__I;

                SetEntity(*I);
                if (tpObject != *I)
                {
                    CActor* pActor = smart_cast<CActor*>(tpObject);
                    if (pActor)
                        pActor->inventory().Items_SetCurrentEntityHud(false);
                }
                if (tpObject)
                {
                    Engine.Sheduler.Unregister(tpObject);
                    Engine.Sheduler.Register(tpObject, TRUE);
                };
                Engine.Sheduler.Unregister(*I);
                Engine.Sheduler.Register(*I, TRUE);

                CActor* pActor = smart_cast<CActor*>(*I);
                if (pActor)
                {
                    pActor->inventory().Items_SetCurrentEntityHud(true);

                    CHudItem* pHudItem = smart_cast<CHudItem*>(pActor->inventory().ActiveItem());
                    if (pHudItem)
                    {
                        pHudItem->OnStateSwitch(pHudItem->GetState());
                    }
                }
            }
        }
        return;
    }
    // Lain: added
    case DIK_F5: {
        if (CBaseMonster* pBM = smart_cast<CBaseMonster*>(CurrentEntity()))
        {
            DBG().log_debug_info();
        }
        break;
    }

    case MOUSE_1: {
        if (pInput->iGetAsyncKeyState(DIK_LALT))
        {
            if (smart_cast<CActor*>(CurrentEntity()))
                try_change_current_entity();
            else
                restore_actor();
            return;
        }
        break;
    }
    /**/
#endif
#ifdef DEBUG
    case DIK_F9: {
        //		if (!ai().get_alife())
        //			break;
        //		const_cast<CALifeSimulatorHeader&>(ai().alife().header()).set_state(ALife::eZoneStateSurge);
        break;
    }
        return;
//	case DIK_F10:{
//		ai().level_graph().set_dest_point();
//		ai().level_graph().build_detail_path();
//		if (!Objects.FindObjectByName("m_stalker_e0000") || !Objects.FindObjectByName("localhost/dima"))
//			return;
//		if (!m_bSynchronization) {
//			m_bSynchronization	= true;
//			ai().level_graph().set_start_point();
//			m_bSynchronization	= false;
//		}
//		luabind::functor<void>	functor;
//		ai().script_engine().functor("alife_test.set_switch_online",functor);
//		functor(0,false);
//	}
//		return;
//	case DIK_F11:
//		ai().level_graph().build_detail_path();
//		if (!Objects.FindObjectByName("m_stalker_e0000") || !Objects.FindObjectByName("localhost/dima"))
//			return;
//		if (!m_bSynchronization) {
//			m_bSynchronization	= true;
//			ai().level_graph().set_dest_point();
//			ai().level_graph().select_cover_point();
//			m_bSynchronization	= false;
//		}
//		return;
#endif // DEBUG
    }
#endif // MASTER_GOLD

    if (bindConsoleCmds.execute(key))
        return;

    if (CURRENT_ENTITY())
    {
        IInputReceiver* IR = smart_cast<IInputReceiver*>(smart_cast<CGameObject*>(CURRENT_ENTITY()));
        if (IR)
            IR->IR_OnKeyboardPress(get_binded_action(key));
    }

#ifdef DEBUG
    CObject* obj = Level().Objects.FindObjectByName("monster");
    if (obj)
    {
        CBaseMonster* monster = smart_cast<CBaseMonster*>(obj);
        if (monster)
            monster->debug_on_key(key);
    }
#endif
}

void CLevel::IR_OnKeyboardRelease(int key)
{
    if (CImGuiEditor::Get().Editor_KeyRelease(key))
        return;

    if (!bReady || g_bDisableAllInput)
        return;

    EGameActions _curr = get_binded_action(key);

    if (CurrentGameUI() && CurrentGameUI()->IR_UIOnKeyboardRelease(key))
        return;
    if (game && game->OnKeyboardRelease(get_binded_action(key)))
        return;
    if (Device.Paused()
#ifdef DEBUG
        && !psActorFlags.test(AF_NO_CLIP)
#endif // DEBUG
    )
        return;

    if ((key != DIK_LALT) && (key != DIK_RALT) && (key != DIK_F4) && Actor())
        Actor()->callback(GameObject::eOnKeyRelease)(key, _curr);

    if (CURRENT_ENTITY())
    {
        IInputReceiver* IR = smart_cast<IInputReceiver*>(smart_cast<CGameObject*>(CURRENT_ENTITY()));
        if (IR)
            IR->IR_OnKeyboardRelease(get_binded_action(key));
    }
}

void CLevel::IR_OnKeyboardHold(int key)
{
    if (CImGuiEditor::Get().Editor_KeyHold(key))
        return;

    if (g_bDisableAllInput)
        return;

    EGameActions _curr = get_binded_action(key);

    if (g_block_all_except_movement)
    {
        if (!(_curr < kCAM_1 || _curr == kPAUSE || _curr == kSCREENSHOT || _curr == kQUIT || _curr == kCONSOLE))
            return;
    }

#ifdef DEBUG
    // Lain: added
    if (key == DIK_UP)
    {
        static u32 time = Device.dwTimeGlobal;
        if (Device.dwTimeGlobal - time > 20)
        {
            if (CBaseMonster* pBM = smart_cast<CBaseMonster*>(CurrentEntity()))
            {
                DBG().debug_info_up();
                time = Device.dwTimeGlobal;
            }
        }
    }
    else if (key == DIK_DOWN)
    {
        static u32 time = Device.dwTimeGlobal;
        if (Device.dwTimeGlobal - time > 20)
        {
            if (CBaseMonster* pBM = smart_cast<CBaseMonster*>(CurrentEntity()))
            {
                DBG().debug_info_down();
                time = Device.dwTimeGlobal;
            }
        }
    }

#endif // DEBUG

    CUIGameCustom* pGameUI = CurrentGameUI();
    if (pGameUI && pGameUI->IR_UIOnKeyboardHold(key))
        return;

    if (Device.Paused() && !psActorFlags.test(AF_NO_CLIP))
        return;

    if ((key != DIK_LALT) && (key != DIK_RALT) && (key != DIK_F4) && Actor())
        Actor()->callback(GameObject::eOnKeyHold)(key, _curr);

    if (CURRENT_ENTITY())
    {
        IInputReceiver* IR = smart_cast<IInputReceiver*>(smart_cast<CGameObject*>(CURRENT_ENTITY()));
        if (IR)
            IR->IR_OnKeyboardHold(get_binded_action(key));
    }
}

void CLevel::IR_OnMouseStop(int /**axis/**/, int /**value/**/) {}

void CLevel::IR_OnActivate()
{
    if (!pInput)
        return;
    int i;
    for (i = 0; i < CInput::COUNT_KB_BUTTONS; i++)
    {
        if (pInput->iGetAsyncKeyState(i))
        {
            EGameActions action = get_binded_action(i);
            switch (action)
            {
            case kFWD:
            case kBACK:
            case kL_STRAFE:
            case kR_STRAFE:
            case kLEFT:
            case kRIGHT:
            case kUP:
            case kDOWN:
            case kCROUCH:
            case kACCEL:
            case kL_LOOKOUT:
            case kR_LOOKOUT:
            case kWPN_FIRE: {
                IR_OnKeyboardPress(i);
            }
            break;
            };
        };
    }
}
