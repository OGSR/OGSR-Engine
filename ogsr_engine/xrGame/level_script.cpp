////////////////////////////////////////////////////////////////////////////
//	Module 		: level_script.cpp
//	Created 	: 28.06.2004
//  Modified 	: 28.06.2004
//	Author		: Dmitriy Iassenev
//	Description : Level script export
////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "level.h"
#include "actor.h"
#include "script_game_object.h"
#include "patrol_path_storage.h"
#include "xrServer.h"
#include "client_spawn_manager.h"
#include "..\xr_3da\IGame_Persistent.h"
#include "game_cl_base.h"
#include "ui/UIDialogWnd.h"
#include "date_time.h"
#include "ai_space.h"
#include "level_graph.h"
#include "PHCommander.h"
#include "PHScriptCall.h"
#include "HUDManager.h"
#include "script_engine.h"
#include "game_cl_single.h"
#include "alife_simulator.h"
#include "alife_time_manager.h"
#include "map_manager.h"
#include "map_location.h"
#include "phworld.h"
#include "../xrcdb/xr_collide_defs.h"
#include "script_rq_result.h"
#include "monster_community.h"
#include "GamePersistent.h"
#include "EffectorBobbing.h"
#include "LevelDebugScript.h"

using namespace luabind;

LPCSTR command_line() { return (Core.Params); }

#ifdef DEBUG
void check_object(CScriptGameObject* object)
{
    try
    {
        Msg("check_object %s", object->Name());
    }
    catch (...)
    {
        object = object;
    }
}

CScriptGameObject* tpfGetActor()
{
    static bool first_time = true;
    if (first_time)
        ai().script_engine().script_log(eLuaMessageTypeError, "Do not use level.actor function!");
    first_time = false;

    CActor* l_tpActor = smart_cast<CActor*>(Level().CurrentEntity());
    if (l_tpActor)
        return (smart_cast<CGameObject*>(l_tpActor)->lua_game_object());
    else
        return (0);
}

CScriptGameObject* get_object_by_name(LPCSTR caObjectName)
{
    static bool first_time = true;
    if (first_time)
        ai().script_engine().script_log(eLuaMessageTypeError, "Do not use level.object function!");
    first_time = false;

    CGameObject* l_tpGameObject = smart_cast<CGameObject*>(Level().Objects.FindObjectByName(caObjectName));
    if (l_tpGameObject)
        return (l_tpGameObject->lua_game_object());
    else
        return (0);
}
#endif

CScriptGameObject* get_object_by_id(u32 id)
{
    CGameObject* pGameObject = smart_cast<CGameObject*>(Level().Objects.net_Find(id));
    if (!pGameObject || pGameObject->getDestroy())
        return nullptr;

    return pGameObject->lua_game_object();
}

LPCSTR get_weather() { return (*g_pGamePersistent->Environment().GetWeather()); }

LPCSTR get_weather_prev() { return (*g_pGamePersistent->Environment().GetPrevWeather()); }

u32 get_weather_last_shift() { return g_pGamePersistent->Environment().GetWeatherLastShift(); }

extern bool editor_override_weather;

void set_weather(LPCSTR weather_name, bool forced)
{
    if (editor_override_weather)
        return;

    // KRodin: ТЧ погоду всегда надо обновлять форсировано, иначе она почему-то не всегда корректно обновляется. А для ЗП погоды так делать нельзя - будут очень резкие переходы!
    if (!g_pGamePersistent->Environment().USED_COP_WEATHER)
        forced = true;

    g_pGamePersistent->Environment().SetWeather(weather_name, forced);
}

void set_weather_next(LPCSTR weather_name)
{
    if (editor_override_weather)
        return;

    g_pGamePersistent->Environment().SetWeatherNext(weather_name);
}

// Строки живут в WeatherCycles и дескрипторах, пустое имя (WFX или погода ещё не выбрана) отдаём в скрипт как "".
LPCSTR get_weather_env_cycle(u32 idx)
{
    const shared_str name = g_pGamePersistent->Environment().GetCurrentEnvCycle(idx);
    return name.c_str() ? name.c_str() : "";
}

LPCSTR get_weather_env_id(u32 idx)
{
    const shared_str id = g_pGamePersistent->Environment().GetCurrentEnvId(idx);
    return id.c_str() ? id.c_str() : "";
}

// Восстанавливает из сохранения погоду точно такой, какой она была на экране: цикл и оба смешиваемых дескриптора.
bool restore_weather_envs(LPCSTR target, LPCSTR cycle0, LPCSTR id0, LPCSTR cycle1, LPCSTR id1)
{
    if (editor_override_weather)
        return false;

    auto& env = g_pGamePersistent->Environment();
    env.SetGameTime(Level().GetEnvironmentGameDayTimeSec(), Level().game->GetEnvironmentGameTimeFactor());
    return env.RestoreWeatherEnvs(target, cycle0, id0, cycle1, id1);
}

bool set_weather_fx(LPCSTR weather_name)
{
    if (editor_override_weather)
        return false;

    return g_pGamePersistent->Environment().SetWeatherFX(weather_name);
}

bool start_weather_fx_from_time(LPCSTR weather_name, float time)
{
    if (editor_override_weather)
        return false;

    return g_pGamePersistent->Environment().SetWeatherFXFromTime(weather_name, time);
}

bool is_wfx_playing() { return (g_pGamePersistent->Environment().IsWeatherFXPlaying()); }

float get_wfx_time() { return (g_pGamePersistent->Environment().wfx_time); }

void stop_weather_fx() { g_pGamePersistent->Environment().StopWeatherFX(); }

void set_time_factor(float time_factor)
{
    Level().Server->game->SetGameTimeFactor(time_factor);
    GamePersistent().Environment().SetGameTime(Level().GetEnvironmentGameDayTimeSec(), Level().game->GetEnvironmentGameTimeFactor());
}

float get_time_factor() { return (Level().GetGameTimeFactor()); }

void set_game_difficulty(ESingleGameDifficulty dif)
{
    R_ASSERT(dif < egdCount);
    g_SingleGameDifficulty = dif;
    game_cl_Single* game = smart_cast<game_cl_Single*>(Level().game);
    VERIFY(game);
    game->OnDifficultyChanged();
}
ESingleGameDifficulty get_game_difficulty() { return g_SingleGameDifficulty; }

u32 get_time_days()
{
    u32 year = 0, month = 0, day = 0, hours = 0, mins = 0, secs = 0, milisecs = 0;
    split_time((g_pGameLevel && Level().game) ? Level().GetGameTime() : ai().alife().time_manager().game_time(), year, month, day, hours, mins, secs, milisecs);
    return day;
}

u32 get_time_hours()
{
    u32 year = 0, month = 0, day = 0, hours = 0, mins = 0, secs = 0, milisecs = 0;
    split_time((g_pGameLevel && Level().game) ? Level().GetGameTime() : ai().alife().time_manager().game_time(), year, month, day, hours, mins, secs, milisecs);
    return hours;
}

