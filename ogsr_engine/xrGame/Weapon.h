#pragma once

#include "../xrPhysics/PhysicsShell.h"
#include "WeaponAmmo.h"
#include "PHShellCreator.h"

#include "ShootingObject.h"
#include "hud_item_object.h"
#include "Actor_Flags.h"
#include "../Include/xrRender/KinematicsAnimated.h"
#include "firedeps.h"
#include "game_cl_single.h"
#include "first_bullet_controller.h"
#include "..\Include/xrRender/Kinematics.h"

#include "CameraRecoil.h"

class CEntity;
class ENGINE_API CMotionDef;
class CSE_ALifeItemWeapon;
class CSE_ALifeItemWeaponAmmo;
class CWeaponMagazined;
class CParticlesObject;
class CUIWindow;
class CBinocularsVision;
class CNightVisionEffector;

using BlockedByAddonsSet = string_unordered_set<shared_str>;

struct AttachableParams
{
    int x{};
    int y{};
    BlockedByAddonsSet blocked_by_addons;
};

class CWeapon : public CHudItemObject, public CShootingObject
{
private:
    typedef CHudItemObject inherited;

public:
    CWeapon();
    virtual ~CWeapon();

    // Generic
    virtual void Load(LPCSTR section);

    virtual BOOL net_Spawn(CSE_Abstract* DC);
    virtual void net_Destroy();
    virtual void net_Export(NET_Packet& P);
    virtual void net_Import(NET_Packet& P);

    virtual CWeapon* cast_weapon() { return this; }
    virtual CWeaponMagazined* cast_weapon_magazined() { return 0; }

    // serialization
    virtual void save(NET_Packet& output_packet);
    virtual void load(IReader& input_packet);
    virtual BOOL net_SaveRelevant() { return inherited::net_SaveRelevant(); }

    virtual void UpdateCL();
    virtual void shedule_Update(u32 dt);

    virtual void renderable_Render(u32 context_id, IRenderable* root) override;
    virtual void render_hud_mode(u32 context_id, IRenderable* root) override;
    virtual bool need_renderable();

    virtual void render_item_ui();
    virtual bool render_item_ui_query();

    virtual void OnH_B_Chield();
    virtual void OnH_A_Chield();
    virtual void OnH_B_Independent(bool just_before_destroy);
    virtual void OnH_A_Independent();
    virtual void OnEvent(NET_Packet& P, u16 type); // {inherited::OnEvent(P,type);}

    virtual void Hit(SHit* pHDS);

    virtual void reinit();
    virtual void reload(LPCSTR section);
    virtual void create_physic_shell();
    virtual void activate_physic_shell();
    virtual void setup_physic_shell();

    virtual void SwitchState(u32 S);

    virtual void OnActiveItem();
    virtual void OnHiddenItem();
    virtual void SendHiddenItem(); // same as OnHiddenItem but for client... (sends message to a server)...

public:
    virtual bool can_kill() const;
    virtual CInventoryItem* can_kill(CInventory* inventory) const;
    virtual const CInventoryItem* can_kill(const xr_vector<const CGameObject*>& items) const;
    virtual bool ready_to_kill() const;
    virtual bool NeedToDestroyObject() const;
    virtual ALife::_TIME_ID TimePassedAfterIndependant() const;

protected:
    // время удаления оружия
    ALife::_TIME_ID m_dwWeaponRemoveTime;
    ALife::_TIME_ID m_dwWeaponIndependencyTime;

    virtual bool IsHudModeNow() override;
    void LoadScope(const shared_str& section);

public:
    void signal_HideComplete();
    virtual bool Action(u16 cmd, u32 flags);

    enum EWeaponStates
    {
        eFire = eLastBaseState + 1,
        eFire2,
        eReload,
        eMisfire,
        eMagEmpty,
        eSwitch,
        eFireMode,
    };
    enum EWeaponSubStates
    {
        eSubstateReloadBegin = 0,
        eSubstateReloadInProcess,
        eSubstateReloadEnd,
    };
    enum
    {
        undefined_ammo_type = u8(-1)
    };

