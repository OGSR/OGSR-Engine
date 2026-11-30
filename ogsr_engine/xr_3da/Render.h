#pragma once

#include "../xrCDB/frustum.h"

#include "vis_common.h"

#include "../Include/xrAPI/xrAPI.h"
#include "../Include/xrRender/FactoryPtr.h"

class IUIShader;
typedef FactoryPtr<IUIShader> wm_shader;

// refs
class ENGINE_API IRenderable;
struct ENGINE_API FSlideWindowItem;

//	Igor
class IRenderVisual;
class IKinematics;
class CGameFont;

extern const float fLightSmoothFactor;

//////////////////////////////////////////////////////////////////////////
// definition (Dynamic Light)
class ENGINE_API IRender_Light : public xr_resource
{
public:
    enum LT
    {
        DIRECT = 0, // unused ???
        POINT = 1, // OMNI
        SPOT = 2,
        OMNIPART = 3, // SECTION OF OMNI
    };

public:
    virtual void set_type(LT type) = 0;

    virtual void set_active(bool) = 0;
    virtual bool get_active() = 0;

    virtual void set_shadow(bool) = 0;
    virtual bool get_shadow() = 0;

    virtual void set_volumetric(bool) = 0;
    virtual bool get_volumetric() = 0;

    virtual void set_volumetric_intensity(float) = 0;
    virtual void set_volumetric_distance(float) = 0;

    virtual void set_flare(bool b) = 0;
    virtual bool get_flare() = 0;

    virtual void set_position(const Fvector& P) = 0;
    virtual void set_rotation(const Fvector& D, const Fvector& R) = 0;

    virtual void set_cone(float angle) = 0;

    virtual void set_range(float R) = 0;
    virtual float get_range() const = 0;

    virtual void set_virtual_size(float R) = 0;
    virtual void set_texture(LPCSTR name) = 0;

    virtual void set_color(const Fcolor& C) = 0;
    virtual void set_color(float r, float g, float b) = 0;
    virtual Fcolor get_color() const = 0;

    virtual void set_hud_mode(bool b) = 0;
    virtual bool get_hud_mode() = 0;

    virtual void set_moveable(bool) = 0;
    virtual bool get_moveable() = 0;

    virtual ~IRender_Light();
};
struct ENGINE_API resptrcode_light : public resptr_base<IRender_Light>
{
    void destroy() { _set(nullptr); }
};
typedef resptr_core<IRender_Light, resptrcode_light> ref_light;

//////////////////////////////////////////////////////////////////////////
// definition (Per-object render-specific data)
class ENGINE_API IRender_ObjectSpecific
{
public:
    enum mode
    {
        TRACE_LIGHTS = (1 << 0),
        TRACE_SUN = (1 << 1),
        TRACE_HEMI = (1 << 2),
        TRACE_ALL = (TRACE_LIGHTS | TRACE_SUN | TRACE_HEMI),
    };

public:
    virtual float get_luminocity() = 0;
    virtual float get_luminocity_hemi() = 0;
    virtual const float* get_luminocity_hemi_cube() = 0;

    virtual ~IRender_ObjectSpecific(){};
};

//////////////////////////////////////////////////////////////////////////
// definition (Backend)
class CBackend; // TODO: the real command list interface should be defined here

//////////////////////////////////////////////////////////////////////////
// definition (Target)
class ENGINE_API IRender_Target
{
public:
    virtual void set_blur(float f) = 0;
    virtual void set_gray(float f) = 0;
    virtual void set_duality_h(float f) = 0;
    virtual void set_duality_v(float f) = 0;
    virtual void set_noise(float f) = 0;
    virtual void set_noise_scale(float f) = 0;
    virtual void set_noise_fps(float f) = 0;
    virtual void set_color_base(u32 f) = 0;
    virtual void set_color_gray(u32 f) = 0;
    virtual void set_color_add(const Fvector& f) = 0;
    virtual u32 get_width(CBackend& cmd_list) = 0;
    virtual u32 get_height(CBackend& cmd_list) = 0;
    virtual void set_cm_imfluence(float f) = 0;
    virtual void set_cm_interpolate(float f) = 0;
    virtual void set_cm_textures(const shared_str& tex0, const shared_str& tex1) = 0;
    virtual ~IRender_Target(){};
};

