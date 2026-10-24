#include "stdafx.h"
#include "..\xr_3da\XR_IOConsole.h"
#include "..\xr_3da\xr_ioc_cmd.h"
#include "../xr_3da/customhud.h"
#include "../xr_3da/fdemorecord.h"
#include "../xr_3da/fdemoplay.h"
#include "xrMessages.h"
#include "xrserver.h"
#include "level.h"
#include "ai_debug.h"
#include "alife_simulator.h"
#include "game_cl_base.h"
#include "game_cl_single.h"
#include "game_sv_single.h"
#include "hit.h"
#include "PHDestroyable.h"
#include "actor.h"
#include "Actor_Flags.h"
#include "customzone.h"
#include "script_engine.h"
#include "xrServer_Objects.h"
#include "ui/UIMainIngameWnd.h"
#include "PhysicsGamePars.h"
#include "phworld.h"
#include "string_table.h"
#include "ai_space.h"
#include "ai/monsters/BaseMonster/base_monster.h"
#include "date_time.h"
#include "mt_config.h"
#include "zone_effector.h"
#include "GameTask.h"
#include "MainMenu.h"
#include "saved_game_wrapper.h"
#include "level_graph.h"
#include "cameralook.h"
#include "ai_object_location.h"
#include "InfoPortion.h"

#ifdef DEBUG
#include "PHDebug.h"
#include "ui/UIDebugFonts.h"
#include "game_graph.h"
#endif // DEBUG

#include "hudmanager.h"
#include "../xr_3da/x_ray.h"
#include "ui/UIModel.h"
#include <filesystem>

// 3D item icons in inventory cells (CUICellItem::Update3DIcon; also [ui3d_cell_icons] enabled)
extern BOOL g_ui3d_cell_icons;
extern float g_ui3d_cell_icons_scale;

// 3D models in UI: the projection of every model (CUIModel::IsOrthoEffective)
constexpr xr_token ui3d_projection_token[] = {{"model", 0}, {"ortho", 1}, {"perspective", 2}, {nullptr, 0}};

string_path g_last_saved_game;

extern u64 g_qwStartGameTime;
extern u64 g_qwEStartGameTime;

ENGINE_API
extern float psHUD_FOV_def;
extern float psSqueezeVelocity;

extern int x_m_x;
extern int x_m_z;
#ifdef DEBUG
extern BOOL g_ShowAnimationInfo;
#endif // DEBUG
extern BOOL g_bShowHitSectors;
extern BOOL g_bDebugDumpPhysicsStep;
extern ESingleGameDifficulty g_SingleGameDifficulty;
extern BOOL g_show_wnd_rect;
extern BOOL g_show_wnd_rect2;
extern BOOL g_show_wnd_rect_text;
extern BOOL g_UIFadeEnabled;
extern float g_UIFadeTime;
    //-----------------------------------------------------------
extern float g_fTimeFactor;
extern BOOL g_bCopDeathAnim;
extern int g_bHudAdjustMode;
extern int g_bHudAdjustItemIdx;
extern float g_bHudAdjustDeltaPos;
extern float g_bHudAdjustDeltaRot;

float adj_delta_pos = 0.0005f;
float adj_delta_rot = 0.05f;
//-----------------------------------------------------------

extern BOOL g_enable_memory_debug;

Flags32 g_mt_config = {mtLevelPath | mtDetailPath | mtObjectHandler | mtSoundPlayer | mtAiVision | mtBullets | mtLUA_GC | mtLevelSounds | mtALife};

Flags32 dbg_net_Draw_Flags = {0};

#ifdef DEBUG
BOOL g_bDebugNode = FALSE;
u32 g_dwDebugNodeSource = 0;
u32 g_dwDebugNodeDest = 0;
extern BOOL g_bDrawBulletHit;
#endif
#ifdef DEBUG
extern LPSTR dbg_stalker_death_anim;
extern BOOL b_death_anim_velocity;
#endif
int g_AI_inactive_time = 0;

extern int g_dof_zoom_far;
extern int g_dof_zoom_near;

void get_files_list(xr_vector<shared_str>& files, LPCSTR dir, LPCSTR file_ext)
{
    VERIFY(dir && file_ext);
    files.clear();

    FS_Path* P = FS.get_path(dir);
    P->m_Flags.set(FS_Path::flNeedRescan, TRUE);
    FS.m_Flags.set(CLocatorAPI::flNeedCheck, TRUE);
    FS.rescan_physical_pathes();

    string_path fext;
    xr_strconcat(fext, "*", file_ext);

    FS_FileSet files_set;
    FS.file_list(files_set, dir, FS_ListFiles, fext);
    u32 len_str_ext = xr_strlen(file_ext);

    FS_FileSetIt itb = files_set.begin();
    FS_FileSetIt ite = files_set.end();

    for (; itb != ite; ++itb)
    {
        LPCSTR fn_ext = (*itb).name.c_str();
        VERIFY(xr_strlen(fn_ext) > len_str_ext);
        string_path fn;
        strncpy_s(fn, sizeof(fn), fn_ext, xr_strlen(fn_ext) - len_str_ext);
        files.push_back(fn);
    }
    FS.m_Flags.set(CLocatorAPI::flNeedCheck, FALSE);
}


class CCC_MemStats : public IConsole_Command
{
public:
    CCC_MemStats(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = TRUE; };
    virtual void Execute(LPCSTR args)
    {
        //Memory.mem_compact();

        u32 m_base = 0, c_base = 0, m_lmaps = 0, c_lmaps = 0;

        //	Resource check moved to m_pRender
        if (Device.m_pRender)
            Device.m_pRender->ResourcesGetMemoryUsage(m_base, c_base, m_lmaps, c_lmaps);

        Log("--------------------------------------------------------------------------------");

        SProcessMemInfo memCounters;
        GetProcessMemInfo(memCounters);
        Msg("[%I64dMB] physical memory installed, [%I64dMB] available, [%ld] percent of memory in use", 
            memCounters.TotalPhysicalMemory / (1024 * 1024),
            memCounters.FreePhysicalMemory / (1024 * 1024), 
            memCounters.MemoryLoad);

        Msg("PageFile total: [%I64dMB], free~ [%I64dMB]", 
            memCounters.TotalPageFile / (1024 * 1024), memCounters.FreePageFile / (1024 * 1024));

        //PeakWorkingSetSize
        //
        //The peak working set size, in bytes.
        //
        //WorkingSetSize
        //
        //The current working set size, in bytes.

        Msg("Engine memory usage (Working Set): [%I64dMB], peak: [%I64dMB]",
            memCounters.WorkingSetSize / (1024 * 1024), memCounters.PeakWorkingSetSize / (1024 * 1024));

        //PagefileUsage
        //
        //The Commit Charge value in bytes for this process. Commit Charge is the total amount of memory that the memory manager has committed for a running process.
        //
        //PeakPagefileUsage
        //
        //The peak value in bytes of the Commit Charge during the lifetime of this process.

        Msg("Engine memory usage (Commit Charge): [%I64dMB], peak: [%I64dMB]",
            memCounters.PagefileUsage / (1024 * 1024), memCounters.PeakPagefileUsage / (1024 * 1024));

        Log("--------------------------------------------------------------------------------");

        const size_t _process_heap = mem_usage_impl(nullptr, nullptr);
        const u32 _render = ::Render->memory_usage();
        const u32 _eco_strings = g_pStringContainer->stat_economy();
        const u32 _eco_smem = g_pSharedMemoryContainer->stat_economy();

        Msg("* [ D3D ]: textures count [%d]", (c_base + c_lmaps));
        Msg("* [ D3D ]: textures[%d K]", (m_base + m_lmaps) / 1024);
        Msg("* [x-ray]: process heap[%d K], render[%d K]", _process_heap / 1024, _render / 1024);
        Msg("* [x-ray]: economy: strings[%d K], smem[%d K]", _eco_strings / 1024, _eco_smem);

#ifdef DEBUG
        Msg("* [x-ray]: file mapping: memory[%d K], count[%d]", g_file_mapped_memory / 1024, g_file_mapped_count);
        dump_file_mappings();
#endif // DEBUG
    }
};

// console commands
class CCC_GameDifficulty : public CCC_Token
{
public:
    CCC_GameDifficulty(LPCSTR N) : CCC_Token(N, (u32*)&g_SingleGameDifficulty, difficulty_type_token){};
    virtual void Execute(LPCSTR args)
    {
        if (!Core.Features.test(xrCore::Feature::gd_master_only))
            CCC_Token::Execute(args);

        if (g_pGameLevel && Level().game)
        {
            game_cl_Single* game = smart_cast<game_cl_Single*>(Level().game);
            VERIFY(game);
            game->OnDifficultyChanged();
        }
    }
    virtual void Info(TInfo& I) { strcpy_s(I, "game difficulty"); }
};

static xr_vector<xr_token>* pLanguagesToken{};
static u32 LanguageID{};
const xr_token* GetLanguagesToken() { return &pLanguagesToken->at(LanguageID); }