    IC BOOL IsValid() const { return iAmmoElapsed; }
    // Does weapon need's update?
    BOOL IsUpdating();

    BOOL IsMisfire() const;
    BOOL CheckForMisfire();

    BOOL AutoSpawnAmmo() const { return m_bAutoSpawnAmmo; };
    bool IsTriStateReload() const { return m_bTriStateReload; }
    EWeaponSubStates GetReloadState() const { return (EWeaponSubStates)m_sub_state; }

protected:
    bool m_bTriStateReload;
    u8 m_sub_state;
    // a misfire happens, you'll need to rearm weapon
    bool bMisfire;

    BOOL m_bAutoSpawnAmmo;

public:
    bool IsAddonAttached(ALife::EWeaponAddonStatus addon_status, int addon_state) const;

    bool IsGrenadeLauncherAttached() const { return IsAddonAttached(m_eGrenadeLauncherStatus, m_flagsAddOnState & CSE_ALifeItemWeapon::eWeaponAddonGrenadeLauncher); }
    bool IsScopeAttached() const { return IsAddonAttached(m_eScopeStatus, m_flagsAddOnState & CSE_ALifeItemWeapon::eWeaponAddonScope); }
    bool IsSilencerAttached() const { return IsAddonAttached(m_eSilencerStatus, m_flagsAddOnState & CSE_ALifeItemWeapon::eWeaponAddonSilencer); }

    virtual bool AddonAttachable(ALife::EWeaponAddonStatus addon_status) const;

    virtual bool GrenadeLauncherAttachable() const { return AddonAttachable(m_eGrenadeLauncherStatus); }
    virtual bool ScopeAttachable() const { return AddonAttachable(m_eScopeStatus); }
    virtual bool SilencerAttachable() const { return AddonAttachable(m_eSilencerStatus); }

    ALife::EWeaponAddonStatus get_GrenadeLauncherStatus() const { return m_eGrenadeLauncherStatus; }
    ALife::EWeaponAddonStatus get_ScopeStatus() const { return m_eScopeStatus; }
    ALife::EWeaponAddonStatus get_SilencerStatus() const { return m_eSilencerStatus; }

    virtual bool IsGrenadeMode() const { return false; }

    virtual bool UseScopeTexture() { return !Is3dssEnabled() && m_UIScope; };

    // обновление видимости для косточек аддонов
    void UpdateAddonsVisibility();
    void UpdateHUDAddonsVisibility();

    void UpdateAimOffsets();

    // the addons stay on through a mechanic's upgrade (vanilla took them off into the inventory, where the grid pockets may have no room):
    // Keep before the upgrade (flags off, nothing spawned), Restore after it (back on when still compatible, else into the inventory)
    void UpgradeKeepAddons();
    void UpgradeRestoreAddons();

    void UpdateAddonsTransform(bool for_hud = false) override;
    bool LoadScopeAttachParams(LPCSTR scope_section);

    IC Fmatrix GetAddonMatrix(Fvector pos, Fvector rot)
    {
        Fmatrix buffer;
        Fvector ypr = rot;
        ypr.mul(PI / 180.f);
        buffer.setHPB(ypr.x, ypr.y, ypr.z);
        buffer.translate_over(pos);
        return buffer;
    }

    IC void CalcAddonOffset(Fmatrix base_model_trans, IKinematics& base_model, shared_str bone_name, Fmatrix offset, Fmatrix& dest, float scale)
    {
        u16 bone_id = base_model.LL_BoneID(bone_name);
        // a bone the model lacks (a mount named for the HUD model on the world one): the root, not a random matrix
        if (bone_id == BI_NONE)
            bone_id = base_model.LL_GetBoneRoot();
        Fmatrix bone_trans = base_model.LL_GetTransform(bone_id);

        Fmatrix base_trans;
        base_trans.mul(base_model_trans, bone_trans);
        dest.mul(base_trans, offset);
        dest.mul(dest, Fmatrix().scale(scale, scale, scale));
    }