//////////////////////////////////////////////////////////////////////////
// 3D models in UI: every model is rendered offscreen into its own tile of an atlas page (lit, supersampled, premultiplied alpha), the UI draws
// the tile as a texture (CUIModels, r4_ui_models.h; ported from NS_OGSR_Engine, engine_PLAN_ui_3d_models.md)
class IUIModelSource
{
public:
    virtual ~IUIModelSource() = default;
    // Called inside IRender_interface::ui_model_render: adds the model's visuals with ::Render->add_Visual(u32(-1), root, visual, xform), root with
    // renderable_UI() on. Coordinates are the world space of the tile camera (ui_model_view)
    virtual void ui_model_add_visuals() = 0;
};

struct ui_model_view
{
    Fmatrix view; // camera of the tile
    Fmatrix project;
    bool ortho{true};
    float tan_half_fov_x{}, tan_half_fov_y{}; // perspective only
    // ground under a particle effect, a plane in the tile's view space (normal xyz, w: d): soft particles fade against it as against the
    // terrain in the world (flat sprites on the ground blend in, not show as quads). Zero: none
    Fvector4 ground{};
    // the resolve also writes the silhouette distance mask of the tile (the outline drawn by hud\ui3d, ui_model_outline): costs a disc
    // search per pixel, so only for models that use an outline
    bool outline_mask{};
};

// the largest outline / glow width in pixels the mask holds (the distance is stored up to it; the tile keeps this much padding)
constexpr float ui_model_outline_max = 20.f;

// counters of the 3D models in UI atlas (IRender_interface::ui_model_get_stats): renders, shared tiles found / made, cached tiles evicted since
// start; tiles in use (cached ones included), cached ones (shared, no model holds them) and pages now
struct ui_model_stats
{
    u32 renders{}, shared_hits{}, shared_misses{}, cache_evicted{};
    u32 tiles{}, cached{}, pages{};
    u32 page_size{}; // pixels per side
};

// a tile of the 3D models in UI atlas, for the editor (IRender_interface::ui_model_get_tiles)
struct ui_model_tile_info
{
    u32 id{}; // as ui_model_tile_alloc / ui_model_tile_shared returned it
    u32 page{};
    Frect rect{}; // pixels in the page: the used size
    Frect cell{}; // the allocator's cell the tile sits in
    u64 key{}; // shared tile: its image key (0: a model's own tile)
    u32 refs{}; // shared tile: models holding it (0: cached, nobody holds it)
    u32 last_frame{}; // last frame it was drawn or rendered
    bool valid{}; // holds an image
};

//////////////////////////////////////////////////////////////////////////
// definition (Renderer)
class ENGINE_API IRender_interface
{
public:
    enum ScreenshotMode
    {
        SM_NORMAL = 0, // jpeg,	name ignored
        SM_FOR_CUBEMAP = 1, // tga,		name used as postfix
        SM_FOR_GAMESAVE = 2, // dds/dxt1,name used as full-path
        SM_FOR_LEVELMAP = 3, // tga,		name used as postfix (level_name)
        SM_forcedword = u32(-1)
    };

public:
    // options
    u32 m_SMAPSize;

    // data
    CFrustum ViewBase;

    bool ui_is_rendering{};

public:
  
    // Loading / Unloading
    virtual void create() = 0;
    virtual void destroy() = 0;
    virtual void reset_begin() = 0;
    virtual void reset_end() = 0;

    virtual void level_Load(IReader*) = 0;
    virtual void level_Unload() = 0;

    void shader_option_skinning(s32 mode);
    s32 shader_option_skinning();

    void shader_option_hud_loading(bool t);
    bool shader_option_hud_loading();

    virtual HRESULT shader_compile(LPCSTR name, DWORD const* pSrcData, UINT SrcDataLen, LPCSTR pFunctionName, LPCSTR pTarget, DWORD Flags, void*& result) = 0;

    // Information
    virtual void Statistics(CGameFont* F){};

    virtual LPCSTR getShaderPath() = 0;

    virtual IRenderVisual* getVisual(int id) = 0;
    virtual u32 getVisualCount() = 0;

    virtual IRender_Target* getTarget() = 0;

