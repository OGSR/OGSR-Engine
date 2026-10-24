#pragma once

// 3D models in UI (IUIModelSource, agent/engine_PLAN_ui_3d_models.md): every model is rendered offscreen into its own tile of an atlas page and
// the UI draws the tile as a texture (shader hud\ui3d, premultiplied alpha).
// Per tile, on the immediate context, between UI draws:
//   1. G-buffer: the model's visuals with their normal G-buffer shader elements into scratch position + albedo + depth (tile size x SSAA)
//   2. light: one screen triangle (ui3d_light): fixed rig of two directional lights + ambient in view space, the scene's BRDF, tonemapped
//   3. forward: priority 1 and strict sorted elements (glass, particles) over the lit colour, depth tested against the G-buffer depth
//   4. resolve: box downsample into the tile of the atlas page (ui3d_resolve), premultiplied alpha
// Pages: RGBA8 2048 x 2048, tiles from a binary 2D buddy allocator (cells split in halves along either axis, merged back on free).
// When all pages are full, tiles not drawn for a few frames (scrolled out, hidden, closed) are evicted; tile ids carry a generation, so an
// owner holding an evicted id sees it gone (tile_alive) and allocates again when it is drawn next.
// Shared tiles (tile_shared, still icons): one tile per image key, reference counted; every model with that key draws the same image. A
// shared tile no model holds any more stays cached with its image (a rebuilt list, a reopened window find it), until room is needed: past
// cache_pages pages, or with all pages full, the least recently drawn of them are evicted first.
class CUIModels
{
public:
    static constexpr u32 page_size = 2048;
    static constexpr u32 max_pages = 8;
    static constexpr u32 min_cell = 16;
    // pages the cache may grow to before cached tiles no model holds give their room to new tiles (8 MB colour + 4 MB mask a page)
    static constexpr u32 cache_pages = 4;

    u32 tile_alloc(u32 w, u32 h);
    u32 tile_shared(u64 key, u32 w, u32 h);
    u32 tile_rekey(u32 id, u64 key);
    void tile_free(u32 id, bool keep_cached);
    void stats(ui_model_stats& s) const;
    bool tile_alive(u32 id) const { return find(id) != nullptr; }
    bool tile_texture(u32 id, shared_str& texture, Frect& rect);
    void render(u32 id, const ui_model_view& view, IUIModelSource& source);

    // every tile loses its image (device reset: render targets are recreated)
    void invalidate_all();
    void destroy();

    // editor (embedded_editor_ui3d): the tiles in use, freeing the cached ones, an atlas page in ImGui, the rig cvars in ImGui
    void get_tiles(xr_vector<ui_model_tile_info>& out) const;
    u32 evict_all_cached();
    void imgui_page(u32 page_id, bool mask, const Fvector2& size, const Fvector2& uv0, const Fvector2& uv1, bool nearest);
    static void imgui_rig();

    static bool is_active() { return active; }

    // shader constants of the tile being drawn (Blender_Recorder_StandartBinding.cpp): ui3d_mode (x: 1, y: 1 orthographic), ui3d_proj (view x / y
    // per NDC unit, near z, far - near), ui3d_ground (ui_model_view::ground)
    static const Fvector4& shader_mode() { return s_mode; }
    static const Fvector4& shader_proj() { return s_proj; }
    static const Fvector4& shader_ground() { return s_ground; }

    // the outline of the tiles drawn now (IRender_interface::ui_model_outline): hud_ui3d's ui3d_outline (premultiplied colour) and
    // ui3d_outline_params (width, softness, max distance of the mask)
    static void set_outline(const Fcolor& color, float width, float softness)
    {
        s_outline.set(color.r * color.a, color.g * color.a, color.b * color.a, color.a);
        s_outline_params.set(std::max(width, 0.f), std::max(softness, 0.f), ui_model_outline_max, 0.f);
        s_outline_dirty = true;
    }
    static const Fvector4& shader_outline() { return s_outline; }
    static const Fvector4& shader_outline_params() { return s_outline_params; }

    // after the UI set its shader (dxUIRender::SetShader): the outline into the shader's constants when it changed. The binders run only
    // when the shader changes (RCache.set_Shader skips the same one), so cells on one atlas page drawn one after another kept the outline of
    // whichever cell set the shader: the hover outline showed on another cell, or on none
    static void apply_outline(CBackend& cmd_list)
    {
        if (!s_outline_dirty)
            return;
        cmd_list.set_c("ui3d_outline", s_outline);
        cmd_list.set_c("ui3d_outline_params", s_outline_params);
        s_outline_dirty = false;
    }

private:
    struct node
    {
        u16 x{}, y{}, w{}, h{};
        s32 parent{-1};
        s32 child{-1}; // first of two consecutive nodes
        enum : u8
        {
            free_leaf,
            used_leaf,
            split,
            released // child pair given back by a merge, waits in free_pairs: not a cell
        } state{free_leaf};
    };

    struct page
    {
        ref_rt rt;
        ref_rt mask; // R8: distance to the model's silhouette / ui_model_outline_max (0 inside), same layout ("<name>_mask")
        shared_str name;
        xr_vector<node> nodes;
        xr_vector<s32> free_pairs; // released child pairs, reused by the next split
        u32 used{};

        s32 alloc(u32 w, u32 h);
        void free(s32 n);
    };

    struct tile
    {
        u32 page{};
        s32 node{-1};
        u32 w{}, h{}; // used size inside the node
        bool used{};
        bool valid{}; // holds an image
        bool has_pixels{}; // the page can still hold pixels after invalidation
        bool discard_on_free{}; // retired by an edit that uses a different tile
        u16 gen{}; // bumped on free / eviction: an old id no longer matches
        u32 last_frame{}; // last frame the tile was drawn or rendered
        u64 key{}; // shared tile: its image key (0: a model's own tile)
        u32 refs{}; // shared tile: models holding it (0: cached)
    };

    // id = generation << 16 | (slot + 1)
    tile* find(u32 id);
    const tile* find(u32 id) const;
    void clear_tile(const tile& t);
    void release(u32 slot);
    u32 evict_stale();
    // evicts cached tiles (shared, no model holds them), least recently drawn first, until a w x h cell is free; false: none made room
    bool evict_cached(u32 w, u32 h, u32& page_id, s32& n);

    xr_vector<page> pages;
    xr_vector<tile> tiles;
    xr_vector<u32> free_tiles;
    xr_unordered_map<u64, u32> keyed; // image key -> slot of its shared tile
    xr_vector<u32> clear_colour;
    xr_vector<u8> clear_mask;

    // counters for tests and profiling (ui_model_stats)
    u32 stat_renders{}, stat_shared_hits{}, stat_shared_misses{}, stat_cache_evicted{};

    // scratch targets, tile size x SSAA, grown on demand
    ref_rt rt_position, rt_albedo, rt_lit, rt_depth;
    u32 scratch_w{}, scratch_h{};

    ref_shader s_light, s_resolve;

    // editor: the page images blended premultiplied, as the UI composites them (imgui_page)
    ID3DBlendState* imgui_premul_bs{};

    // the light rig and SSAA the tiles were rendered with: a change invalidates them
    struct rig_state
    {
        int ssaa{}, ssaa_small{};
        Fvector3 key_dir{}, key_color{}, fill_dir{}, fill_color{}, ambient{};
        float exposure{}, mipbias{};
    } rig{};

    static bool active;
    static Fvector4 s_mode, s_proj, s_ground, s_outline, s_outline_params;
    static bool s_outline_dirty;

    void create_page();
    void ensure_scratch(u32 w, u32 h);
    void check_rig();
};