    // инициализация свойств присоединенных аддонов
    virtual void InitAddons();

    // для отоброажения иконок апгрейдов в интерфейсе
    int GetScopeX() const { return m_iScopeX * (UI().inv_grid_kx() / UI().inv_grid_50_kx()); }
    int GetScopeY() const { return m_iScopeY * (UI().inv_grid_kx() / UI().inv_grid_50_kx()); }
    int GetSilencerX() const { return m_iSilencerX * (UI().inv_grid_kx() / UI().inv_grid_50_kx()); }
    int GetSilencerY() const { return m_iSilencerY * (UI().inv_grid_kx() / UI().inv_grid_50_kx()); }
    int GetGrenadeLauncherX() const { return m_iGrenadeLauncherX * (UI().inv_grid_kx() / UI().inv_grid_50_kx()); }
    int GetGrenadeLauncherY() const { return m_iGrenadeLauncherY * (UI().inv_grid_kx() / UI().inv_grid_50_kx()); }

    const shared_str& GetGrenadeLauncherName() const { return m_sGrenadeLauncherName; }
	// !!! cari0us -- проверить, есть ли смысл проверять m_scopes.size() или это бред, тем более есть ли смысл возвращать nullptr
    const shared_str GetScopeName() const { return (m_scopes.size() ? pSettings->r_string(m_scopes[m_cur_scope], "scope_name") : nullptr); }
    const shared_str& GetSilencerName() const { return m_sSilencerName; }

    IC void ForceUpdateAmmo() { m_BriefInfo_CalcFrame = 0; }

    u8 GetAddonsState() const { return m_flagsAddOnState; };
    void SetAddonsState(u8 st) { m_flagsAddOnState = st; } // dont use!!! for buy menu only!!!

    // названия секций подключаемых аддонов
    shared_str m_sScopeName;
    shared_str m_sSilencerName;
    shared_str m_sGrenadeLauncherName;

    // Блокируется ли установка глушителя или ПГ какими-либо аддонами
    BlockedByAddonsSet silencer_blocked_by_addons;
    BlockedByAddonsSet grenade_launcher_blocked_by_addons;

    string_unordered_map<shared_str, AttachableParams> m_sScopeParams;

    shared_str m_sWpn_scope_bone;
    shared_str m_sWpn_silencer_bone;
    shared_str m_sWpn_launcher_bone;
    shared_str m_sHud_wpn_scope_bone;
    shared_str m_sHud_wpn_silencer_bone;
    shared_str m_sHud_wpn_launcher_bone;

    // Addon Attachments
    bool m_scopeAttach{};
    bool m_bNeedUpdateAddonsHudParams{};

    Fvector m_scopeAttachOffset[2]{}, m_scopeHUDAttachOffset[2]{}; // pos, rot / world

    float m_scopeAttachScale{}, m_scopeHUDAttachScale{};

    shared_str m_scopeAttachVisual{}, m_scopeHUDAttachVisual{};
    shared_str m_scopeAttachBone{}, m_scopeHUDAttachBone{};

    IKinematics* m_scopeVisual{};
    IKinematics* m_scopeHUDVisual{};
    Fmatrix m_scopeAttachOffsetMatrix{}, m_scopeHUDAttachOffsetMatrix{};
    Fmatrix m_scopeAttachTransform{}, m_scopeHUDAttachTransform{};
    xr_vector<shared_str> m_cur_scope_hide_bones, m_cur_scope_show_bones, m_all_scope_bones;

private:
    xr_vector<shared_str> hidden_bones, shown_bones;
    xr_vector<shared_str> hud_hidden_bones, hud_shown_bones;

protected:
    // состояние подключенных аддонов
    u8 m_flagsAddOnState;
    shared_str m_upgrade_scope, m_upgrade_silencer, m_upgrade_launcher; // addons kept through an upgrade (UpgradeKeepAddons)