    // Main
    virtual void add_Visual(u32 context_id, IRenderable* root, IRenderVisual* V, Fmatrix& m) = 0; // add visual leaf	(no culling performed at all)
    virtual void add_StaticWallmark(const wm_shader& S, const Fvector& P, float s, CDB::TRI* T, Fvector* V) = 0;
    //	Prefer this function when possible
    virtual void add_StaticWallmark(IWallMarkArray* pArray, const Fvector& P, float s, CDB::TRI* T, Fvector* V) = 0;
    //	Prefer this function when possible
    virtual void add_SkeletonWallmark(Fmatrix* xf, IKinematics* obj, IWallMarkArray* pArray, Fvector& start, Fvector& dir, float size) = 0;

    virtual void clear_static_wallmarks() = 0;

    virtual IRender_ObjectSpecific* ros_create(IRenderable* parent) = 0;
    virtual void ros_destroy(IRender_ObjectSpecific*&) = 0;

    // Lighting
    virtual IRender_Light* light_create() = 0;
    virtual void light_destroy(IRender_Light* p_){};

    virtual void ParticleEffectFillName(xr_vector<shared_str>& s) = 0;
    virtual void ParticleGroupFillName(xr_vector<shared_str>& s) = 0;

    virtual float GetParticlesTimeLimit(LPCSTR name) = 0;

    // Models
    virtual IRenderVisual* model_CreateParticles(LPCSTR name, BOOL bNoPool = FALSE) = 0;

    virtual IRenderVisual* model_Create(LPCSTR name, IReader* data = nullptr) = 0;
    virtual IRenderVisual* model_CreateChild(LPCSTR name, IReader* data) = 0;
    virtual IRenderVisual* model_Duplicate(IRenderVisual* V) = 0;

    virtual void model_Delete(IRenderVisual*& V, BOOL bDiscard = FALSE) = 0;
    virtual void model_Logging(BOOL bEnable) = 0;

    virtual void models_Prefetch() = 0;
    virtual void models_Clear(BOOL b_complete) = 0;
    virtual void models_savePrefetch() = 0;
    virtual void models_begin_prefetch1(bool val) = 0;

    // Occlusion culling
    //virtual BOOL occ_visible(vis_data& V) = 0;
    //virtual BOOL occ_visible(Fbox& B) = 0;
    //virtual BOOL occ_visible(sPoly& P) = 0;

    // Main
    virtual void Calculate() = 0;
    virtual void Render() = 0;
    virtual void AfterWorldRender() = 0; //После рендеринга мира (перед UI ПДА)
    virtual void AfterUIRender() = 0; //После рендеринга UI. Вызывать только если нам нужно отрендерить кадр для пда.

    // 3D models in UI (IUIModelSource). Tile ids are > 0, 0 = no tile (no space). Sizes in display pixels
    virtual u32 ui_model_tile_alloc(u32 w, u32 h) = 0;
    // the tile of an image key (a still model: everything its image depends on, the size included), shared by every model with that key: the
    // first one renders it (ui_model_tile_texture false until then), the others draw it. Freed with ui_model_tile_free as an own tile; one no
    // model holds stays cached with its image and is evicted first when room is needed (least recently drawn first)
    virtual u32 ui_model_tile_shared(u64 key, u32 w, u32 h) = 0;
    // Replace an edited tile's image key in place. Old holders reacquire it by key. Returns 0 if another live tile owns the new key.
    virtual u32 ui_model_tile_rekey(u32 tile, u64 key) = 0;
    // an own tile is freed; a shared one loses a holder
    virtual void ui_model_tile_free(u32 tile, bool keep_cached = true) = 0;
    // false once the tile is gone: freed, or evicted to make room (not drawn for a few frames while the atlas was full); allocate again
    virtual bool ui_model_tile_alive(u32 tile) = 0;
    // texture name of the tile's page and the tile's rect in it, in pixels; false while the tile holds no image (not rendered yet, lost by a
    // device reset)
    virtual bool ui_model_tile_texture(u32 tile, shared_str& texture, Frect& rect) = 0;
    // renders the model into the tile now (between UI draws, main thread); the UI's render state is restored after it
    virtual void ui_model_render(u32 tile, const ui_model_view& view, IUIModelSource& source) = 0;
    virtual void ui_model_get_stats(ui_model_stats& stats) = 0;
    // the editor's view of the atlas (embedded_editor_ui3d): every tile in use, cached ones included
    virtual void ui_model_get_tiles(xr_vector<ui_model_tile_info>& tiles) = 0;
    // every tile renders again when drawn next (as after a device reset)
    virtual void ui_model_invalidate_all() = 0;
    // frees the cached tiles no model holds; returns how many
    virtual u32 ui_model_evict_cached() = 0;
    // editor (ImGui, inside a window): an atlas page (mask: its outline mask) as an image of the size, uv0..uv1 of the page (0..1), the colour
    // composited premultiplied as the UI does; nearest: point sampling (a magnified tile)
    virtual void ui_model_imgui_page(u32 page, bool mask, const Fvector2& size, const Fvector2& uv0, const Fvector2& uv1, bool nearest) = 0;
    // editor (ImGui): the light rig and supersampling cvars (r_ui3d_*); a change renders the tiles again
    virtual void ui_model_imgui_rig() = 0;
    // the outline of the next draws of tiles (hud\ui3d) until set again: colour (alpha = strength), width and softness in screen pixels;
    // width 0: none. Set around one static's draw (the UI draws each static at once)
    virtual void ui_model_outline(const Fcolor& color, float width, float softness) = 0;
    virtual void SetupDisplayBackbuffer() = 0;