u32 get_time_minutes()
{
    u32 year = 0, month = 0, day = 0, hours = 0, mins = 0, secs = 0, milisecs = 0;
    split_time((g_pGameLevel && Level().game) ? Level().GetGameTime() : ai().alife().time_manager().game_time(), year, month, day, hours, mins, secs, milisecs);
    return mins;
}

float high_cover_in_direction(u32 level_vertex_id, const Fvector& direction)
{
    float y, p;
    direction.getHP(y, p);
    return (ai().level_graph().high_cover_in_direction(y, level_vertex_id));
}

float low_cover_in_direction(u32 level_vertex_id, const Fvector& direction)
{
    float y, p;
    direction.getHP(y, p);
    return (ai().level_graph().low_cover_in_direction(y, level_vertex_id));
}

float cover_in_direction(u32 level_vertex_id, const Fvector& direction)
{
    float y, p;
    direction.getHP(y, p);
    const float high_cover_value = ai().level_graph().high_cover_in_direction(y, level_vertex_id);
    const float low_cover_value = ai().level_graph().low_cover_in_direction(y, level_vertex_id);
    return std::min(high_cover_value, low_cover_value);
}

float rain_factor() { return g_pGamePersistent->Environment().CurrentEnv->rain_density; }

float rain_hemi()
{
    CObject* E = g_pGameLevel->CurrentViewEntity();
    if (E && E->renderable_ROS())
    {
        const float* hemi_cube = E->renderable_ROS()->get_luminocity_hemi_cube();
        float hemi_val = _max(hemi_cube[0], hemi_cube[1]);
        hemi_val = _max(hemi_val, hemi_cube[2]);
        hemi_val = _max(hemi_val, hemi_cube[3]);
        hemi_val = _max(hemi_val, hemi_cube[5]);
        return hemi_val;
    }
    return 0.f;
}

u32 vertex_in_direction(u32 level_vertex_id, Fvector direction, float max_distance)
{
    direction.normalize_safe();
    direction.mul(max_distance);
    Fvector start_position = ai().level_graph().vertex_position(level_vertex_id);
    Fvector finish_position = Fvector(start_position).add(direction);
    u32 result = u32(-1);
    ai().level_graph().farthest_vertex_in_direction(level_vertex_id, start_position, finish_position, result, 0);
    return (ai().level_graph().valid_vertex_id(result) ? result : level_vertex_id);
}

Fvector vertex_position(u32 level_vertex_id) { return (ai().level_graph().vertex_position(level_vertex_id)); }

void map_add_object_spot(u16 id, LPCSTR spot_type, LPCSTR text)
{
    CMapLocation* ml = Level().MapManager().AddMapLocation(spot_type, id);
    if (text && xr_strlen(text))
        ml->SetHint(text);
}

void map_add_object_spot_ser(u16 id, LPCSTR spot_type, LPCSTR text)
{
    CMapLocation* ml = Level().MapManager().AddMapLocation(spot_type, id);
    if (text && xr_strlen(text))
        ml->SetHint(text);

    ml->SetSerializable(true);
}

#include "graph_engine.h"

u16 map_add_user_spot(u8 level_id, Fvector position, LPCSTR spot_type, LPCSTR text)
{
    shared_str level_name = ai().game_graph().header().level((GameGraph::_LEVEL_ID)level_id).name();

    CMapLocation* ml = Level().MapManager().AddUserLocation(spot_type, level_name, position);
    if (xr_strlen(text))
        ml->SetHint(text);

    return ml->ObjectID();
}

void map_change_spot_hint(u16 id, LPCSTR spot_type, LPCSTR text)
{
    CMapLocation* ml = Level().MapManager().GetMapLocation(spot_type, id);
    if (!ml)
        return;
    ml->SetHint(text);
}

void map_change_spot_ser(u16 id, LPCSTR spot_type, BOOL v)
{
    CMapLocation* ml = Level().MapManager().GetMapLocation(spot_type, id);
    if (!ml)
        return;
    ml->SetSerializable(!!v);
}

void prefetch_many_sounds( LPCSTR prefix ) {
  Level().PrefetchManySoundsLater( prefix );
}


void map_remove_object_spot(u16 id, LPCSTR spot_type) { Level().MapManager().RemoveMapLocation(spot_type, id); }

u16 map_has_object_spot(u16 id, LPCSTR spot_type) { return Level().MapManager().HasMapLocation(spot_type, id); }

bool patrol_path_exists(LPCSTR patrol_path) { return (!!ai().patrol_paths().path(patrol_path, true)); }

LPCSTR get_name() { return (*Level().name()); }

void prefetch_sound(LPCSTR name) { Level().PrefetchSound(name); }

CClientSpawnManager& get_client_spawn_manager() { return (Level().client_spawn_manager()); }

void start_stop_menu(CUIDialogWnd* pDialog, bool bDoHideIndicators) { HUD().GetUI()->StartStopMenu(pDialog, bDoHideIndicators); }

void add_dialog_to_render(CUIDialogWnd* pDialog) { HUD().GetUI()->AddDialogToRender(pDialog); }

void remove_dialog_to_render(CUIDialogWnd* pDialog) { HUD().GetUI()->RemoveDialogToRender(pDialog); }

CUIDialogWnd* main_input_receiver() { return HUD().GetUI()->MainInputReceiver(); }

#include "UIGameCustom.h"
#include "ui/UIInventoryWnd.h"
#include "ui/UITradeWnd.h"
#include "ui/UITalkWnd.h"
#include "ui/UICarBodyWnd.h"
#include "UIGameSP.h"
#include "HUDManager.h"
#include "HUDTarget.h"
#include "InventoryBox.h"

CUIWindow* GetInventoryWindow()
{
    CUIGameSP* pGameSP = smart_cast<CUIGameSP*>(HUD().GetUI()->UIGame());
    if (!pGameSP)
        return nullptr;
    return (CUIWindow*)pGameSP->InventoryMenu;
}
CUIWindow* GetTradeWindow()
{
    CUIGameSP* pGameSP = smart_cast<CUIGameSP*>(HUD().GetUI()->UIGame());
    if (!pGameSP)
        return nullptr;
    return (CUIWindow*)pGameSP->TalkMenu->GetTradeWnd();
}
CUIWindow* GetTalkWindow()
{
    CUIGameSP* pGameSP = smart_cast<CUIGameSP*>(HUD().GetUI()->UIGame());
    if (!pGameSP)
        return nullptr;
    return (CUIWindow*)pGameSP->TalkMenu;
}
CScriptGameObject* GetSecondTalker()
{
    CUIGameSP* pGameSP = smart_cast<CUIGameSP*>(HUD().GetUI()->UIGame());
    if (!pGameSP)
        return nullptr;
    CUITalkWnd* wnd = pGameSP->TalkMenu;
    if (wnd == nullptr)
        return nullptr;
    return smart_cast<CGameObject*>(wnd->GetSecondTalker())->lua_game_object();
}
CUIWindow* GetPdaWindow()
{
    CUIGameSP* pGameSP = smart_cast<CUIGameSP*>(HUD().GetUI()->UIGame());
    if (!pGameSP)
        return nullptr;
    return (CUIWindow*)pGameSP->PdaMenu;
}
CUIWindow* GetCarBodyWindow()
{
    CUIGameSP* pGameSP = smart_cast<CUIGameSP*>(HUD().GetUI()->UIGame());
    if (!pGameSP)
        return nullptr;
    return (CUIWindow*)pGameSP->UICarBodyMenu;
}
CScriptGameObject* GetCarBodyTarget()
{
    CUIGameSP* pGameSP = smart_cast<CUIGameSP*>(HUD().GetUI()->UIGame());
    if (!pGameSP)
        return nullptr;
    CUICarBodyWnd* wnd = pGameSP->UICarBodyMenu;
    if (wnd == nullptr)
        return nullptr;
    if (wnd->m_pOthersObject != nullptr)
        return smart_cast<CGameObject*>(wnd->m_pOthersObject)->lua_game_object();
    if (wnd->m_pInventoryBox != nullptr)
        return (wnd->m_pInventoryBox->object().lua_game_object());
    return nullptr;
}