    // возможность подключения различных аддонов
    ALife::EWeaponAddonStatus m_eScopeStatus;
    ALife::EWeaponAddonStatus m_eSilencerStatus;
    ALife::EWeaponAddonStatus m_eGrenadeLauncherStatus;

    // смещение иконов апгрейдов в инвентаре
    int m_iScopeX, m_iScopeY;
    int m_iSilencerX, m_iSilencerY;
    int m_iGrenadeLauncherX, m_iGrenadeLauncherY;

public:
    // Параметры ДОФа из секции оружия. Само управление ДОФом - в CActor::UpdateDof.
    float GetDofTransitionTime() const { return m_dof_transition_time; }
    const Fvector4& GetDofZoomParams() const { return Is3dssEnabled() ? m_dof_params_reload : m_dof_params_zoom; }
    const Fvector4& GetDofReloadParams() const { return m_dof_params_reload; }

private:
    float m_dof_transition_time{0.6f};
    Fvector4 m_dof_params_zoom{};
    Fvector4 m_dof_params_reload{};

protected:
    struct SZoomParams
    {
        bool m_bZoomEnabled; // разрешение режима приближения
        bool m_bHideCrosshairInZoom;
        //		bool			m_bZoomDofEnabled;

        bool m_bIsZoomModeNow; // когда режим приближения включен
        float m_fCurrentZoomFactor; // текущий фактор приближения

        float m_fIronSightZoomFactor; // коэффициент увеличения прицеливания
        float m_fScopeZoomFactor; // коэффициент увеличения прицела

        float m_fScopeInertionFactor{};
        //		Fvector			m_ZoomDof;
        //		Fvector4		m_ReloadDof;
        BOOL m_bUseDynamicZoom;
        shared_str m_sUseZoomPostprocess;
        shared_str m_sUseBinocularVision;
        CBinocularsVision* m_pVision;
        CNightVisionEffector* m_pNight_vision;
		
        bool m_bUseScopeZoom = false;
        bool m_bUseScopeGrenadeZoom = false;
        bool m_bScopeShowIndicators = true;
        bool m_bIgnoreScopeTexture = false;
    } m_zoom_params;

    struct S3DSSparams
    {
        //Если ноль, 3дсс прицел считается отключенным.
        float m_f3dssHudFov{};

        float reticle_size{4.f};
        float eye_relief{4.f};
        float exit_pupil{0.3f};
        float ffp{0.f};
        float min_zoom{0.f};
        float zoom_factor{2.f};
        float reflection_hue{0.f};
        float image_type{0.f};
        float reticle_type{0.f};
        float dirt_intensity{0.f};
        float chroma_power{0.02f};
        float mark_number{0.f};
        Fvector3 lens_color{1.f, 1.f, 1.f};

        bool NVG_BLUR{false};
        bool PARALLAX_SHADOW{true};
        bool SEE_THROUGH{true};
        bool THERMAL_PIXELATION{true};
        bool CHROMATISM{true};
    } m_3dss_params;

    // разрешить инерцию оружия в режиме прицеливания
    bool m_bZoomInertionAllow;
    // или в режиме прицеливания через оптику
    bool m_bScopeZoomInertionAllow;

    float m_fRTZoomFactor; // run-time zoom factor
    CUIWindow* m_UIScope;

public:
    const char* saved_3dss_section{};
    S3DSSparams& get_3dss_params() { return m_3dss_params; }

    IC bool IsZoomEnabled() const { return m_zoom_params.m_bZoomEnabled; }
    virtual void ZoomInc();
    virtual void ZoomDec();
    virtual void OnZoomIn();
    virtual void OnZoomOut();
    bool IsZoomed() const override { return m_zoom_params.m_bIsZoomModeNow; };