class CCC_GameLanguage : public CCC_Token
{
    xr_vector<xr_token> LanguagesToken;

public:
    CCC_GameLanguage(LPCSTR N) : CCC_Token(N, &LanguageID, LanguagesToken.data())
    {
        pLanguagesToken = &LanguagesToken;

        const auto curr_lang_id = GetUserDefaultUILanguage();
        char curr_lang_name[4]{};
        const int curr_lang_len = GetLocaleInfoA(curr_lang_id, LOCALE_SISO639LANGNAME2, curr_lang_name, std::size(curr_lang_name));

        const char* str = pSettings->r_string("string_table", "language");
        for (int i{}, count = _GetItemCount(str); i < count;)
        {
            auto& tok = LanguagesToken.emplace_back();
            tok.id = i;
            string64 temp{};
            _GetItem(str, i++, temp);
            tok.name = xr_strdup(temp);

            if (curr_lang_len > 0 && !_stricmp(temp, &curr_lang_name[0]))
            {
                LanguageID = tok.id;
                //инит при первом запуске движка, когда user.ltx нет, т.к. в этом случае Execute не будет вызван
                if (!FS.exist(fsgame::app_data_root, Console->ConfigFile))
                    InitLocalization(tok.name);
            }
        }
        LanguagesToken.emplace_back();
        tokens = LanguagesToken.data();
    };

    void Execute(LPCSTR lang) override
    {
        for (const auto& tok : LanguagesToken)
        {
            if (tok.name)
            {
                if (_stricmp(tok.name, lang) == 0)
                {
                    InitLocalization(tok.name);
                    *value = tok.id;
                    break;
                }
            }
            else
            {
                InvalidSyntax();
                return;
            }
        }

        CStringTable().ReloadLanguage();

        if (g_pGamePersistent && MainMenu() && MainMenu()->IsActive())
        {
            MainMenu()->Activate(FALSE);
            MainMenu()->Activate(TRUE);
        }

        if (!g_pGameLevel)
            return;

        for (auto* gameObj : Level().Objects.get_objects_map())
            if (gameObj)
                if (auto* invItem = smart_cast<CInventoryItem*>(gameObj))
                    invItem->ReloadNames();
    }

    void InitLocalization(const char* lang) const
    {
        string64 buff2;
        sprintf_s(buff2, "languages\\%s\\", lang);
        string_path buff;
        FS.update_path(buff, fsgame::fs_root, buff2);
        namespace stdfs = std::filesystem;
        //ASSERT_FMT(stdfs::exists(buff), "!![%s] Path [%s] dont exists!", __FUNCTION__, buff);
        //ASSERT_FMT(stdfs::is_directory(buff), "!![%s] Path [%s] is not directory!", __FUNCTION__, buff);
        //ASSERT_FMT(!stdfs::is_empty(buff), "!![%s] Path [%s] is empty!", __FUNCTION__, buff);
        if (stdfs::exists(buff) && stdfs::is_directory(buff) && !stdfs::is_empty(buff))
            FS.append_path(fsgame::localization_dir, buff, nullptr, FALSE);
    }
};

#ifdef DEBUG
class CCC_ALifePath : public IConsole_Command
{
public:
    CCC_ALifePath(LPCSTR N) : IConsole_Command(N){};
    virtual void Execute(LPCSTR args)
    {
        if (!ai().get_level_graph())
            Msg("! there is no graph!");
        else
        {
            int id1 = -1, id2 = -1;
            sscanf(args, "%d %d", &id1, &id2);
            if ((-1 != id1) && (-1 != id2))
                if (_max(id1, id2) > (int)ai().game_graph().header().vertex_count() - 1)
                    Msg("! there are only %d vertexes!", ai().game_graph().header().vertex_count());
                else if (_min(id1, id2) < 0)
                    Msg("! invalid vertex number (%d)!", _min(id1, id2));
                else
                {
                    //						Sleep				(1);
                    //						CTimer				timer;
                    //						timer.Start			();
                    //						float				fValue = ai().m_tpAStar->ffFindMinimalPath(id1,id2);
                    //						Msg					("* %7.2f[%d] : %11I64u cycles (%.3f
                    //microseconds)",fValue,ai().m_tpAStar->m_tpaNodes.size(),timer.GetElapsed_ticks(),timer.GetElapsed_ms()*1000.f);
                }
            else
                Msg("! not enough parameters!");
        }
    }
};
#endif // DEBUG

class CCC_ALifeTimeFactor : public IConsole_Command
{
public:
    CCC_ALifeTimeFactor(LPCSTR N) : IConsole_Command(N){};
    virtual void Execute(LPCSTR args)
    {
        float id1 = 0.0f;
        sscanf(args, "%f", &id1);
        if (id1 < EPS_L)
            Msg("Invalid time factor! (%.4f)", id1);
        else
        {
            Level().Server->game->SetGameTimeFactor(id1);
        }
    }
};

class CCC_ALifeSwitchDistance : public IConsole_Command
{
public:
    CCC_ALifeSwitchDistance(LPCSTR N) : IConsole_Command(N){};
    virtual void Execute(LPCSTR args)
    {
        if (ai().get_alife())
        {
            float id1 = 0.0f;
            sscanf(args, "%f", &id1);
            if (id1 < 2.0f)
                Msg("Invalid online distance! (%.4f)", id1);
            else
            {
                NET_Packet P;
                P.w_begin(M_SWITCH_DISTANCE);
                P.w_float(id1);
                Level().Send(P, net_flags(TRUE, TRUE));
            }
        }
        else
            Log("!Not a single player game!");
    }
};

class CCC_ALifeProcessTime : public IConsole_Command
{
public:
    CCC_ALifeProcessTime(LPCSTR N) : IConsole_Command(N){};
    virtual void Execute(LPCSTR args)
    {
        if (ai().get_alife())
        {
            game_sv_Single* tpGame = smart_cast<game_sv_Single*>(Level().Server->game);
            VERIFY(tpGame);
            int id1 = 0;
            sscanf(args, "%d", &id1);
            if (id1 < 1)
                Msg("Invalid process time! (%d)", id1);
            else
                tpGame->alife().set_process_time(id1);
        }
        else
            Log("!Not a single player game!");
    }
};

class CCC_ALifeObjectsPerUpdate : public IConsole_Command
{
public:
    CCC_ALifeObjectsPerUpdate(LPCSTR N) : IConsole_Command(N){};
    virtual void Execute(LPCSTR args)
    {
        if (ai().get_alife())
        {
            game_sv_Single* tpGame = smart_cast<game_sv_Single*>(Level().Server->game);
            VERIFY(tpGame);
            int id1 = 0;
            sscanf(args, "%d", &id1);
            tpGame->alife().objects_per_update(id1);
        }
        else
            Log("!Not a single player game!");
    }
};

class CCC_ALifeSwitchFactor : public IConsole_Command
{
public:
    CCC_ALifeSwitchFactor(LPCSTR N) : IConsole_Command(N){};
    virtual void Execute(LPCSTR args)
    {
        if (ai().get_alife())
        {
            game_sv_Single* tpGame = smart_cast<game_sv_Single*>(Level().Server->game);
            VERIFY(tpGame);
            float id1 = 0;
            sscanf(args, "%f", &id1);
            clamp(id1, .1f, 1.f);
            tpGame->alife().set_switch_factor(id1);
        }
        else
            Log("!Not a single player game!");
    }
};

//#ifndef MASTER_GOLD
class CCC_TimeFactor : public IConsole_Command
{
public:
    CCC_TimeFactor(LPCSTR N) : IConsole_Command(N) { SetCanSave(false); }
    virtual void Execute(LPCSTR args)
    {
        float time_factor = (float)atof(args);
        clamp(time_factor, .001f, 1000.f);
        Device.time_factor(time_factor);
    }
};
//#endif // MASTER_GOLD

//-----------------------------------------------------------------------
class CCC_DemoRecord : public IConsole_Command
{
public:
    CCC_DemoRecord(LPCSTR N) : IConsole_Command(N) {}
    virtual void Execute(LPCSTR args)
    {
        if (!g_pGameLevel)
        { // level not loaded
            Log("Demo Record is disabled when level is not loaded.");
            return;
        }

        Console->Hide();

        if (MainMenu()->IsActive())
            MainMenu()->Activate(false);

        string_path fn_;
        strconcat(sizeof(fn_), fn_, args, ".xrdemo");
        string_path fn;
        FS.update_path(fn, "$game_saves$", fn_);

        g_pGameLevel->Cameras().AddCamEffector(xr_new<CDemoRecord>(fn));
    }
};

class CCC_DemoPlay : public IConsole_Command
{
public:
    CCC_DemoPlay(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = TRUE; };
    virtual void Execute(LPCSTR args)
    {
        if (0 == g_pGameLevel)
        {
            Msg("! There are no level(s) started");
        }
        else
        {
            Console->Hide();
            string_path fn;
            u32 loops = 0;
            LPSTR comma = strchr(const_cast<LPSTR>(args), ',');
            if (comma)
            {
                loops = atoi(comma + 1);
                *comma = 0; //. :)
            }
            strconcat(sizeof(fn), fn, args, ".xrdemo");
            FS.update_path(fn, "$game_saves$", fn);
            g_pGameLevel->Cameras().AddCamEffector(xr_new<CDemoPlay>(fn, 1.0f, loops));
        }
    }
};