    virtual void Screenshot(ScreenshotMode mode = SM_NORMAL, LPCSTR name = nullptr) = 0;

    // Render mode
    virtual void rmNear(CBackend& cmd_list) = 0;
    virtual void rmFar(CBackend& cmd_list) = 0;
    virtual void rmNormal(CBackend& cmd_list) = 0;

    virtual u32 memory_usage() = 0;

    virtual u32 GetCacheStatPolys() = 0;

    virtual void Begin() = 0;
    virtual void Clear() = 0;
    virtual void End() = 0;
    virtual void ClearTarget() = 0;

    virtual void SetCacheXform(Fmatrix& mView, Fmatrix& mProject) = 0;
    virtual void SetCacheXformOld(Fmatrix& mView, Fmatrix& mProject) = 0;

    virtual CBackend& get_imm_command_list() = 0;

    virtual void OnCameraUpdated(bool from_actor) = 0;

    // Constructor/destructor
    virtual ~IRender_interface();

protected:
    virtual void ScreenshotImpl(ScreenshotMode mode, LPCSTR name) = 0;

public:
    virtual void CaptureMainRTTexture() = 0;
    virtual void DrawMainRTTexture(float width, float height) = 0;
    virtual void DrawRTTextures() = 0;
};

class ITexture
{
public:
    virtual ~ITexture() = default;

    virtual const char* GetName() const = 0;
    virtual const char* GetLoadedName() const = 0;

    virtual void Load(const char* Name) = 0;
    virtual void Unload() = 0;

    virtual u32 get_Width() = 0;
    virtual u32 get_Height() = 0;
};

class IResourceManager
{
public:
    virtual ~IResourceManager() = default;

    virtual xr_vector<ITexture*> FindTexture(const char* Name) const = 0;
};

class ShExports final
{
    template <typename T, u32 Size>
    struct PositionsStorage
    {
        T Positions[Size]{};
        T& operator[](const u32& key)
        {
            ASSERT_FMT(key < std::size(Positions), "Out of range! key: [%u], size: [%u]", key, std::size(Positions));
            return Positions[key];
        }
    };

    PositionsStorage<Fvector2, 24> artefacts_position{};
    PositionsStorage<Fvector2, 24> anomalys_position{};

    Ivector2 detector_params{};
    Fvector pda_params{}, actor_params{}, actor_params2{}, laser_params{};
    Fvector4 dof_params{};

    // [zoom_rotate_factor, NULL, NULL, NULL] - Параметры худа оружия
    Fvector4 hud_params{};

    // [fFPCamYawMagnitudeSmooth, fFPCamPitchMagnitudeSmooth, fFPCamRollMagnitudeSmooth, NULL]
    Fvector4 cam_inertia_smooth{};
    float pda_screen_vision{};

public:
    xr_map<shared_str, Fvector4> customExports{};

public:
    void set_artefact_position(const u32& _i, const Fvector2& _pos) { artefacts_position[_i] = _pos; };
    void set_anomaly_position(const u32& _i, const Fvector2& _pos) { anomalys_position[_i] = _pos; };

    const Fvector2& get_artefact_position(const u32& _i) { return artefacts_position[_i]; }
    const Fvector2& get_anomaly_position(const u32& _i) { return anomalys_position[_i]; }