    bool ZoomHideCrosshair() { return (m_zoom_params.m_bHideCrosshairInZoom || UseScopeTexture()) && !psActorFlags.test(AF_CROSSHAIR_DBG); }

    IC float GetZoomFactor() const { return m_zoom_params.m_fCurrentZoomFactor; }
    IC void SetZoomFactor(float f) { m_zoom_params.m_fCurrentZoomFactor = f; }

    virtual float CurrentZoomFactor();
    // показывает, что оружие находится в соостоянии поворота для приближенного прицеливания
    bool IsRotatingToZoom() const { return (m_fZoomRotationFactor < 1.f); }
    bool IsRotatingFromZoom() const { return m_fZoomRotationFactor > 0.f; }

    u8 GetCurrentHudOffsetIdx() const override;
    float GetHudFov() override;

    virtual float Weight() const;
    virtual u32 Cost() const;
    float GetControlInertionFactor() const override;

public:
    virtual EHandDependence HandDependence() const { return eHandDependence; }
    bool IsSingleHanded() const { return m_bIsSingleHanded; }

public:
    IC LPCSTR strap_bone0() const { return m_strap_bone0; }
    IC LPCSTR strap_bone1() const { return m_strap_bone1; }
    IC void strapped_mode(bool value) { m_strapped_mode = value; }
    IC bool strapped_mode() const { return m_strapped_mode; }

protected:
    LPCSTR m_strap_bone0;
    LPCSTR m_strap_bone1;
    Fmatrix m_StrapOffset;
    bool m_strapped_mode;
    bool m_can_be_strapped;

    Fmatrix m_Offset;
    // 0-используется без участия рук, 1-одна рука, 2-две руки
    EHandDependence eHandDependence;
    bool m_bIsSingleHanded;

public:
    // загружаемые параметры
    Fvector vLoadedFirePoint;
    Fvector vLoadedFirePoint2;

private:
    firedeps m_current_firedeps{};

protected:
    virtual void UpdateFireDependencies_internal();
    virtual void UpdatePosition(const Fmatrix& transform); //.
    virtual void UpdateXForm();
    IC void UpdateFireDependencies()
    {
        if (dwFP_Frame == Device.dwFrame)
            return;
        UpdateFireDependencies_internal();
    };

    virtual void LoadFireParams(LPCSTR section);

public:
    IC const Fvector& get_LastFP()
    {
        UpdateFireDependencies_internal();
        return m_current_firedeps.vLastFP;
    }
    IC const Fvector& get_LastFP2()
    {
        UpdateFireDependencies_internal();
        return m_current_firedeps.vLastFP2;
    }
    IC const Fvector& get_LastFD()
    {
        UpdateFireDependencies_internal();
        return m_current_firedeps.vLastFD;
    }
    IC const Fvector& get_LastSP()
    {
        UpdateFireDependencies_internal();
        return m_current_firedeps.vLastSP;
    }
    IC const Fvector& get_LastShootPoint()
    {
        UpdateFireDependencies_internal();
        return m_current_firedeps.vLastShootPoint;
    }

    virtual const Fvector& get_CurrentFirePoint() { return get_LastFP(); }
    virtual const Fvector& get_CurrentFirePoint2() { return get_LastFP2(); }
    virtual const Fmatrix& get_ParticlesXFORM()
    {
        UpdateFireDependencies_internal();
        return m_current_firedeps.m_FireParticlesXForm;
    }
    virtual void ForceUpdateFireParticles();
    virtual void debug_draw_firedeps();

protected:
    virtual void SetDefaults();

    virtual bool MovingAnimAllowedNow() const;
    virtual void OnStateSwitch(u32 S, u32 oldState);
    virtual void OnAnimationEnd(u32 state);

    // трассирование полета пули
    virtual void FireTrace(const Fvector& P, const Fvector& D);
    virtual float GetWeaponDeterioration();