bool valid_file_name(LPCSTR file_name)
{
    LPCSTR I = file_name;
    LPCSTR E = file_name + xr_strlen(file_name);
    for (; I != E; ++I)
    {
        if (!strchr("/\\:*?\"<>|", *I))
            continue;

        return (false);
    };

    return (true);
}

#include "UIGameCustom.h"
#include "HUDManager.h"

class CCC_ALifeSave : public IConsole_Command
{
public:
    CCC_ALifeSave(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; };
    virtual void Execute(LPCSTR args)
    {
        if (!g_actor || !Actor()->g_Alive())
        {
            Msg("cannot make saved game because actor is dead :(");
            return;
        }

        string_path S, S1;
        S[0] = 0;
        strncpy_s(S, sizeof(S), args, _MAX_PATH - 1);

#ifdef DEBUG
        CTimer timer;
        timer.Start();
#endif
        if (!xr_strlen(S))
        {
            if (psActorQuickSaveNumberMax == 1)
                xr_strconcat(S, Core.UserName, "_", "quicksave");
            else
            {
                if (psActorQuickSaveNumberCurrent > psActorQuickSaveNumberMax)
                    psActorQuickSaveNumberCurrent = 1;

                xr_sprintf(S, "%s - quicksave %d", Core.UserName, psActorQuickSaveNumberCurrent++);
            }

            NET_Packet net_packet;
            net_packet.w_begin(M_SAVE_GAME);
            net_packet.w_stringZ(S);
            net_packet.w_u8(0);
            Level().Send(net_packet, net_flags(TRUE));
        }
        else
        {
            if (!valid_file_name(S))
            {
                Msg("invalid file name");
                return;
            }

            NET_Packet net_packet;
            net_packet.w_begin(M_SAVE_GAME);
            net_packet.w_stringZ(S);
            net_packet.w_u8(1);
            Level().Send(net_packet, net_flags(TRUE));
        }
#ifdef DEBUG
        Msg("Game save overhead  : %f milliseconds", timer.GetElapsed_sec() * 1000.f);
#endif
        SDrawStaticStruct* _s = HUD().GetUI()->UIGame()->AddCustomStatic("game_saved", true);
        _s->m_endTime = Device.fTimeGlobal + 3.0f; // 3sec
        string_path save_name;
        strconcat(sizeof(save_name), save_name, *CStringTable().translate("st_game_saved"), ": ", S);
        _s->wnd()->SetText(save_name);

        strcat_s(S, ".dds");
        FS.update_path(S1, "$game_saves$", S);

#ifdef DEBUG
        timer.Start();
#endif
        MainMenu()->Screenshot(IRender_interface::SM_FOR_GAMESAVE, S1);

#ifdef DEBUG
        Msg("Screenshot overhead : %f milliseconds", timer.GetElapsed_sec() * 1000.f);
#endif
    }
};

class CCC_ALifeLoadFrom : public IConsole_Command
{
public:
    CCC_ALifeLoadFrom(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; }

    void Execute(LPCSTR args) override
    {
        if (!CSavedGameWrapper::valid_saved_game(args))
        {
            Msg("! Cannot load saved game [%s]: not found or version mismatch or corrupted", args ? args : "nullptr");
            return;
        }

        if (ai().get_alife())
        {
            if (MainMenu()->IsActive())
                MainMenu()->Activate(false);

            Console->Hide();

            ::Sound->set_master_volume(0.f);

            if (Device.Paused())
                Device.Pause(FALSE, TRUE, TRUE, "CCC_ALifeLoadFrom");

            NET_Packet net_packet;
            net_packet.w_begin(M_LOAD_GAME);
            net_packet.w_stringZ(args);
            Level().Send(net_packet, net_flags(TRUE));
        }
        else
        {
            string_path command;
            xr_strconcat(command, "start server(", args, "/single/alife/load)");
            Console->Execute(command);
        }
    }

    virtual void fill_tips(vecTips& tips, u32 mode) { get_files_list(tips, "$game_saves$", SAVE_EXTENSION); }
};

class CCC_LoadLastSave : public IConsole_Command
{
public:
    CCC_LoadLastSave(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; }

    virtual void Execute(LPCSTR args)
    {
        if (args && *args)
        {
            strcpy_s(g_last_saved_game, args);
            return;
        }

        if (!*g_last_saved_game)
        {
            Msg("! cannot load last saved game since it hasn't been specified");
            return;
        }

        string512 command;
        if (ai().get_alife())
        {
            strconcat(sizeof(command), command, "load ", g_last_saved_game);
            Console->Execute(command);
            return;
        }

        strconcat(sizeof(command), command, "start server(", g_last_saved_game, "/single/alife/load)");
        Console->Execute(command);
    }

    virtual void Save(IWriter* F)
    {
        if (!*g_last_saved_game)
            return;

        F->w_printf("%s %s\r\n", cName, g_last_saved_game);
    }
};

class CCC_FloatBlock : public CCC_Float
{
public:
    CCC_FloatBlock(LPCSTR N, float* V, float _min = 0, float _max = 1) : CCC_Float(N, V, _min, _max){};

    virtual void Execute(LPCSTR args) { CCC_Float::Execute(args); }
};

#ifdef DEBUG

class CCC_DrawGameGraphAll : public IConsole_Command
{
public:
    CCC_DrawGameGraphAll(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; }

    virtual void Execute(LPCSTR args)
    {
        if (!ai().get_level_graph())
            return;

        ai().level_graph().setup_current_level(-1);
    }
};

class CCC_DrawGameGraphCurrent : public IConsole_Command
{
public:
    CCC_DrawGameGraphCurrent(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; }

    virtual void Execute(LPCSTR args)
    {
        if (!ai().get_level_graph())
            return;

        ai().level_graph().setup_current_level(ai().level_graph().level_id());
    }
};

class CCC_DrawGameGraphLevel : public IConsole_Command
{
public:
    CCC_DrawGameGraphLevel(LPCSTR N) : IConsole_Command(N) {}

    virtual void Execute(LPCSTR args)
    {
        if (!ai().get_level_graph())
            return;

        string256 S;
        S[0] = 0;
        sscanf(args, "%s", S);

        if (!*S)
        {
            ai().level_graph().setup_current_level(-1);
            return;
        }

        const GameGraph::SLevel* level = ai().game_graph().header().level(S, true);
        if (!level)
        {
            Msg("! There is no level %s in the game graph", S);
            return;
        }

        ai().level_graph().setup_current_level(level->id());
    }
};

class CCC_DumpInfos : public IConsole_Command
{
public:
    CCC_DumpInfos(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; };
    virtual void Execute(LPCSTR args)
    {
        CActor* A = smart_cast<CActor*>(Level().CurrentEntity());
        if (A)
            A->DumpInfo();
    }
    virtual void Info(TInfo& I) { strcpy_s(I, "dumps all infoportions that actor have"); }
};
#include "map_manager.h"
class CCC_DumpMap : public IConsole_Command
{
public:
    CCC_DumpMap(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; };
    virtual void Execute(LPCSTR args) { Level().MapManager().Dump(); }
    virtual void Info(TInfo& I) { strcpy_s(I, "dumps all currentmap locations"); }
};

#include "alife_graph_registry.h"
class CCC_DumpCreatures : public IConsole_Command
{
public:
    CCC_DumpCreatures(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; };
    virtual void Execute(LPCSTR args)
    {
        typedef CSafeMapIterator<ALife::_OBJECT_ID, CSE_ALifeDynamicObject>::_REGISTRY::const_iterator const_iterator;

        const_iterator I = ai().alife().graph().level().objects().begin();
        const_iterator E = ai().alife().graph().level().objects().end();
        for (; I != E; ++I)
        {
            CSE_ALifeCreatureAbstract* obj = smart_cast<CSE_ALifeCreatureAbstract*>(I->second);
            if (obj)
            {
                Msg("\"%s\",", obj->name_replace());
            }
        }
    }
    virtual void Info(TInfo& I) { strcpy_s(I, "dumps all creature names"); }
};

class CCC_DebugFonts : public IConsole_Command
{
public:
    CCC_DebugFonts(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; }
    virtual void Execute(LPCSTR args) { HUD().GetUI()->StartStopMenu(xr_new<CUIDebugFonts>(), true); }
};

class CCC_DebugNode : public IConsole_Command
{
public:
    CCC_DebugNode(LPCSTR N) : IConsole_Command(N){};