CUIWindow* GetUIChangeLevelWnd()
{
    CUIGameSP* pGameSP = smart_cast<CUIGameSP*>(HUD().GetUI()->UIGame());
    if (!pGameSP)
        return nullptr;
    return (CUIWindow*)pGameSP->UIChangeLevelWnd;
}

script_rq_result PerformRayQuery(Fvector start, Fvector dir, float range, collide::rq_target tgt, CScriptGameObject* ignore)
{
    collide::rq_result RQ;
    script_rq_result res;
    CObject* obj = nullptr;
    if (ignore)
        obj = smart_cast<CObject*>(&(ignore->object()));
    if (Level().ObjectSpace.RayPick(start, dir, range, tgt, RQ, obj))
    {
        res.set_result(RQ);
    }
    return res;
}

/*void DisableActorCallbacks(u32 _fl)
{
    psCallbackFlags.set(_fl, true);
}*/

float GetTargetDist() { return ((CHUDManager*)g_hud)->GetTarget()->GetDist(); }

script_rq_result GetCurrentRayQuery()
{
    collide::rq_result& RQ = HUD().GetCurrentRayQuery();
    script_rq_result res;
    res.set_result(RQ);
    return res;
}

CScriptGameObject* GetTargetObj()
{
    CObject* obj = ((CHUDManager*)g_hud)->GetTarget()->GetObj();
    if (!obj)
        return nullptr;
    return smart_cast<CGameObject*>(obj)->lua_game_object();
}

void hide_indicators()
{
    HUD().GetUI()->UIGame()->HideShownDialogs();

    HUD().GetUI()->HideGameIndicators();
    HUD().GetUI()->HideCrosshair();
}

void show_indicators()
{
    HUD().GetUI()->ShowGameIndicators();
    HUD().GetUI()->ShowCrosshair();
}

bool game_indicators_shown() { return HUD().GetUI()->GameIndicatorsShown(); }

Flags32 get_hud_flags() { return psHUD_Flags; }

bool is_level_present() { return (!!g_pGameLevel); }

bool is_removing_objects_script() { return Level().is_removing_objects(); }

CPHCall* add_call(const luabind::functor<bool>& condition, const luabind::functor<void>& action)
{
    luabind::functor<bool> _condition = condition;
    luabind::functor<void> _action = action;
    CPHScriptCondition* c = xr_new<CPHScriptCondition>(_condition);
    CPHScriptAction* a = xr_new<CPHScriptAction>(_action);
    return Level().ph_commander_scripts().add_call(c, a);
}

void remove_call(const luabind::functor<bool>& condition, const luabind::functor<void>& action)
{
    CPHScriptCondition c(condition);
    CPHScriptAction a(action);
    Level().ph_commander_scripts().remove_call(&c, &a);
}

CPHCall* add_call(const luabind::object& lua_object, LPCSTR condition, LPCSTR action)
{
    //	try{
    //		CPHScriptObjectCondition	*c=xr_new<CPHScriptObjectCondition>(lua_object,condition);
    //		CPHScriptObjectAction		*a=xr_new<CPHScriptObjectAction>(lua_object,action);
    luabind::functor<bool> _condition = object_cast<luabind::functor<bool>>(lua_object[condition]);
    luabind::functor<void> _action = object_cast<luabind::functor<void>>(lua_object[action]);
    CPHScriptObjectConditionN* c = xr_new<CPHScriptObjectConditionN>(lua_object, _condition);
    CPHScriptObjectActionN* a = xr_new<CPHScriptObjectActionN>(lua_object, _action);
    return Level().ph_commander_scripts().add_call_unique(c, c, a, a);
    //	}
    //	catch(...)
    //	{
    //		Msg("add_call excepted!!");
    //	}
}

void remove_call(const luabind::object& lua_object, LPCSTR condition, LPCSTR action)
{
    CPHScriptObjectCondition c(lua_object, condition);
    CPHScriptObjectAction a(lua_object, action);
    Level().ph_commander_scripts().remove_call(&c, &a);
}

CPHCall* add_call(const luabind::object& lua_object, const luabind::functor<bool>& condition, const luabind::functor<void>& action)
{
    CPHScriptObjectConditionN* c = xr_new<CPHScriptObjectConditionN>(lua_object, condition);
    CPHScriptObjectActionN* a = xr_new<CPHScriptObjectActionN>(lua_object, action);
    return Level().ph_commander_scripts().add_call(c, a);
}

void remove_call(const luabind::object& lua_object, const luabind::functor<bool>& condition, const luabind::functor<void>& action)
{
    CPHScriptObjectConditionN c(lua_object, condition);
    CPHScriptObjectActionN a(lua_object, action);
    Level().ph_commander_scripts().remove_call(&c, &a);
}

void remove_calls_for_object(const luabind::object& lua_object)
{
    CPHSriptReqObjComparer c(lua_object);
    Level().ph_commander_scripts().remove_calls(&c);
}

CPHWorld* physics_world() { return ph_world; }
CEnvironment* environment() { return &g_pGamePersistent->Environment(); }

extern bool g_bDisableAllInput;

void disable_input()
{
    g_bDisableAllInput = true;
    if (Actor())
        Actor()->PickupModeOff();
}
void enable_input()
{
    g_bDisableAllInput = false;

    Fvector2 pos = GetUICursor()->GetCursorPosition();
    GetUICursor()->SetUICursorPosition(pos);
}

bool g_block_all_except_movement{};
bool g_actor_allow_ladder{true};
bool g_actor_allow_pda{true};

void block_all_except_movement(bool b) { g_block_all_except_movement = b; }

bool only_movement_allowed() { return g_block_all_except_movement; }

void set_actor_allow_ladder(bool b) { g_actor_allow_ladder = b; }