    virtual void FireStart() { CShootingObject::FireStart(); }
    virtual void FireEnd();

    virtual void Reload();
    void StopShooting();

    // обработка визуализации выстрела
    virtual void OnShot() {};
    virtual void AddShotEffector();
    virtual void RemoveShotEffector();
    virtual void ClearShotEffector();
    virtual void StopShotEffector();

public:
    float GetBaseDispersion(float cartridge_k);
    float GetFireDispersion(bool with_cartridge, bool for_crosshair = false);
    virtual float GetFireDispersion(float cartridge_k, bool for_crosshair = false);
    virtual int ShotsFired() { return 0; }
    virtual int GetCurrentFireMode() { return 1; }

    // параметы оружия в зависимоти от его состояния исправности
    float GetConditionDispersionFactor() const;
    float GetConditionMisfireProbability() const;
    virtual float GetConditionToShow() const;

public:
    CameraRecoil cam_recoil; // simple mode (walk, run)
    CameraRecoil zoom_cam_recoil; // using zoom =(ironsight or scope)

protected:
    // фактор увеличения дисперсии при максимальной изношености
    //(на сколько процентов увеличится дисперсия)
    float fireDispersionConditionFactor;
    // вероятность осечки при максимальной изношености

    // modified by Peacemaker [17.10.08]
    //	float					misfireProbability;
    //	float					misfireConditionK;
    float misfireStartCondition; // изношенность, при которой появляется шанс осечки
    float misfireEndCondition; // изношеность при которой шанс осечки становится константным
    float misfireStartProbability; // шанс осечки при изношености больше чем misfireStartCondition
    float misfireEndProbability; // шанс осечки при изношености больше чем misfireEndCondition
    float conditionDecreasePerQueueShot; // увеличение изношености при выстреле очередью
    float conditionDecreasePerShot; // увеличение изношености при одиночном выстреле

public:
    float GetMisfireStartCondition() const { return misfireStartCondition; };
    float GetMisfireEndCondition() const { return misfireEndCondition; };

protected:
    struct SPDM
    {
        float m_fPDM_disp_base;
        float m_fPDM_disp_vel_factor;
        float m_fPDM_disp_accel_factor;
        float m_fPDM_disp_crouch;
        float m_fPDM_disp_crouch_no_acc;
    };
    SPDM m_pdm;

    float m_crosshair_inertion;
    first_bullet_controller m_first_bullet_controller;

protected:
    // для отдачи оружия
    Fvector m_vRecoilDeltaAngle;

    // для сталкеров, чтоб они знали эффективные границы использования
    // оружия
    float m_fMinRadius;
    float m_fMaxRadius;

protected:
    // для второго ствола
    void StartFlameParticles2();
    void StopFlameParticles2();
    void UpdateFlameParticles2();

protected:
    shared_str m_sFlameParticles2;
    // объект партиклов для стрельбы из 2-го ствола
    CParticlesObject* m_pFlameParticles2;

protected:
    int GetAmmoCount_forType(shared_str const& ammo_type) const;
    int GetAmmoCount(u8 ammo_type) const;

public:
    IC int GetAmmoElapsed() const { return /*int(m_magazine.size())*/ iAmmoElapsed; }
    virtual int GetAmmoElapsed2() const { return 0; }
    IC int GetAmmoMagSize() const { return iMagazineSize; }
    int GetSuitableAmmoTotal(bool use_item_to_spawn = false) const;

    void SetAmmoElapsed(int ammo_count);

    virtual void OnMagazineEmpty();
    void SpawnAmmo(u32 boxCurr = 0xffffffff, LPCSTR ammoSect = NULL, u32 ParentID = 0xffffffff);
    bool SwitchAmmoType(u32 flags);