    virtual void Execute(LPCSTR args)
    {
        string128 param1, param2;
        _GetItem(args, 0, param1, ' ');
        _GetItem(args, 1, param2, ' ');

        u32 value1;
        u32 value2;

        sscanf(param1, "%u", &value1);
        sscanf(param2, "%u", &value2);

        if ((value1 > 0) && (value2 > 0))
        {
            g_bDebugNode = TRUE;
            g_dwDebugNodeSource = value1;
            g_dwDebugNodeDest = value2;
        }
        else
        {
            g_bDebugNode = FALSE;
        }
    }
};

class CCC_ShowMonsterInfo : public IConsole_Command
{
public:
    CCC_ShowMonsterInfo(LPCSTR N) : IConsole_Command(N){};

    virtual void Execute(LPCSTR args)
    {
        string128 param1, param2;
        _GetItem(args, 0, param1, ' ');
        _GetItem(args, 1, param2, ' ');

        CObject* obj = Level().Objects.FindObjectByName(param1);
        CBaseMonster* monster = smart_cast<CBaseMonster*>(obj);
        if (!monster)
            return;

        u32 value2;

        sscanf(param2, "%u", &value2);
        monster->set_show_debug_info(u8(value2));
    }
};
class CCC_DbgPhTrackObj : public IConsole_Command
{
public:
    CCC_DbgPhTrackObj(LPCSTR N) : IConsole_Command(N){};
    virtual void Execute(LPCSTR args /**/)
    {
        ph_dbg_draw_mask1.set(ph_m1_DbgTrackObject, TRUE);
        PH_DBG_SetTrackObject(args);
        // CObject* O= Level().Objects.FindObjectByName(args);
        // if(O)
        //{
        //	PH_DBG_SetTrackObject(*(O->cName()));
        //	ph_dbg_draw_mask1.set(ph_m1_DbgTrackObject,TRUE);
        // }
    }

    // virtual void	Info	(TInfo& I)
    //{
    //	strcpy_s(I,"restart game fast");
    // }
};
#endif

class CCC_PHIterations : public CCC_Integer
{
public:
    CCC_PHIterations(LPCSTR N) : CCC_Integer(N, &phIterations, 15, 50){};
    virtual void Execute(LPCSTR args)
    {
        CCC_Integer::Execute(args);
        dWorldSetQuickStepNumIterations(NULL, phIterations);
    }
};

class CCC_PHGravity : public IConsole_Command
{
public:
    CCC_PHGravity(LPCSTR N) : IConsole_Command(N){};
    virtual void Execute(LPCSTR args)
    {
        if (!ph_world)
            return;
        ph_world->SetGravity(float(atof(args)));
    }
    virtual void Status(TStatus& S)
    {
        if (ph_world)
            sprintf_s(S, "%3.5f", ph_world->Gravity());
        else
            sprintf_s(S, "%3.5f", default_world_gravity);
        while (xr_strlen(S) && ('0' == S[xr_strlen(S) - 1]))
            S[xr_strlen(S) - 1] = 0;
    }
};

class CCC_PHFps : public IConsole_Command
{
public:
    CCC_PHFps(LPCSTR N) : IConsole_Command(N){};
    virtual void Execute(LPCSTR args)
    {
        float step_count = (float)atof(args);
        clamp(step_count, 50.f, 200.f);
        CPHWorld::SetStep(1.f / step_count);
    }
    virtual void Status(TStatus& S) { sprintf_s(S, "%3.5f", 1.f / fixed_step); }
};

extern void print_help(lua_State* L);

struct CCC_LuaHelp : public IConsole_Command
{
    CCC_LuaHelp(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; };

    virtual void Execute(LPCSTR args) { print_help(ai().script_engine().lua()); }
};

//#ifndef MASTER_GOLD
#include "game_graph.h"
struct CCC_JumpToLevel : public IConsole_Command
{
    CCC_JumpToLevel(LPCSTR N) : IConsole_Command(N){};

    virtual void Execute(LPCSTR args)
    {
        if (!ai().get_alife())
        {
            Msg("! ALife simulator is needed to perform specified command!");
            return;
        }
        string256 level;
        sscanf(args, "%s", level);

        GameGraph::LEVEL_MAP::const_iterator I = ai().game_graph().header().levels().begin();
        GameGraph::LEVEL_MAP::const_iterator E = ai().game_graph().header().levels().end();
        for (; I != E; ++I)
            if (!xr_strcmp((*I).second.name(), level))
            {
                ai().alife().jump_to_level(level);
                return;
            }
        Msg("! There is no level \"%s\" in the game graph!", level);
    }

    virtual void fill_tips(vecTips& tips, u32 mode)
    {
        if (!ai().get_alife())
        {
            Msg("! ALife simulator is needed to perform specified command!");
            return;
        }

        GameGraph::LEVEL_MAP::const_iterator itb = ai().game_graph().header().levels().begin();
        GameGraph::LEVEL_MAP::const_iterator ite = ai().game_graph().header().levels().end();
        for (; itb != ite; ++itb)
        {
            tips.push_back((*itb).second.name());
        }
    }
};

class CCC_Giveinfo : public IConsole_Command
{
public:
    CCC_Giveinfo(LPCSTR N) : IConsole_Command(N) {};
    void Execute(LPCSTR info_id) override
    {
        if (!g_pGameLevel)
            return;

        if (auto* actor = smart_cast<CActor*>(Level().CurrentEntity()))
            actor->OnReceiveInfo(info_id);
        else
            Msg("! [g_info] : Actor not found!");
    }
};

class CCC_Disinfo : public IConsole_Command
{
public:
    CCC_Disinfo(LPCSTR N) : IConsole_Command(N) {};
    void Execute(LPCSTR info_id) override
    {
        if (!g_pGameLevel)
            return;

        if (auto* actor = smart_cast<CActor*>(Level().CurrentEntity()))
            actor->OnDisableInfo(info_id);
        else
            Msg("! [g_dis_info] : Actor not found!");
    }
};

#include "ui/UIOutfitSlot.h"

// outfit_slot_style_3d: подбор анимаций модели актора в слоте костюма (инвентарь открыт): ui_outfit_anim <анимация> [free] - по кругу,
// тело держится в позе начала анимации (free: тело тоже двигается); без аргументов - обычные анимации
class CCC_OutfitAnim : public IConsole_Command
{
public:
    CCC_OutfitAnim(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; }

    void Execute(LPCSTR args) override
    {
        string256 name{}, opt{};
        if (args && args[0])
            sscanf_s(args, "%255s %255s", name, (unsigned)sizeof(name), opt, (unsigned)sizeof(opt));
        CUIOutfitDragDropList::PreviewAnim(name, !xr_strcmp(opt, "free"));
    }

    void fill_tips(vecTips& tips, u32 mode) override { CUIOutfitDragDropList::FillAnimTips(tips); }
};
class CCC_Spawn : public IConsole_Command
{
public:
    CCC_Spawn(LPCSTR N) : IConsole_Command(N) {}

    void Execute(LPCSTR args)
    {
        if (!g_pGameLevel)
            return;

        if (!pSettings->section_exist(args))
        {
            Msg("! Can't find section: %s", args);
            return;
        }

        if (auto tpGame = smart_cast<game_sv_Single*>(Level().Server->game))
            tpGame->alife().spawn_item(args, Actor()->Position(), Actor()->ai_location().level_vertex_id(), Actor()->ai_location().game_vertex_id(), ALife::_OBJECT_ID(-1));
    }

    virtual void fill_tips(vecTips& tips, u32 mode)
    {
        if (!ai().get_alife())
        {
            Msg("! ALife simulator is needed to perform specified command!");
            return;
        }

        for (const auto& it : pSettings->sections())
        {
            auto& section = it.first;

            if (pSettings->line_exist(section, "class"))
            {
                tips.push_back(section);
            }
        }

        std::sort(tips.begin(), tips.end());

        // tips.push_back((*itb).second.name());
    }
};
//#endif // MASTER_GOLD

class CCC_SpawnToInventory : public IConsole_Command
{
public:
    CCC_SpawnToInventory(LPCSTR N) : IConsole_Command(N) {}

    void Execute(LPCSTR args)
    {
        if (!g_pGameLevel)
            return;

        if (!pSettings->section_exist(args))
        {
            Msg("! Can't find section: %s", args);
            return;
        }

        if (auto tpGame = smart_cast<game_sv_Single*>(Level().Server->game))
        {
            NET_Packet packet;
            packet.w_begin(M_SPAWN);
            packet.w_stringZ(args);

            CSE_Abstract* item =
                tpGame->alife().spawn_item(args, Actor()->Position(), Actor()->ai_location().level_vertex_id(), Actor()->ai_location().game_vertex_id(), 0, false);
            item->Spawn_Write(packet, FALSE);
            tpGame->alife().server().FreeID(item->ID, 0);
            F_entity_Destroy(item);

            ClientID clientID;
            clientID.set(0xffff);

            u16 dummy;
            packet.r_begin(dummy);
            VERIFY(dummy == M_SPAWN);
            tpGame->alife().server().Process_spawn(packet, clientID);
        }
    }