bool actor_ladder_allowed() { return g_actor_allow_ladder; }

void set_actor_allow_pda(bool b) { g_actor_allow_pda = b; }

bool actor_pda_allowed() { return g_actor_allow_pda; }

void spawn_phantom(const Fvector& position) { Level().spawn_item("m_phantom", position, u32(-1), u16(-1), false); }

Fbox get_bounding_volume() { return Level().ObjectSpace.GetBoundingVolume(); }

void iterate_sounds(LPCSTR prefix, u32 max_count, const CScriptCallbackEx<void>& callback)
{
    for (int j = 0, N = _GetItemCount(prefix); j < N; ++j)
    {
        string_path fn, S;
        _GetItem(prefix, j, S);
        if (FS.exist(fn, "$game_sounds$", S, ".ogg"))
            callback(prefix);

        for (u32 i = 0; i < max_count; ++i)
        {
            string_path name;
            sprintf_s(name, "%s%d", S, i);
            if (FS.exist(fn, "$game_sounds$", name, ".ogg"))
                callback(name);
        }
    }
}

void iterate_sounds1(LPCSTR prefix, u32 max_count, const luabind::functor<void>& functor)
{
    CScriptCallbackEx<void> temp;
    temp.set(functor);
    iterate_sounds(prefix, max_count, temp);
}

void iterate_sounds2(LPCSTR prefix, u32 max_count, const luabind::object& object, const luabind::functor<void>& functor)
{
    CScriptCallbackEx<void> temp;
    temp.set(functor, object);
    iterate_sounds(prefix, max_count, temp);
}

#include "actoreffector.h"
float add_cam_effector(LPCSTR fn, int id, bool cyclic, LPCSTR cb_func)
{
    CAnimatorCamEffectorScriptCB* e = xr_new<CAnimatorCamEffectorScriptCB>(cb_func);
    e->SetType((ECamEffectorType)id);
    e->SetCyclic(cyclic);
    e->Start(fn);
    Actor()->Cameras().AddCamEffector(e);
    return e->GetAnimatorLength();
}

float add_cam_effector2(LPCSTR fn, int id, bool cyclic, LPCSTR cb_func)
{
    CAnimatorCamEffectorScriptCB* e = xr_new<CAnimatorCamEffectorScriptCB>(cb_func);
    e->m_bAbsolutePositioning = true;
    e->SetType((ECamEffectorType)id);
    e->SetCyclic(cyclic);
    e->Start(fn);
    Actor()->Cameras().AddCamEffector(e);
    return e->GetAnimatorLength();
}

void remove_cam_effector(int id) { Actor()->Cameras().RemoveCamEffector((ECamEffectorType)id); }

float get_snd_volume() { return psSoundVFactor; }

void set_snd_volume(float v)
{
    psSoundVFactor = v;
    clamp(psSoundVFactor, 0.0f, 1.0f);
}

void set_music_volume(float v) { Level().SetMusicVolume(v); }
float get_music_volume() { return Level().GetMusicVolume(); }


#include "actor_statistic_mgr.h"
void add_actor_points(LPCSTR sect, LPCSTR detail_key, int cnt, int pts) { return Actor()->StatisticMgr().AddPoints(sect, detail_key, cnt, pts); }

void add_actor_points_str(LPCSTR sect, LPCSTR detail_key, LPCSTR str_value) { return Actor()->StatisticMgr().AddPoints(sect, detail_key, str_value); }

int get_actor_points(LPCSTR sect) { return Actor()->StatisticMgr().GetSectionPoints(sect); }

void remove_actor_points(LPCSTR sect, LPCSTR detail_key) { Actor()->StatisticMgr().RemovePoints(sect, detail_key); }
extern int get_actor_ranking();
extern void add_human_to_top_list(u16 id);
extern void remove_human_from_top_list(u16 id);

#include "ActorEffector.h"
void add_complex_effector(LPCSTR section, int id) { AddEffector(Actor(), id, section); }

void remove_complex_effector(int id) { RemoveEffector(Actor(), id); }

#include "postprocessanimator.h"
void add_pp_effector(LPCSTR fn, int id, bool cyclic)
{
    CPostprocessAnimator* pp = xr_new<CPostprocessAnimator>(id, cyclic);
    pp->Load(fn);
    Actor()->Cameras().AddPPEffector(pp);
}

void remove_pp_effector(int id)
{
    CPostprocessAnimator* pp = smart_cast<CPostprocessAnimator*>(Actor()->Cameras().GetPPEffector((EEffectorPPType)id));

    if (pp)
        pp->Stop(1.0f);
}

void set_pp_effector_factor(int id, float f, float f_sp)
{
    CPostprocessAnimator* pp = smart_cast<CPostprocessAnimator*>(Actor()->Cameras().GetPPEffector((EEffectorPPType)id));

    if (pp)
        pp->SetDesiredFactor(f, f_sp);
}

void set_pp_effector_factor2(int id, float f)
{
    CPostprocessAnimator* pp = smart_cast<CPostprocessAnimator*>(Actor()->Cameras().GetPPEffector((EEffectorPPType)id));

    if (pp)
        pp->SetCurrentFactor(f);
}

#include "relation_registry.h"

int g_community_goodwill(LPCSTR _community, int _entity_id)
{
    CHARACTER_COMMUNITY c;
    c.set(_community);

    return RELATION_REGISTRY().GetCommunityGoodwill(c.index(), u16(_entity_id));
}

void g_set_community_goodwill(LPCSTR _community, int _entity_id, int val)
{
    CHARACTER_COMMUNITY c;
    c.set(_community);
    RELATION_REGISTRY().SetCommunityGoodwill(c.index(), u16(_entity_id), val);
}

void g_change_community_goodwill(LPCSTR _community, int _entity_id, int val)
{
    CHARACTER_COMMUNITY c;
    c.set(_community);
    RELATION_REGISTRY().ChangeCommunityGoodwill(c.index(), u16(_entity_id), val);
}
int g_get_personal_goodwill(int _who_id, int _to_whom_id) { return RELATION_REGISTRY().GetGoodwill(u16(_who_id), u16(_to_whom_id)); }
void g_set_personal_goodwill(int _who_id, int _to_whom_id, int _amount) { RELATION_REGISTRY().SetGoodwill(u16(_who_id), u16(_to_whom_id), _amount); }
void g_change_personal_goodwill(int _who_id, int _to_whom_id, int _amount)
{
    CHARACTER_GOODWILL gw = RELATION_REGISTRY().GetGoodwill(u16(_who_id), u16(_to_whom_id));
    RELATION_REGISTRY().SetGoodwill(u16(_who_id), u16(_to_whom_id), gw + _amount);
}
void g_clear_personal_goodwill(int _who_id, int _to_whom_id) { RELATION_REGISTRY().ClearGoodwill(u16(_who_id), u16(_to_whom_id)); }
void g_clear_personal_relations(int _who_id) { RELATION_REGISTRY().ClearRelations(u16(_who_id)); }
void set_ignore_game_state_update() { Game().m_need_to_update = false; }