    void set_custom_params(const char* key, const Fvector4& v) { customExports[key] = v; };
    const Fvector4& get_custom_params(const shared_str& key) { return customExports[key]; };

    void set_detector_params(const Ivector2& v) { detector_params = v; };
    void set_pda_params(const Fvector& v) { pda_params = v; };
    void set_actor_params(const Fvector& v) { actor_params = v; };
    void set_actor_params2(const Fvector& v) { actor_params2 = v; };
    void set_laser_params(const Fvector& v) { laser_params = v; };
    void set_dof_params(const float a, const float b, const float c, const float d) { dof_params = {a, b, c, d}; };

    const Ivector2& get_detector_params() const { return detector_params; }
    const Fvector& get_pda_params() const { return pda_params; }
    const Fvector& get_actor_params() const { return actor_params; }
    const Fvector& get_actor_params2() const { return actor_params2; }
    const Fvector& get_laser_params() const { return laser_params; }
    const Fvector4& get_dof_params() const { return dof_params; }

    const Fvector4& get_hud_params() const { return hud_params; }
    const Fvector4& get_cam_inertia_smooth() const { return cam_inertia_smooth; }

    void set_hud_params(const Fvector4& v) { hud_params = v; };
    void set_cam_inertia_smooth(const Fvector4& v) { cam_inertia_smooth = v; };

    const float& get_pda_screen_vision() const { return pda_screen_vision; }
    void set_pda_screen_vision(const float& val) { pda_screen_vision = val; };
};

ENGINE_API extern ShExports shader_exports;

// The most benders the bend map gets per frame: BM_MAX in benders_map.cs.hlsl, one per thread of its 8 x 8 groups (tile culling; at most 64)
constexpr size_t GRASS_SHADER_DATA_COUNT = 64;

// The benders the bend map gets this frame (agent/render_PLAN_bend_map.md B1, B5): with strength, the nearest to the camera (the actor
// always) up to ssfx_grass_interactive.y; filled by IGame_Persistent::GrassBendersFrame in CRender::Calculate
struct GRASS_BENDERS_GPU
{
    u32 count{};
    Fvector4 pos[GRASS_SHADER_DATA_COUNT]{}; // x,y,z - pos, w - radius (<= 0: the default)
    Fvector4 dir[GRASS_SHADER_DATA_COUNT]{}; // x,y,z - dir (y < -1: no direction limit), w - strength
};

ENGINE_API extern GRASS_BENDERS_GPU grass_benders_gpu;

// The car the actor drives (CCar::UpdateEx sets it every frame, detach clears it): grass and rain splashes inside its box are not drawn,
// they showed through the floor and the cabin
struct VEHICLE_CABIN
{
    bool active{};
    Fmatrix world_to_box{}; // into the box frame, its centre at the origin
    Fvector half{}; // the box half sizes
    Fvector center{}; // the box centre in the world
    float radius{}; // the box half diagonal

    // a sphere that may reach into the box (the grass slots next to the car are refreshed every frame)
    bool close_to(const Fvector& P, float R) const { return active && center.distance_to_sqr(P) < _sqr(radius + R + 2.f); }

    bool contains(const Fvector& P) const
    {
        if (!active)
            return false;
        Fvector L;
        world_to_box.transform_tiny(L, P);
        return _abs(L.x) <= half.x && _abs(L.y) <= half.y && _abs(L.z) <= half.z;
    }
};

ENGINE_API extern VEHICLE_CABIN vehicle_cabin;

extern Fvector4 ps_ssfx_grass_interactive;
extern Fvector4 ps_ssfx_int_grass_params_2;
extern Fvector4 ps_ssfx_hud_drops_1, ps_ssfx_hud_drops_2, ps_ssfx_hud_drops_1_cfg, ps_ssfx_hud_drops_2_cfg;
extern Fvector4 ps_ssfx_wetsurfaces_1, ps_ssfx_wetsurfaces_2, ps_ssfx_wetsurfaces_1_cfg, ps_ssfx_wetsurfaces_2_cfg;
extern Fvector4 ps_ssfx_lightsetup_1;
extern float ps_ssfx_gloss_factor;
extern Fvector3 ps_ssfx_gloss_minmax;
extern BOOL ps_ssfx_terrain_grass_align;
extern float ps_ssfx_terrain_grass_slope;