    virtual void fill_tips(vecTips& tips, u32 mode)
    {
        if (!ai().get_alife())
        {
            Msg("! ALife simulator is needed to perform specified command!");
            return;
        }

        for (const auto& it : pSettings->sections())
        {
            auto& section = it.first;

            if (pSettings->line_exist(section, "class"))
            {
                tips.push_back(section);
            }
        }

        std::sort(tips.begin(), tips.end());

        // tips.push_back((*itb).second.name());
    }
};

#include "GamePersistent.h"

class CCC_MainMenu : public IConsole_Command
{
public:
    CCC_MainMenu(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; };
    virtual void Execute(LPCSTR args)
    {
        bool bWhatToDo = TRUE;
        if (0 == xr_strlen(args))
        {
            bWhatToDo = !MainMenu()->IsActive();
        };

        if (EQ(args, "on") || EQ(args, "1"))
            bWhatToDo = TRUE;

        if (EQ(args, "off") || EQ(args, "0"))
            bWhatToDo = FALSE;

        MainMenu()->Activate(bWhatToDo);
    }
};

struct CCC_StartTimeSingle : public IConsole_Command
{
    CCC_StartTimeSingle(LPCSTR N) : IConsole_Command(N){};
    virtual void Execute(LPCSTR args)
    {
        u32 year = 1, month = 1, day = 1, hours = 0, mins = 0, secs = 0, milisecs = 0;
        sscanf(args, "%d.%d.%d %d:%d:%d.%d", &year, &month, &day, &hours, &mins, &secs, &milisecs);
        year = _max(year, 1);
        month = _max(month, 1);
        day = _max(day, 1);
        g_qwStartGameTime = generate_time(year, month, day, hours, mins, secs, milisecs);

        if (!g_pGameLevel)
            return;

        if (!Level().Server)
            return;

        if (!Level().Server->game)
            return;

        Level().Server->game->SetGameTimeFactor(g_qwStartGameTime, g_fTimeFactor);
    }

    virtual void Status(TStatus& S)
    {
        u32 year = 1, month = 1, day = 1, hours = 0, mins = 0, secs = 0, milisecs = 0;
        split_time(g_qwStartGameTime, year, month, day, hours, mins, secs, milisecs);
        sprintf_s(S, "%d.%d.%d %d:%d:%d.%d", year, month, day, hours, mins, secs, milisecs);
    }
};

struct CCC_TimeFactorSingle : public CCC_Float
{
    CCC_TimeFactorSingle(LPCSTR N, float* V, float _min = 0.f, float _max = 1.f) : CCC_Float(N, V, _min, _max){};

    virtual void Execute(LPCSTR args)
    {
        CCC_Float::Execute(args);

        if (!g_pGameLevel)
            return;

        if (!Level().Server)
            return;

        if (!Level().Server->game)
            return;

        Level().Server->game->SetGameTimeFactor(g_fTimeFactor);
    }
};

#ifdef DEBUG
class CCC_RadioGroupMask2;
class CCC_RadioMask : public CCC_Mask
{
    CCC_RadioGroupMask2* group;

public:
    CCC_RadioMask(LPCSTR N, Flags32* V, u32 M) : CCC_Mask(N, V, M) { group = NULL; }
    void SetGroup(CCC_RadioGroupMask2* G) { group = G; }
    virtual void Execute(LPCSTR args);

    IC void Set(BOOL V) { value->set(mask, V); }
};

class CCC_RadioGroupMask2
{
    CCC_RadioMask* mask0;
    CCC_RadioMask* mask1;

public:
    CCC_RadioGroupMask2(CCC_RadioMask* m0, CCC_RadioMask* m1)
    {
        mask0 = m0;
        mask1 = m1;
        mask0->SetGroup(this);
        mask1->SetGroup(this);
    }
    void Execute(CCC_RadioMask& m, LPCSTR args)
    {
        BOOL value = m.GetValue();
        if (value)
        {
            mask0->Set(!value);
            mask1->Set(!value);
        }
        m.Set(value);
    }
};

void CCC_RadioMask::Execute(LPCSTR args)
{
    CCC_Mask::Execute(args);
    VERIFY2(group, "CCC_RadioMask: group not set");
    group->Execute(*this, args);
}