static void g_set_artefact_position(const u32 i, const float x, const float y, const float z)
{
    if (fis_zero(x) && fis_zero(y) && fis_zero(z))
        shader_exports.set_artefact_position(i, Fvector2{});
    else
    {
        Fvector pos{x, y, z};
        Device.mView.transform_tiny(pos);
        shader_exports.set_artefact_position(i, Fvector2{pos.x, pos.z});
    }
}

static void g_set_anomaly_position(const u32 i, const float x, const float y, const float z)
{
    if (fis_zero(x) && fis_zero(y) && fis_zero(z))
        shader_exports.set_anomaly_position(i, Fvector2{});
    else
    {
        Fvector pos{x, y, z};
        Device.mView.transform_tiny(pos);
        shader_exports.set_anomaly_position(i, Fvector2{pos.x, pos.z});
    }
}

static void g_set_detector_params(const int _one, const int _two) { shader_exports.set_detector_params(Ivector2{_one, _two}); }

#include "game_sv_single.h"
void AdvanceGameTime(u32 _ms)
{
    auto game = smart_cast<game_sv_Single*>(Level().Server->game);
    game->alife().time_manager().advance_game_time(_ms);

    Level().game->SetGameTimeFactor(ai().get_alife() ? ai().alife().time().game_time() : Level().GetGameTime(), Level().game->GetGameTimeFactor());
    GamePersistent().Environment().SetGameTime(Level().GetEnvironmentGameDayTimeSec(), Level().game->GetEnvironmentGameTimeFactor());
}

//
void send_event_key_press(int dik) //Нажатие клавиши
{
    Level().IR_OnKeyboardPress(dik);
}
void send_event_key_release(int dik) //Отпускание клавиши
{
    Level().IR_OnKeyboardRelease(dik);
}
void send_event_key_hold(int dik) //Удержание клавиши.
{
    Level().IR_OnKeyboardHold(dik);
}
void send_event_mouse_wheel(int vol) //Вращение колеса мыши
{
    Level().IR_OnMouseWheel(vol);
}
//

// Real Wolf 07.07.2014
u32 vertex_id(const Fvector& vec) { return ai().level_graph().vertex_id(vec); }

u32 vertex_id(u32 node, const Fvector& vec) { return ai().level_graph().vertex_id(node, vec); }

u32 nearest_vertex_id(const Fvector& vec) { return ai().level_graph().nearest_vertex_id(vec); }

void update_inventory_window() { HUD().GetUI()->UIGame()->ReInitShownUI(); }

void update_inventory_weight()
{
    CUIGameSP* pGameSP = smart_cast<CUIGameSP*>(HUD().GetUI()->UIGame());
    if (pGameSP)
        pGameSP->InventoryMenu->UpdateWeight();
}

void change_level(GameGraph::_GRAPH_ID game_vertex_id, u32 level_vertex_id, Fvector pos, Fvector dir)
{
    NET_Packet p;
    p.w_begin(M_CHANGE_LEVEL);
    p.w(&game_vertex_id, sizeof(game_vertex_id));
    p.w(&level_vertex_id, sizeof(level_vertex_id));
    p.w_vec3(pos);
    p.w_vec3(dir);
    Level().Send(p, net_flags(TRUE));
}

void set_cam_inert(float v)
{
    psCamInert = v;
    clamp(psCamInert, 0.0f, 1.0f);
}

void set_monster_relation(LPCSTR from, LPCSTR to, int rel) { MONSTER_COMMUNITY::set_relation((MONSTER_COMMUNITY_ID)from, (MONSTER_COMMUNITY_ID)to, rel); }

void patrol_path_add(LPCSTR patrol_path, CPatrolPath* path) { ai().patrol_paths_raw().add_path(shared_str(patrol_path), path); }

void patrol_path_remove(LPCSTR patrol_path) { ai().patrol_paths_raw().remove_path(shared_str(patrol_path)); }

bool valid_vertex_id(u32 level_vertex_id) { return ai().level_graph().valid_vertex_id(level_vertex_id); }

u32 vertex_count() { return ai().level_graph().header().vertex_count(); }

void disable_vertex(u32 vertex_id) { ai().level_graph().set_mask(vertex_id); }
void enable_vertex(u32 vertex_id) { ai().level_graph().clear_mask(vertex_id); }

bool is_accessible_vertex_id(u32 level_vertex_id) { return ai().level_graph().is_accessible(level_vertex_id); }

IC Fvector construct_position(u32 level_vertex_id, float x, float z) { return Fvector().set(x, ai().level_graph().vertex_plane_y(level_vertex_id, x, z), z); }

IC bool CSpaceRestrictionBase_inside(Fsphere m_sphere, const Fvector& position, const float& radius)
{
    Fsphere sphere;
    sphere.P = position;
    sphere.R = radius;
    return sphere.intersect(m_sphere);
}

bool CSpaceRestrictionBase_inside(Fsphere m_sphere, u32 level_vertex_id, bool partially_inside, float radius = EPS_L)
{
    const Fvector& position = ai().level_graph().vertex_position(level_vertex_id);
    float offset = ai().level_graph().header().cell_size() * .5f - EPS_L;
    if (partially_inside)
        return (CSpaceRestrictionBase_inside(m_sphere, construct_position(level_vertex_id, position.x + offset, position.z + offset), radius) ||
                CSpaceRestrictionBase_inside(m_sphere, construct_position(level_vertex_id, position.x + offset, position.z - offset), radius) ||
                CSpaceRestrictionBase_inside(m_sphere, construct_position(level_vertex_id, position.x - offset, position.z + offset), radius) ||
                CSpaceRestrictionBase_inside(m_sphere, construct_position(level_vertex_id, position.x - offset, position.z - offset), radius) ||
                CSpaceRestrictionBase_inside(m_sphere, Fvector().set(position.x, position.y, position.z), radius));
    else
        return (CSpaceRestrictionBase_inside(m_sphere, construct_position(level_vertex_id, position.x + offset, position.z + offset), radius) &&
                CSpaceRestrictionBase_inside(m_sphere, construct_position(level_vertex_id, position.x + offset, position.z - offset), radius) &&
                CSpaceRestrictionBase_inside(m_sphere, construct_position(level_vertex_id, position.x - offset, position.z + offset), radius) &&
                CSpaceRestrictionBase_inside(m_sphere, construct_position(level_vertex_id, position.x - offset, position.z - offset), radius) &&
                CSpaceRestrictionBase_inside(m_sphere, Fvector().set(position.x, position.y, position.z), radius));
}