    virtual float Get_PDM_Base() const { return m_pdm.m_fPDM_disp_base; };
    virtual float Get_PDM_Vel_F() const { return m_pdm.m_fPDM_disp_vel_factor; };
    virtual float Get_PDM_Accel_F() const { return m_pdm.m_fPDM_disp_accel_factor; };
    virtual float Get_PDM_Crouch() const { return m_pdm.m_fPDM_disp_crouch; };
    virtual float Get_PDM_Crouch_NA() const { return m_pdm.m_fPDM_disp_crouch_no_acc; };
    virtual float GetCrosshairInertion() const { return m_crosshair_inertion; };
    float GetFirstBulletDisp() const { return m_first_bullet_controller.get_fire_dispertion(); };

protected:
    int iAmmoElapsed; // ammo in magazine, currently
    int iMagazineSize; // size (in bullets) of magazine

    // для подсчета в GetSuitableAmmoTotal
    mutable int m_iAmmoCurrentTotal;
    mutable u32 m_BriefInfo_CalcFrame; // кадр на котором просчитали кол-во патронов
    bool m_bAmmoWasSpawned;

    virtual bool IsNecessaryItem(const shared_str& item_sect);

public:
    xr_vector<shared_str> m_ammoTypes;

    xr_vector<shared_str> m_scopes;
    u8 m_cur_scope;

    CWeaponAmmo* m_pCurrentAmmo;
    u8 m_ammoType;
    //-	shared_str				m_ammoName; <== deleted
    bool m_bHasTracers;
    u8 m_u8TracerColorID;
    u8 m_set_next_ammoType_on_reload;
    // Multitype ammo support
    xr_vector<CCartridge> m_magazine;
    CCartridge m_DefaultCartridge;
    float m_fCurrentCartirdgeDisp;

    bool unlimited_ammo();
    IC bool can_be_strapped() const { return m_can_be_strapped; };

    float GetMagazineWeight(const decltype(m_magazine)& mag) const;

protected:
    u32 m_ef_main_weapon_type;
    u32 m_ef_weapon_type;

public:
    virtual u32 ef_main_weapon_type() const;
    virtual u32 ef_weapon_type() const;

protected:
    // This is because when scope is attached we can't ask scope for these params
    // therefore we should hold them by ourself :-((
    float m_addon_holder_range_modifier;
    float m_addon_holder_fov_modifier;

protected:
    size_t GetWeaponTypeForCollision() const override { return CWeaponBase; }
    Fvector GetPositionForCollision() override { return get_LastShootPoint(); }
    Fvector GetDirectionForCollision() override { return get_LastFD(); }

public:
    virtual void modify_holder_params(float& range, float& fov) const;
    virtual bool use_crosshair() const { return true; }
    bool show_crosshair();
    bool show_indicators();
    bool ParentIsActor() const override;

private:
    virtual bool install_upgrade_ammo_class(LPCSTR section, bool test);
    bool install_upgrade_disp(LPCSTR section, bool test);
    bool install_upgrade_hit(LPCSTR section, bool test);
    bool install_upgrade_addon(LPCSTR section, bool test);


public:
    float GetZRotatingFactor() const { return m_fZoomRotationFactor; } //--#SM+#--
    float GetZRotateTime() const { return m_fZoomRotateTime; }
    void on_a_hud_attach() override;
    void on_b_hud_detach() override;
	
protected:
    virtual bool install_upgrade_impl(LPCSTR section, bool test);

private:
    float m_hit_probability[egdCount];

public:
    float hit_probability() const;

private:
    Fvector m_overriden_activation_speed;
    bool m_activation_speed_is_overriden;
    virtual bool ActivationSpeedOverriden(Fvector& dest, bool clear_override);

    bool m_bRememberActorNVisnStatus;

public:
    virtual void SetActivationSpeedOverride(Fvector const& speed);
    bool GetRememberActorNVisnStatus() { return m_bRememberActorNVisnStatus; };
    virtual void EnableActorNVisnAfterZoom();

    bool Is3dssEnabled() const;
    void Apply3dssParams() const;
};