#define CMD_RADIOGROUPMASK2(p1, p2, p3, p4, p5, p6) \
    { \
        static CCC_RadioMask x##CCC_RadioMask1(p1, p2, p3); \
        Console->AddCommand(&x##CCC_RadioMask1); \
        static CCC_RadioMask x##CCC_RadioMask2(p4, p5, p6); \
        Console->AddCommand(&x##CCC_RadioMask2); \
        static CCC_RadioGroupMask2 x##CCC_RadioGroupMask2(&x##CCC_RadioMask1, &x##CCC_RadioMask2); \
    }

struct CCC_DbgBullets : public CCC_Integer
{
    CCC_DbgBullets(LPCSTR N, int* V, int _min = 0, int _max = 999) : CCC_Integer(N, V, _min, _max){};

    virtual void Execute(LPCSTR args)
    {
        extern FvectorVec g_hit[];
        g_hit[0].clear();
        g_hit[1].clear();
        g_hit[2].clear();
        CCC_Integer::Execute(args);
    }
};
#endif // DEBUG

#include "attachable_item.h"
#include "attachment_owner.h"
#include "InventoryOwner.h"
#include "Inventory.h"
#include "HUDManager.h"
#include "HUDTarget.h"
class CCC_TuneAttachableItem : public IConsole_Command
{
public:
    CCC_TuneAttachableItem(LPCSTR N) : IConsole_Command(N){};
    void Execute(LPCSTR args) override
    {
        if (!g_pGameLevel) // level not loaded
            return;

        if (CAttachableItem::m_dbgItem)
        {
            CAttachableItem::m_dbgItem = nullptr;
            Msg("~~[%s] switched to off", __FUNCTION__);
            return;
        }

        if (!g_hud)
            return;

        CObject* obj = ((CHUDManager*)g_hud)->GetTarget()->GetObj();
        auto owner = smart_cast<CAttachmentOwner*>(obj);
        if (!owner)
        {
            obj = Level().CurrentViewEntity();
            owner = smart_cast<CAttachmentOwner*>(obj);
        }

        if (!owner)
            return;

        if (auto itm = owner->attachedItem(args))
            CAttachableItem::m_dbgItem = itm;
        else
        {
            auto iowner = smart_cast<CInventoryOwner*>(obj);
            if (iowner)
            {
                auto active_item = iowner->m_inventory->ActiveItem();
                if (active_item && active_item->object().cNameSect() == args)
                    CAttachableItem::m_dbgItem = active_item->cast_attachable_item();
            }
        }

        if (CAttachableItem::m_dbgItem)
            Msg("--[%s] switched to ON for [%s]", __FUNCTION__, args);
        else
            Msg("!![%s] cannot find attached item [%s]", __FUNCTION__, args);
    }

    void Info(TInfo& I) override { sprintf_s(I, "allows to change bind rotation and position offsets for attached item, <section_name> given as arguments"); }
};

class CCC_TuneAttachableItemInSlot : public IConsole_Command
{
public:
    CCC_TuneAttachableItemInSlot(LPCSTR N) : IConsole_Command(N){};
    void Execute(LPCSTR args) override
    {
        if (!g_pGameLevel) // level not loaded
            return;

        if (CAttachableItem::m_dbgItem)
        {
            CAttachableItem::m_dbgItem = nullptr;
            Msg("~~[%s] switched to off", __FUNCTION__);
            return;
        }

        if (!g_hud)
            return;

        CObject* obj = ((CHUDManager*)g_hud)->GetTarget()->GetObj();
        auto owner = smart_cast<CAttachmentOwner*>(obj);
        if (!owner)
        {
            obj = Level().CurrentViewEntity();
            owner = smart_cast<CAttachmentOwner*>(obj);
        }

        if (!owner)
            return;

        auto iowner = smart_cast<CInventoryOwner*>(obj);
        if (iowner)
        {
            u32 slot = u32(std::stoi(args));
            if (slot < SLOTS_TOTAL)
            {
                auto active_item = iowner->m_inventory->ItemFromSlot(slot);
                if (active_item)
                    CAttachableItem::m_dbgItem = active_item->cast_attachable_item();
            }
        }

        if (CAttachableItem::m_dbgItem)
            Msg("--[%s] switched to ON for item in slot [%s]", __FUNCTION__, args);
        else
            Msg("!![%s] cannot find attached item in slot [%s]", __FUNCTION__, args);
    }

    void Info(TInfo& I) override { sprintf_s(I, "allows to change bind rotation and position offsets for attached item, <section_name> given as arguments"); }
};

#ifdef DEBUG
class CCC_Crash : public IConsole_Command
{
public:
    CCC_Crash(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; };
    virtual void Execute(LPCSTR /**args/**/)
    {
        VERIFY3(false, "This is a test crash", "Do not post it as a bug");
        int* pointer = 0;
        *pointer = 0;
    }
};

class CCC_DumpModelBones : public IConsole_Command
{
public:
    CCC_DumpModelBones(LPCSTR N) : IConsole_Command(N) {}

    virtual void Execute(LPCSTR arguments)
    {
        if (!arguments || !*arguments)
        {
            Msg("! no arguments passed");
            return;
        }

        string_path name;
        string_path fn;

        if (0 == strext(arguments))
            strconcat(sizeof(name), name, arguments, ".ogf");
        else
            strcpy_s(name, sizeof(name), arguments);

        if (!FS.exist(arguments) && !FS.exist(fn, "$level$", name) && !FS.exist(fn, "$game_meshes$", name))
        {
            Msg("! Cannot find visual \"%s\"", arguments);
            return;
        }

        IRenderVisual* visual = Render->model_Create(arguments);
        IKinematics* kinematics = smart_cast<IKinematics*>(visual);
        if (!kinematics)
        {
            Render->model_Delete(visual);
            Msg("! Invalid visual type \"%s\" (not a IKinematics)", arguments);
            return;
        }

        Msg("bones for model \"%s\"", arguments);
        for (u16 i = 0, n = kinematics->LL_BoneCount(); i < n; ++i)
            Msg("%s", *kinematics->LL_GetData(i).name);

        Render->model_Delete(visual);
    }
};

extern void show_animation_stats();

class CCC_ShowAnimationStats : public IConsole_Command
{
public:
    CCC_ShowAnimationStats(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; };
    virtual void Execute(LPCSTR) { show_animation_stats(); }
};

#endif // DEBUG

class CCC_DumpObjects : public IConsole_Command
{
public:
    CCC_DumpObjects(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; };
    virtual void Execute(LPCSTR) { Level().Objects.dump_all_objects(); }
};


// Change weather immediately
class CCC_SetWeather : public IConsole_Command
{
public:
    CCC_SetWeather(LPCSTR N) : IConsole_Command(N) {}

    void Execute(LPCSTR args) override
    {
        if (!strlen(args))
            return;
        if (!g_pGameLevel)
            return;
        if (!g_pGamePersistent)
            return;

        g_pGamePersistent->Environment().SetWeather(args, true);
    }

    void fill_tips(vecTips& tips, u32 mode) override
    {
        if (!g_pGameLevel)
            return;
        if (!g_pGamePersistent)
            return;

        for (auto& [name, cycle] : g_pGamePersistent->Environment().WeatherCycles)
            tips.push_back(name);
    }
};

#ifdef USE_MEMORY_VALIDATOR

class CCC_DbgMemoryDump : public IConsole_Command
{
public:
    CCC_DbgMemoryDump(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = TRUE; }

    virtual void Execute(LPCSTR args)
    {
        float thresholdInKb = 1.f;

        if (strlen(args) > 0)
        {
            thresholdInKb = atof(args);
        }

        PointerRegistryDump(thresholdInKb);
    }
};

class CCC_DbgMemoryClear : public IConsole_Command
{
public:
    CCC_DbgMemoryClear(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = TRUE; }

    virtual void Execute(LPCSTR args) { PointerRegistryClear(); }
};

class CCC_DbgMemoryInfo : public IConsole_Command
{
public:
    CCC_DbgMemoryInfo(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = TRUE; }

    virtual void Execute(LPCSTR args) { PointerRegistryInfo(); }
};

#endif

class CCC_UI_Reload : public IConsole_Command
{
public:
    CCC_UI_Reload(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = TRUE; };
    virtual void Execute(LPCSTR args)
    {
        if (g_pGamePersistent && g_pGameLevel && Level().game)
            HUD().OnScreenRatioChanged();
    }
};

void CCC_RegisterCommands()
{
    CMD1(CCC_MemStats, "stat_memory");
    CMD1(CCC_UI_Reload, "ui_reload");

    // game
    //CMD3(CCC_Mask, "g_always_run", &psActorFlags, AF_ALWAYSRUN);
    CMD1(CCC_GameDifficulty, "g_game_difficulty");
    CMD1(CCC_GameLanguage, "g_language");

    CMD3(CCC_Mask, "g_dof_zoom", &psActorFlags, AF_DOF_ZOOM);
    CMD3(CCC_Mask, "g_dof_reload", &psActorFlags, AF_DOF_RELOAD);

    CMD3(CCC_Mask, "wpn_aim_toggle", &psActorFlags, AF_WPN_AIM_TOGGLE);

    // alife
#ifdef DEBUG
    CMD1(CCC_ALifePath, "al_path"); // build path
#endif // DEBUG

    CMD4(CCC_Integer, "quick_save_count", &psActorQuickSaveNumberMax, 1, 10);
    CMD1(CCC_ALifeSave, "save"); // save game
    CMD1(CCC_ALifeLoadFrom, "load"); // load game from ...
    CMD1(CCC_LoadLastSave, "load_last_save"); // load last saved game from ...

#ifndef MASTER_GOLD
    CMD1(CCC_ALifeTimeFactor, "al_time_factor"); // set time factor
    CMD1(CCC_ALifeSwitchDistance, "al_switch_distance"); // set switch distance
    CMD1(CCC_ALifeProcessTime, "al_process_time"); // set process time
    CMD1(CCC_ALifeObjectsPerUpdate, "al_objects_per_update"); // set process time
    CMD1(CCC_ALifeSwitchFactor, "al_switch_factor"); // set switch factor
#endif // MASTER_GOLD

    CMD3(CCC_Mask, "hud_info", &psHUD_Flags, HUD_INFO);
    CMD3(CCC_Mask, "hud_draw", &psHUD_Flags, HUD_DRAW);
    CMD3(CCC_Mask, "hud_crosshair_build", &psHUD_Flags, HUD_CROSSHAIR_BUILD); // билдокурсор

    if (IS_OGSR_GA)
        psHUD_Flags.set(HUD_CROSSHAIR_HARD, TRUE);
    else
        CMD3(CCC_Mask, "hud_crosshair_hard", &psHUD_Flags, HUD_CROSSHAIR_HARD);

    CMD3(CCC_Mask, "hud_crosshair", &psHUD_Flags, HUD_CROSSHAIR);
    CMD3(CCC_Mask, "hud_crosshair_dist", &psHUD_Flags, HUD_CROSSHAIR_DIST);
    CMD3(CCC_Mask, "hud_info_overhead", &psHUD_Flags, HUD_INFO_OVERHEAD);

    if (IS_OGSR_GA)
        psHUD_FOV_def = 0.65f;
    CMD4(CCC_Float, "hud_fov", &psHUD_FOV_def, 0.1f, 1.0f);

    CMD4(CCC_Float, "fov", &g_fov, 5.0f, 140.0f);

    // Demo
    CMD1(CCC_DemoPlay, "demo_play");
    CMD1(CCC_DemoRecord, "demo_record");

#ifndef MASTER_GOLD
    // ai
    CMD3(CCC_Mask, "mt_ai_vision", &g_mt_config, mtAiVision);
    CMD3(CCC_Mask, "mt_level_path", &g_mt_config, mtLevelPath);
    CMD3(CCC_Mask, "mt_detail_path", &g_mt_config, mtDetailPath);
    CMD3(CCC_Mask, "mt_object_handler", &g_mt_config, mtObjectHandler);
    CMD3(CCC_Mask, "mt_sound_player", &g_mt_config, mtSoundPlayer);
    CMD3(CCC_Mask, "mt_bullets", &g_mt_config, mtBullets);
    CMD3(CCC_Mask, "mt_level_sounds", &g_mt_config, mtLevelSounds);
    CMD3(CCC_Mask, "mt_alife", &g_mt_config, mtALife);
#endif // MASTER_GOLD

#ifdef DEBUG
    CMD3(CCC_Mask, "ai_debug", &psAI_Flags, aiDebug);
    CMD3(CCC_Mask, "ai_dbg_brain", &psAI_Flags, aiBrain);
    CMD3(CCC_Mask, "ai_dbg_motion", &psAI_Flags, aiMotion);
    CMD3(CCC_Mask, "ai_dbg_frustum", &psAI_Flags, aiFrustum);
    CMD3(CCC_Mask, "ai_dbg_funcs", &psAI_Flags, aiFuncs);
    CMD3(CCC_Mask, "ai_dbg_alife", &psAI_Flags, aiALife);
    CMD3(CCC_Mask, "ai_dbg_lua", &psAI_Flags, aiLua);
    CMD3(CCC_Mask, "ai_dbg_goap", &psAI_Flags, aiGOAP);
    CMD3(CCC_Mask, "ai_dbg_goap_script", &psAI_Flags, aiGOAPScript);
    CMD3(CCC_Mask, "ai_dbg_goap_object", &psAI_Flags, aiGOAPObject);
    CMD3(CCC_Mask, "ai_dbg_cover", &psAI_Flags, aiCover);
    CMD3(CCC_Mask, "ai_dbg_anim", &psAI_Flags, aiAnimation);
    CMD3(CCC_Mask, "ai_dbg_vision", &psAI_Flags, aiVision);
    CMD3(CCC_Mask, "ai_dbg_monster", &psAI_Flags, aiMonsterDebug);
    CMD3(CCC_Mask, "ai_dbg_stalker", &psAI_Flags, aiStalker);
    CMD3(CCC_Mask, "ai_stats", &psAI_Flags, aiStats);
    CMD3(CCC_Mask, "ai_dbg_destroy", &psAI_Flags, aiDestroy);
    CMD3(CCC_Mask, "ai_dbg_serialize", &psAI_Flags, aiSerialize);
    CMD3(CCC_Mask, "ai_dbg_dialogs", &psAI_Flags, aiDialogs);
    CMD3(CCC_Mask, "ai_dbg_infoportion", &psAI_Flags, aiInfoPortion);

    CMD3(CCC_Mask, "ai_draw_game_graph", &psAI_Flags, aiDrawGameGraph);
    CMD3(CCC_Mask, "ai_draw_game_graph_stalkers", &psAI_Flags, aiDrawGameGraphStalkers);
    CMD3(CCC_Mask, "ai_draw_game_graph_objects", &psAI_Flags, aiDrawGameGraphObjects);

    CMD3(CCC_Mask, "ai_nil_object_access", &psAI_Flags, aiNilObjectAccess);

    CMD3(CCC_Mask, "ai_draw_visibility_rays", &psAI_Flags, aiDrawVisibilityRays);
    CMD3(CCC_Mask, "ai_animation_stats", &psAI_Flags, aiAnimationStats);

    CMD1(CCC_DumpModelBones, "debug_dump_model_bones");

    CMD1(CCC_DrawGameGraphAll, "ai_draw_game_graph_all");
    CMD1(CCC_DrawGameGraphCurrent, "ai_draw_game_graph_current_level");
    CMD1(CCC_DrawGameGraphLevel, "ai_draw_game_graph_level");

    CMD4(CCC_Integer, "ai_dbg_inactive_time", &g_AI_inactive_time, 0, 1000000);

    CMD1(CCC_DebugNode, "ai_dbg_node");

    CMD1(CCC_ShowMonsterInfo, "ai_monster_info");
    CMD1(CCC_DebugFonts, "debug_fonts");
#endif
    CMD1(CCC_TuneAttachableItem, "dbg_adjust_attachable_item");
    CMD1(CCC_TuneAttachableItemInSlot, "dbg_adjust_attachable_item_in_slot");
    // adjust mode support
    CMD4(CCC_Integer, "hud_adjust_mode", &g_bHudAdjustMode, 0, 11);
    CMD4(CCC_Float, "hud_adjust_delta_value", &g_bHudAdjustDeltaPos, 0.00005f, 1.f);
    CMD4(CCC_Float, "hud_adjust_delta_rot", &g_bHudAdjustDeltaRot, 0.00005f, 10.f);

    CMD4(CCC_Float, "adjust_delta_pos", &adj_delta_pos, -10.f, 10.f);
    CMD4(CCC_Float, "adjust_delta_rot", &adj_delta_rot, -10.f, 10.f);

#ifdef DEBUG
    CMD1(CCC_ShowAnimationStats, "ai_show_animation_stats");
#endif // DEBUG

#ifndef MASTER_GOLD
    CMD3(CCC_Mask, "ai_ignore_actor", &psAI_Flags, aiIgnoreActor);
#endif // MASTER_GOLD

    // Physics
    CMD1(CCC_PHFps, "ph_frequency");
    CMD1(CCC_PHIterations, "ph_iterations");

    CMD1(CCC_PHGravity, "ph_gravity");
    CMD4(CCC_FloatBlock, "ph_timefactor", &phTimefactor, 0.0001f, 1000.f);

#ifdef DEBUG
    CMD4(CCC_FloatBlock, "ph_break_common_factor", &phBreakCommonFactor, 0.f, 1000000000.f);
    CMD4(CCC_FloatBlock, "ph_rigid_break_weapon_factor", &phRigidBreakWeaponFactor, 0.f, 1000000000.f);
    CMD4(CCC_Integer, "ph_tri_clear_disable_count", &ph_tri_clear_disable_count, 0, 255);
    CMD4(CCC_FloatBlock, "ph_tri_query_ex_aabb_rate", &ph_tri_query_ex_aabb_rate, 1.01f, 3.f);
#endif // DEBUG

    //#ifndef MASTER_GOLD
    CMD1(CCC_JumpToLevel, "jump_to_level");
    CMD1(CCC_Giveinfo, "give_info_portion");
    CMD1(CCC_Disinfo, "disable_info_portion");
    CMD1(CCC_Spawn, "g_spawn");
    CMD1(CCC_SpawnToInventory, "g_spawn_to_inventory");
    CMD1(CCC_OutfitAnim, "ui_outfit_anim");
    CMD3(CCC_Mask, "g_god", &psActorFlags, AF_GODMODE);
    CMD3(CCC_Mask, "g_unlimitedammo", &psActorFlags, AF_UNLIMITEDAMMO);
    CMD3(CCC_Mask, "g_ammunition_on_belt", &psActorFlags, AF_AMMO_ON_BELT);

    CMD3(CCC_Mask, "g_3d_scopes", &psActorFlags, AF_3D_SCOPES);

    CMD3(CCC_Mask, "g_crosshair_dbg", &psActorFlags, AF_CROSSHAIR_DBG);
    CMD3(CCC_Mask, "g_camera_collision", &psActorFlags, AF_CAM_COLLISION);
    CMD3(CCC_Mask, "g_camera_collision_cop_mode", &psActorFlags, AF_CAM_COLLISION_COP);

    CMD3(CCC_Mask, "g_mouse_wheel_switch_slot", &psActorFlags, AF_MOUSE_WHEEL_SWITCH_SLOTS);

    CMD3(CCC_Mask, "g_3d_pda", &psActorFlags, AF_3D_PDA);

    CMD3(CCC_Mask, "g_first_person_death", &psActorFlags, AF_FIRST_PERSON_DEATH);

    CMD1(CCC_TimeFactor, "time_factor")
    CMD1(CCC_SetWeather, "set_weather");
    //#endif // MASTER_GOLD

    CMD3(CCC_Mask, "g_music_tracks", &psActorFlags, AF_MUSIC_TRACKS);

    CMD1(CCC_LuaHelp, "lua_help");

    CMD3(CCC_Mask, "g_zones_dbg", &psActorFlags, AF_ZONES_DBG);
    CMD3(CCC_Mask, "g_vertex_dbg", &psActorFlags, AF_VERTEX_DBG);
    CMD3(CCC_Mask, "keypress_on_start", &psActorFlags, AF_KEYPRESS_ON_START);
    CMD3(CCC_Mask, "g_effects_on_demorecord", &psActorFlags, AF_EFFECTS_ON_DEMORECORD);
    CMD3(CCC_Mask, "g_lock_reload", &psActorFlags, AF_LOCK_RELOAD);
    CMD3(CCC_Mask, "g_weapon_bobbing", &psActorFlags, AF_WEAPON_BOBBING);

    CMD4(CCC_Integer, "g_cop_death_anim", &g_bCopDeathAnim, 0, 1);

#ifdef DEBUG
    CMD3(CCC_Mask, "dbg_draw_actor_alive", &dbg_net_Draw_Flags, (1 << 0));
    CMD3(CCC_Mask, "dbg_draw_actor_dead", &dbg_net_Draw_Flags, (1 << 1));
    CMD3(CCC_Mask, "dbg_draw_invitem", &dbg_net_Draw_Flags, (1 << 4));
    CMD3(CCC_Mask, "dbg_draw_actor_phys", &dbg_net_Draw_Flags, (1 << 5));
    CMD3(CCC_Mask, "dbg_draw_customdetector", &dbg_net_Draw_Flags, (1 << 6));
    CMD3(CCC_Mask, "dbg_destroy", &dbg_net_Draw_Flags, (1 << 7));
    CMD3(CCC_Mask, "dbg_draw_autopickupbox", &dbg_net_Draw_Flags, (1 << 8));
    CMD3(CCC_Mask, "dbg_draw_climbable", &dbg_net_Draw_Flags, (1 << 10));

    CMD3(CCC_Mask, "dbg_draw_ph_contacts", &ph_dbg_draw_mask, phDbgDrawContacts);
    CMD3(CCC_Mask, "dbg_draw_ph_enabled_aabbs", &ph_dbg_draw_mask, phDbgDrawEnabledAABBS);
    CMD3(CCC_Mask, "dbg_draw_ph_intersected_tries", &ph_dbg_draw_mask, phDBgDrawIntersectedTries);
    CMD3(CCC_Mask, "dbg_draw_ph_saved_tries", &ph_dbg_draw_mask, phDbgDrawSavedTries);
    CMD3(CCC_Mask, "dbg_draw_ph_tri_trace", &ph_dbg_draw_mask, phDbgDrawTriTrace);
    CMD3(CCC_Mask, "dbg_draw_ph_positive_tries", &ph_dbg_draw_mask, phDBgDrawPositiveTries);
    CMD3(CCC_Mask, "dbg_draw_ph_negative_tries", &ph_dbg_draw_mask, phDBgDrawNegativeTries);
    CMD3(CCC_Mask, "dbg_draw_ph_tri_test_aabb", &ph_dbg_draw_mask, phDbgDrawTriTestAABB);
    CMD3(CCC_Mask, "dbg_draw_ph_tries_changes_sign", &ph_dbg_draw_mask, phDBgDrawTriesChangesSign);
    CMD3(CCC_Mask, "dbg_draw_ph_tri_point", &ph_dbg_draw_mask, phDbgDrawTriPoint);
    CMD3(CCC_Mask, "dbg_draw_ph_explosion_position", &ph_dbg_draw_mask, phDbgDrawExplosionPos);
    CMD3(CCC_Mask, "dbg_draw_ph_statistics", &ph_dbg_draw_mask, phDbgDrawObjectStatistics);
    CMD3(CCC_Mask, "dbg_draw_ph_mass_centres", &ph_dbg_draw_mask, phDbgDrawMassCenters);
    CMD3(CCC_Mask, "dbg_draw_ph_death_boxes", &ph_dbg_draw_mask, phDbgDrawDeathActivationBox);
    CMD3(CCC_Mask, "dbg_draw_ph_hit_app_pos", &ph_dbg_draw_mask, phHitApplicationPoints);
    CMD3(CCC_Mask, "dbg_draw_ph_cashed_tries_stats", &ph_dbg_draw_mask, phDbgDrawCashedTriesStat);
    CMD3(CCC_Mask, "dbg_draw_ph_car_dynamics", &ph_dbg_draw_mask, phDbgDrawCarDynamics);
    CMD3(CCC_Mask, "dbg_draw_ph_car_plots", &ph_dbg_draw_mask, phDbgDrawCarPlots);
    CMD3(CCC_Mask, "dbg_ph_ladder", &ph_dbg_draw_mask, phDbgLadder);
    CMD3(CCC_Mask, "dbg_draw_ph_explosions", &ph_dbg_draw_mask, phDbgDrawExplosions);
    CMD3(CCC_Mask, "dbg_draw_car_plots_all_trans", &ph_dbg_draw_mask, phDbgDrawCarAllTrnsm);
    CMD3(CCC_Mask, "dbg_draw_ph_zbuffer_disable", &ph_dbg_draw_mask, phDbgDrawZDisable);
    CMD3(CCC_Mask, "dbg_ph_obj_collision_damage", &ph_dbg_draw_mask, phDbgDispObjCollisionDammage);
    CMD_RADIOGROUPMASK2("dbg_ph_ai_always_phmove", &ph_dbg_draw_mask, phDbgAlwaysUseAiPhMove, "dbg_ph_ai_never_phmove", &ph_dbg_draw_mask, phDbgNeverUseAiPhMove);
    CMD3(CCC_Mask, "dbg_ph_ik", &ph_dbg_draw_mask, phDbgIK);
    CMD3(CCC_Mask, "dbg_ph_ik_off", &ph_dbg_draw_mask1, phDbgIKOff);
    CMD3(CCC_Mask, "dbg_draw_ph_ik_goal", &ph_dbg_draw_mask, phDbgDrawIKGoal);
    CMD3(CCC_Mask, "dbg_ph_ik_limits", &ph_dbg_draw_mask, phDbgIKLimits);
    CMD3(CCC_Mask, "dbg_ph_character_control", &ph_dbg_draw_mask, phDbgCharacterControl);
    CMD3(CCC_Mask, "dbg_draw_ph_ray_motions", &ph_dbg_draw_mask, phDbgDrawRayMotions);
    CMD4(CCC_Float, "dbg_ph_vel_collid_damage_to_display", &dbg_vel_collid_damage_to_display, 0.f, 1000.f);
    CMD4(CCC_DbgBullets, "dbg_draw_bullet_hit", &g_bDrawBulletHit, 0, 1);
    CMD1(CCC_DbgPhTrackObj, "dbg_track_obj");
    CMD3(CCC_Mask, "dbg_ph_actor_restriction", &ph_dbg_draw_mask1, ph_m1_DbgActorRestriction);
    CMD3(CCC_Mask, "dbg_draw_ph_hit_anims", &ph_dbg_draw_mask1, phDbgHitAnims);
    CMD3(CCC_Mask, "dbg_draw_ph_ik_limits", &ph_dbg_draw_mask1, phDbgDrawIKLimits);
#endif

    CMD3(CCC_Mask, "dbg_draw_skeleton", &dbg_net_Draw_Flags, (1 << 11));

    CMD4(CCC_Integer, "dbg_string_table_error_msg", &CStringTable::WriteErrorsToLog, 0, 1);

#ifdef DEBUG
    CMD1(CCC_DumpInfos, "dump_infos");
    CMD1(CCC_DumpMap, "dump_map");
    CMD1(CCC_DumpCreatures, "dump_creatures");
#endif

    CMD3(CCC_Mask, "cl_dynamiccrosshair", &psHUD_Flags, HUD_CROSSHAIR_DYNAMIC);
    CMD1(CCC_MainMenu, "main_menu");

#ifndef MASTER_GOLD
    CMD1(CCC_StartTimeSingle, "start_time_single");
    CMD4(CCC_TimeFactorSingle, "time_factor_single", &g_fTimeFactor, 0.f, flt_max);
#endif // MASTER_GOLD

    CMD3(CCC_Mask, "ai_use_torch_dynamic_lights", &psActorFlags, AF_AI_VOLUMETRIC_LIGHTS);

#ifndef MASTER_GOLD
    CMD4(CCC_Vector3, "psp_cam_offset", &CCameraLook2::m_cam_offset, Fvector().set(-1000, -1000, -1000), Fvector().set(1000, 1000, 1000));
#endif // MASTER_GOLD

#ifdef DEBUG
    CMD1(CCC_DumpObjects, "dump_all_objects");
    CMD3(CCC_String, "stalker_death_anim", dbg_stalker_death_anim, 32);
    CMD4(CCC_Integer, "death_anim_velocity", &b_death_anim_velocity, FALSE, TRUE);
    CMD1(CCC_Crash, "crash");
    CMD4(CCC_Integer, "dbg_show_ani_info", &g_ShowAnimationInfo, 0, 1);
    CMD4(CCC_Integer, "dbg_dump_physics_step", &g_bDebugDumpPhysicsStep, 0, 1);
#endif

    CMD4(CCC_Integer, "show_wnd_rect", &g_show_wnd_rect, 0, 1);
    CMD4(CCC_Integer, "show_wnd_rect_all", &g_show_wnd_rect2, 0, 1);
    CMD4(CCC_Integer, "show_wnd_rect_names", &g_show_wnd_rect_text, 0, 1);
    CMD4(CCC_Integer, "ui_fade_enabled", &g_UIFadeEnabled, 0, 1);
    CMD4(CCC_Float, "ui_fade_time", &g_UIFadeTime, 0.1f, 1.f);

    *g_last_saved_game = 0;

    CMD4(CCC_Float, "g_cam_height_speed", &cam_HeightInterpolationSpeed, 4.0f, 16.0f);
    CMD4(CCC_Float, "g_cam_lookout_speed", &cam_LookoutSpeed, 1.0f, 4.0f);

    CMD3(CCC_Mask, "g_actor_shadow", &psActorFlags, AF_ACTOR_SHADOW);

    CMD3(CCC_Mask, "g_throw_dbg", &psActorFlags, AF_THROW_DEBUG);

#ifdef USE_MEMORY_VALIDATOR
    CMD4(CCC_Integer, "g_enable_memory_debug", &g_enable_memory_debug, 0, 1);
    CMD1(CCC_DbgMemoryDump, "dbg_memory_dump");
    CMD1(CCC_DbgMemoryInfo, "dbg_memory_info");
    CMD1(CCC_DbgMemoryClear, "dbg_memory_clear");
    if (!g_enable_memory_debug)
        PointerRegistryClear();
#endif

    extern BOOL bSenvironmentXrExport;
    CMD4(CCC_Integer, "senvironment_xr_export", &bSenvironmentXrExport, FALSE, TRUE);

    // 3D models in UI (ui/UIModel.h) and 3D item icons in inventory cells (CUICellItem::Update3DIcon; also [ui3d_cell_icons] enabled)
    CMD2(CCC_Bool, "g_3d_static_debug", &m_b3dStaticDebug);
    CMD4(CCC_Integer, "ui3d_static_per_frame", &g_ui3d_static_per_frame, 1, 256);
    CMD3(CCC_Token, "ui3d_projection", &g_ui3d_projection, ui3d_projection_token);
    CMD2(CCC_Bool, "ui3d_tile_cache", &g_ui3d_tile_cache);
    //CMD2(CCC_Bool, "ui3d_cell_icons", &g_ui3d_cell_icons);
    CMD4(CCC_Float, "ui3d_cell_icons_scale", &g_ui3d_cell_icons_scale, 0.25f, 4.f);
}