void iterate_vertices_inside(Fvector P, float R, bool partially_inside, const luabind::functor<void>& funct)
{
    Fvector start, dest;
    start.sub(Fvector().set(0, 0, 0), Fvector().set(R, 0.f, R));
    dest.add(Fvector().set(0, 0, 0), Fvector().set(R, 0.f, R));
    start.add(P);
    dest.add(P);
    Fsphere m_sphere;
    m_sphere.P = P;
    m_sphere.R = R;
    ai().level_graph().iterate_vertices(start, dest, [&](const auto& vertex) {
        if (CSpaceRestrictionBase_inside(m_sphere, ai().level_graph().vertex_id(&vertex), partially_inside))
            funct(ai().level_graph().vertex_id(&vertex));
    });
}

void iterate_vertices_border(Fvector P, float R, const luabind::functor<void>& funct)
{
    Fvector start, dest;
    start.sub(Fvector().set(0, 0, 0), Fvector().set(R, 0.f, R));
    dest.add(Fvector().set(0, 0, 0), Fvector().set(R, 0.f, R));
    start.add(P);
    dest.add(P);
    Fsphere m_sphere;
    m_sphere.P = P;
    m_sphere.R = R;
    ai().level_graph().iterate_vertices(start, dest, [&](const auto& vertex) {
        if (CSpaceRestrictionBase_inside(m_sphere, ai().level_graph().vertex_id(&vertex), true) &&
            !CSpaceRestrictionBase_inside(m_sphere, ai().level_graph().vertex_id(&vertex), false))
            funct(ai().level_graph().vertex_id(&vertex));
    });
}

int get_character_community_team(LPCSTR comm)
{
    CHARACTER_COMMUNITY community;
    community.set(comm);
    return community.team();
}

#include "../xr_3da/fdemorecord.h"

void demo_record_start()
{ 
    string_path fn{};
    g_pGameLevel->Cameras().AddCamEffector(xr_new<CDemoRecord>(fn));
}

void demo_record_stop() 
{
    g_pGameLevel->Cameras().RemoveCamEffector(cefDemo);
}

Fvector demo_record_get_position()
{ 
    CDemoRecord* demo = (CDemoRecord*)g_pGameLevel->Cameras().GetCamEffector(cefDemo); 
    return demo->m_Position;
}

void demo_record_set_position(Fvector p)
{
    CDemoRecord* demo = (CDemoRecord*)g_pGameLevel->Cameras().GetCamEffector(cefDemo);
    demo->m_Position = p;
}

Fvector demo_record_get_HPB()
{
    CDemoRecord* demo = (CDemoRecord*)g_pGameLevel->Cameras().GetCamEffector(cefDemo);
    return demo->m_HPB;
}

void demo_record_set_HPB(Fvector p)
{
    CDemoRecord* demo = (CDemoRecord*)g_pGameLevel->Cameras().GetCamEffector(cefDemo);
    demo->m_HPB = p;
}

void demo_record_set_direct_input(bool f)
{
    CDemoRecord* demo = (CDemoRecord*)g_pGameLevel->Cameras().GetCamEffector(cefDemo);
    demo->m_b_redirect_input_to_level = f;
}

CEffectorBobbing* get_effector_bobbing() { return Actor()->GetEffectorBobbing(); }

void iterate_nearest(const Fvector& pos, float radius, luabind::functor<bool> functor)
{
    xr_vector<CObject*> m_nearest;
    Level().ObjectSpace.GetNearest(m_nearest, pos, radius, NULL);

    if (!m_nearest.size())
        return;

    xr_vector<CObject*>::iterator it = m_nearest.begin();
    xr_vector<CObject*>::iterator it_e = m_nearest.end();
    for (; it != it_e; it++)
    {
        CGameObject* obj = smart_cast<CGameObject*>(*it);
        if (!obj)
            continue;
        if (functor(obj->lua_game_object()))
            break;
    }
}

float is_ray_intersect_sphere(Fvector pos, Fvector dir, Fvector C, float R)
{
    Fsphere sphere;
    sphere.P = C;
    sphere.R = R;
    dir.normalize_safe();
    float dist;
    return sphere.intersect_ray(pos, dir, dist) == Fsphere::rpNone ? -1.0f : dist;
}

DBG_ScriptObject* get_object(u16 id)
{
    xr_map<u16, DBG_ScriptObject*>::iterator it = Level().getScriptRenderQueue()->find(id);
    if (it == Level().getScriptRenderQueue()->end())
        return nullptr;

    return it->second;
}

void remove_object(u16 id)
{
    DBG_ScriptObject* dbg_obj = get_object(id);
    if (!dbg_obj)
        return;

    xr_delete(dbg_obj);
    Level().getScriptRenderQueue()->erase(id);
}

DBG_ScriptObject* add_object(u16 id, DebugRenderType type)
{
    remove_object(id);
    DBG_ScriptObject* dbg_obj{};

    switch (type)
    {
    case eDBGSphere: dbg_obj = xr_new<DBG_ScriptSphere>(); break;
    case eDBGBox: dbg_obj = xr_new<DBG_ScriptBox>(); break;
    case eDBGLine: dbg_obj = xr_new<DBG_ScriptLine>(); break;
    default: R_ASSERT(false, "Wrong debug object type used!");
    }

    R_ASSERT(dbg_obj);
    Level().getScriptRenderQueue()->emplace(mk_pair(id, dbg_obj));

    return dbg_obj;
}


static void shader_set_custom_param_vector(const char* key, const Fvector4 v) { shader_exports.set_custom_params(key, v); }

static Fvector4 shader_get_custom_param_vector(const char* key) { return shader_exports.get_custom_params(key); }

static void shader_set_custom_param(const char* key, float x, float y, float z, float w) { shader_exports.set_custom_params(key, Fvector4{x, y, z, w}); }

static void shader_get_custom_param(const char* key, float& x, float& y, float& z, float& w)
{
    const auto& v = shader_exports.get_custom_params(key);
    x = v.x;
    y = v.y;
    z = v.z;
    w = v.w;
}


void CLevel::script_register(lua_State* L)
{
    module(L)[(class_<CEnvDescriptor>("CEnvDescriptor")
                  .def_readwrite("fog_density", &CEnvDescriptor::fog_density)
                  .def_readwrite("fog_distance", &CEnvDescriptor::fog_distance)
                  .def_readwrite("far_plane", &CEnvDescriptor::far_plane)
                  .def_readwrite("sun_dir", &CEnvDescriptor::sun_dir)
                  .def_readwrite("wind_velocity", &CEnvDescriptor::wind_velocity)
                  .def_readwrite("wind_direction", &CEnvDescriptor::wind_direction)
                  .def_readwrite("m_fSunShaftsIntensity", &CEnvDescriptor::m_fSunShaftsIntensity)
                  .property("m_identifier", [](CEnvDescriptor* self) { return self->m_identifier.c_str(); })
                  .def("set_env_ambient", &CEnvDescriptor::setEnvAmbient),
              class_<CEnvironment>("CEnvironment")
                  .def("getCurrentWeather", [](CEnvironment* self, const size_t idx) { R_ASSERT(idx < 2); return self->Current[idx]; }),

              class_<CPHCall>("CPHCall").def("set_pause", &CPHCall::setPause),

              class_<CEffectorBobbing>("CEffectorBobbing")
                  .def_readwrite("run_amplitude", &CEffectorBobbing::m_fAmplitudeRun)
                  .def_readwrite("walk_amplitude", &CEffectorBobbing::m_fAmplitudeWalk)
                  .def_readwrite("limp_amplitude", &CEffectorBobbing::m_fAmplitudeLimp)
                  .def_readwrite("run_speed", &CEffectorBobbing::m_fSpeedRun)
                  .def_readwrite("walk_speed", &CEffectorBobbing::m_fSpeedWalk)
                  .def_readwrite("limp_speed", &CEffectorBobbing::m_fSpeedLimp),

        class_<DBG_ScriptObject>("DBG_ScriptObject")
                  .enum_("dbg_type")[(
                      value("line", (int)DebugRenderType::eDBGLine), 
                      value("sphere", (int)DebugRenderType::eDBGSphere), 
                      value("box", (int)DebugRenderType::eDBGBox)
                  )]
                  .def("cast_dbg_sphere", &DBG_ScriptObject::cast_dbg_sphere)
                  .def("cast_dbg_box", &DBG_ScriptObject::cast_dbg_box)
                  .def("cast_dbg_line", &DBG_ScriptObject::cast_dbg_line)
                  .def_readwrite("color", &DBG_ScriptObject::m_color)
                  .def_readwrite("hud", &DBG_ScriptObject::m_hud)
                  .def_readwrite("visible", &DBG_ScriptObject::m_visible),

              class_<DBG_ScriptSphere, DBG_ScriptObject>("DBG_ScriptSphere")
                .def_readwrite("matrix", &DBG_ScriptSphere::m_mat),
              class_<DBG_ScriptBox, DBG_ScriptObject>("DBG_ScriptBox")
                .def_readwrite("matrix", &DBG_ScriptBox::m_mat)
                .def_readwrite("size", &DBG_ScriptBox::m_size),
              class_<DBG_ScriptLine, DBG_ScriptObject>("DBG_ScriptLine")
                .def_readwrite("point_a", &DBG_ScriptLine::m_point_a)
                .def_readwrite("point_b", &DBG_ScriptLine::m_point_b))];

        module(L, "debug_render")[(
            def("add_object", add_object), 
            def("remove_object", remove_object), 
            def("get_object", get_object)
        )];

        module(L, "level")[(
            // obsolete\deprecated
            def("object_by_id", &get_object_by_id), def("is_removing_objects", &is_removing_objects_script),
#ifdef DEBUG
            def("debug_object", &get_object_by_name), def("debug_actor", &tpfGetActor), def("check_object", &check_object),
#endif

            def("get_weather", &get_weather), def("get_weather_prev", &get_weather_prev), def("get_weather_last_shift", &get_weather_last_shift), def("set_weather", &set_weather),
            def("set_weather_next", &set_weather_next), def("get_weather_env_cycle", &get_weather_env_cycle), def("get_weather_env_id", &get_weather_env_id),
            def("restore_weather_envs", &restore_weather_envs), def("set_weather_fx", &set_weather_fx), def("start_weather_fx_from_time", &start_weather_fx_from_time),
            def("is_wfx_playing", &is_wfx_playing), def("get_wfx_time", &get_wfx_time), def("stop_weather_fx", &stop_weather_fx), def("environment", &environment),

            // interactive grass / bushes: a still bender (id, position, radius (<= 0: default), strength[, direction: pushes only along it]) until removed by id (tests)
            def("grass_bender_place", [](u16 id, const Fvector& pos, float radius, float strength) { g_pGamePersistent->GrassBendersPlace(id, pos, {0.f, -99.f, 0.f}, radius, strength); }),
            def("grass_bender_place", [](u16 id, const Fvector& pos, float radius, float strength, const Fvector& dir) { g_pGamePersistent->GrassBendersPlace(id, pos, dir, radius, strength); }),
            def("grass_bender_remove", [](u16 id) { g_pGamePersistent->GrassBendersRemoveById(id); }),
            // an explosion bender like a grenade's (Explosive.cpp: radius = blast radius x 2), runs out by itself
            def("grass_bender_explosion", [](u16 id, const Fvector& pos, float radius) { g_pGamePersistent->GrassBendersAddExplosion(id, pos, {0.f, -99.f, 0.f}, 1.33f, ps_ssfx_int_grass_params_2.y, ps_ssfx_int_grass_params_2.x, radius); }),

            def("set_time_factor", &set_time_factor), def("get_time_factor", &get_time_factor),

            def("set_game_difficulty", &set_game_difficulty), def("get_game_difficulty", &get_game_difficulty),

            def("get_time_days", &get_time_days), def("get_time_hours", &get_time_hours), def("get_time_minutes", &get_time_minutes),

            def("high_cover_in_direction", &high_cover_in_direction), def("low_cover_in_direction", &low_cover_in_direction), def("cover_in_direction", &cover_in_direction),
            def("vertex_in_direction", &vertex_in_direction), def("rain_factor", &rain_factor), def("rain_hemi", rain_hemi),
            def("rain_wetness", [] { return g_pGamePersistent->Environment().wetness_factor; }),
            def("set_rain_wetness", [](float val) {
                clamp(val, 0.f, 1.f);
                g_pGamePersistent->Environment().wetness_factor = val;
            }),
            def("patrol_path_exists", &patrol_path_exists), def("vertex_position", &vertex_position), def("name", &get_name), def("prefetch_sound", &prefetch_sound),

            def("prefetch_sound", prefetch_sound),
            def("prefetch_many_sounds", prefetch_many_sounds ),

            def("client_spawn_manager", &get_client_spawn_manager),

            def("map_add_object_spot_ser", &map_add_object_spot_ser), def("map_add_object_spot", &map_add_object_spot), def("map_remove_object_spot", &map_remove_object_spot),
            def("map_has_object_spot", &map_has_object_spot), def("map_change_spot_hint", &map_change_spot_hint), def("map_change_spot_ser", &map_change_spot_ser),
            def("map_add_user_spot", &map_add_user_spot),

            def("start_stop_menu", &start_stop_menu), def("add_dialog_to_render", &add_dialog_to_render), def("remove_dialog_to_render", &remove_dialog_to_render),
            def("main_input_receiver", &main_input_receiver), def("hide_indicators", &hide_indicators), def("show_indicators", &show_indicators),
            def("game_indicators_shown", &game_indicators_shown), def("get_hud_flags", &get_hud_flags),
            def("add_call", ((CPHCall * (*)(const luabind::functor<bool>&, const luabind::functor<void>&)) & add_call)),
            def("add_call", ((CPHCall * (*)(const luabind::object&, const luabind::functor<bool>&, const luabind::functor<void>&)) & add_call)),
            def("add_call", ((CPHCall * (*)(const luabind::object&, LPCSTR, LPCSTR)) & add_call)),
            def("remove_call", ((void (*)(const luabind::functor<bool>&, const luabind::functor<void>&)) & remove_call)),
            def("remove_call", ((void (*)(const luabind::object&, const luabind::functor<bool>&, const luabind::functor<void>&)) & remove_call)),
            def("remove_call", ((void (*)(const luabind::object&, LPCSTR, LPCSTR)) & remove_call)), def("remove_calls_for_object", remove_calls_for_object),

            def("present", is_level_present),

            def("disable_input", disable_input), def("enable_input", enable_input), 

            def("only_allow_movekeys", block_all_except_movement), def("only_movekeys_allowed", only_movement_allowed),

            def("set_actor_allow_ladder", set_actor_allow_ladder), def("actor_ladder_allowed", actor_ladder_allowed),
            def("set_actor_allow_pda", set_actor_allow_pda), def("actor_pda_allowed", actor_pda_allowed),

            def("spawn_phantom", spawn_phantom),

            def("get_bounding_volume", &get_bounding_volume),

            def("iterate_sounds", &iterate_sounds1), def("iterate_sounds", &iterate_sounds2), def("physics_world", &physics_world), def("get_snd_volume", &get_snd_volume),
            def("set_snd_volume", &set_snd_volume), def("set_music_volume", &set_music_volume), def("get_music_volume", &get_music_volume),
            def("add_cam_effector", &add_cam_effector), def("add_cam_effector2", &add_cam_effector2),
            def("remove_cam_effector", &remove_cam_effector), def("add_pp_effector", &add_pp_effector), def("set_pp_effector_factor", &set_pp_effector_factor),
            def("set_pp_effector_factor", &set_pp_effector_factor2), def("remove_pp_effector", &remove_pp_effector),

            def("demo_record_start", &demo_record_start), def("demo_record_stop", &demo_record_stop),
            def("demo_record_get_position", &demo_record_get_position), def("demo_record_set_position", &demo_record_set_position),
            def("demo_record_get_HPB", &demo_record_get_HPB), def("demo_record_set_HPB", &demo_record_set_HPB),
            def("demo_record_set_direct_input", &demo_record_set_direct_input),

            def("add_complex_effector", &add_complex_effector), def("remove_complex_effector", &remove_complex_effector),

            def("game_id", &GameID), def("set_ignore_game_state_update", &set_ignore_game_state_update),

            def("get_inventory_wnd", &GetInventoryWindow), def("get_talk_wnd", &GetTalkWindow), def("get_trade_wnd", &GetTradeWindow), def("get_pda_wnd", &GetPdaWindow),
            def("get_car_body_wnd", &GetCarBodyWindow), def("get_second_talker", &GetSecondTalker), def("get_car_body_target", &GetCarBodyTarget),
            def("get_change_level_wnd", &GetUIChangeLevelWnd),

            def("ray_query", &PerformRayQuery),

            // Real Wolf 07.07.2014
            def("vertex_id", ((u32(*)(const Fvector&)) & vertex_id)), def("vertex_id", ((u32(*)(u32, const Fvector&)) & vertex_id)), def("nearest_vertex_id", &nearest_vertex_id),

            def("advance_game_time", &AdvanceGameTime),

            def("get_target_dist", &GetTargetDist), def("get_target_obj", &GetTargetObj), def("get_current_ray_query", &GetCurrentRayQuery),
            //
            def("send_event_key_press", &send_event_key_press), def("send_event_key_release", &send_event_key_release), def("send_event_key_hold", &send_event_key_hold),
            def("send_event_mouse_wheel", &send_event_mouse_wheel),

            def("iterate_nearest", &iterate_nearest),

            def("change_level", &change_level), def("set_cam_inert", &set_cam_inert), def("set_monster_relation", &set_monster_relation), def("patrol_path_add", &patrol_path_add),
            def("patrol_path_remove", &patrol_path_remove), def("valid_vertex_id", &valid_vertex_id), def("vertex_count", &vertex_count), def("disable_vertex", &disable_vertex),
            def("enable_vertex", &enable_vertex), def("is_accessible_vertex_id", &is_accessible_vertex_id), def("iterate_vertices_inside", &iterate_vertices_inside),
            def("iterate_vertices_border", &iterate_vertices_border), def("get_character_community_team", &get_character_community_team),

            def("get_effector_bobbing", &get_effector_bobbing), def("is_ray_intersect_sphere", &is_ray_intersect_sphere),

            def("block_action", [](EGameActions action) { Level().block_action(action); }),
            def("unblock_action", [](EGameActions action) { Level().unblock_action(action); })
    )],

        module(L, "actor_stats")[(def("add_points", &add_actor_points), def("add_points_str", &add_actor_points_str), def("get_points", &get_actor_points),
                                 def("remove_points", &remove_actor_points), def("add_to_ranking", &add_human_to_top_list), def("remove_from_ranking", &remove_human_from_top_list),
                                 def("get_actor_ranking", &get_actor_ranking))];

    module(L)[def("command_line", &command_line)];

    module(L, "relation_registry")[(def("community_goodwill", &g_community_goodwill), def("set_community_goodwill", &g_set_community_goodwill),
                                   def("change_community_goodwill", &g_change_community_goodwill), def("get_personal_goodwill", &g_get_personal_goodwill),
                                   def("set_personal_goodwill", &g_set_personal_goodwill), def("change_personal_goodwill", &g_change_personal_goodwill),
                                   def("clear_personal_goodwill", &g_clear_personal_goodwill), def("clear_personal_relations", &g_clear_personal_relations))];
    //установка параметров для шейдеров из скриптов
    module(L)[(def("set_artefact_slot", &g_set_artefact_position), def("set_anomaly_slot", &g_set_anomaly_position), def("set_detector_mode", &g_set_detector_params),
              def("set_pda_params", [](const Fvector& p) { shader_exports.set_pda_params(p); }), def("update_inventory_window", &update_inventory_window),

           def("set_dof_params", [](const float& p1, const float& p2, const float& p3, const float& p4) { shader_exports.set_dof_params(p1, p2, p3, p4); }),

              def("update_inventory_weight", &update_inventory_weight),

              class_<enum_exporter<collide::rq_target>>("rq_target")
                  .enum_("rq_target")[(value("rqtNone", int(collide::rqtNone)), value("rqtObject", int(collide::rqtObject)), value("rqtStatic", int(collide::rqtStatic)),
                                      value("rqtShape", int(collide::rqtShape)), value("rqtObstacle", int(collide::rqtObstacle)), value("rqtBoth", int(collide::rqtBoth)),
                                      value("rqtDyn", int(collide::rqtDyn)))],

           def("shader_set_custom_param_vector", &shader_set_custom_param_vector),
           def("shader_get_custom_param_vector", &shader_get_custom_param_vector),
           def("shader_set_custom_param", &shader_set_custom_param),
           def("shader_get_custom_param", &shader_get_custom_param, pure_out_value<2>() + pure_out_value<3>() + pure_out_value<4>() + pure_out_value<5>())
   )];
}
