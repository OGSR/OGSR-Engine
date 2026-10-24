#include "stdafx.h"

#include "r4_ui_models.h"
#include "..\xrRenderDX10\imgui_impl_dx11.h"

bool CUIModels::active = false;
Fvector4 CUIModels::s_mode{}, CUIModels::s_proj{}, CUIModels::s_ground{}, CUIModels::s_outline{}, CUIModels::s_outline_params{};
bool CUIModels::s_outline_dirty{};

namespace
{
// scratch limits: position 8 + albedo 4 + lit 4 + depth 4 bytes a pixel. A tile x SSAA must stay within max_scratch_pixels (84 MB) and
// max_scratch per side; bigger tiles get less supersampling (a 1050 x 591 tile still gets 2x)
constexpr u32 max_scratch = 4096;
constexpr u32 max_scratch_pixels = 2048 * 2048;
// tiles up to this size (the longer side, pixels) get at least r_ui3d_ssaa_small: busy textures and normal maps alias as speckles on small
// icons at 2x, and small tiles are cheap (and usually cached)
constexpr u32 small_tile = 256;

void set_viewport(CBackend& cmd_list, u32 x, u32 y, u32 w, u32 h)
{
    const D3D_VIEWPORT vp{static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h), 0.f, 1.f};
    cmd_list.SetViewport(vp);
}

Fvector3 dir_or(const Fvector3& v, const Fvector3& fallback)
{
    Fvector3 d = v;
    if (d.square_magnitude() < EPS_S)
        return fallback;
    return d.normalize();
}
} // namespace

//////////////////////////////////////////////////////////////////////////
// page allocator

s32 CUIModels::page::alloc(const u32 w, const u32 h)
{
    // the smallest free cell that fits
    s32 best = -1;
    u32 best_area = std::numeric_limits<u32>::max();
    for (s32 i = 0; i < static_cast<s32>(nodes.size()); ++i)
    {
        const node& n = nodes[i];
        if (n.state != node::free_leaf || n.w < w || n.h < h)
            continue;
        const u32 area = u32(n.w) * n.h;
        if (area < best_area)
        {
            best_area = area;
            best = i;
        }
    }
    if (best < 0)
        return -1;

    // split it in halves while the tile still fits, along the axis with more room
    for (;;)
    {
        const node n = nodes[best];
        const bool can_x = n.w / 2u >= w && n.w / 2u >= min_cell;
        const bool can_y = n.h / 2u >= h && n.h / 2u >= min_cell;
        if (!can_x && !can_y)
            break;
        const bool split_x = can_x && (!can_y || static_cast<float>(n.w) / w >= static_cast<float>(n.h) / h);

        s32 c;
        if (!free_pairs.empty())
        {
            c = free_pairs.back();
            free_pairs.pop_back();
        }
        else
        {
            c = static_cast<s32>(nodes.size());
            nodes.resize(nodes.size() + 2);
        }

        node a{}, b{};
        a.parent = b.parent = best;
        if (split_x)
        {
            a.x = n.x, a.y = n.y, a.w = n.w / 2, a.h = n.h;
            b.x = n.x + a.w, b.y = n.y, b.w = n.w - a.w, b.h = n.h;
        }
        else
        {
            a.x = n.x, a.y = n.y, a.w = n.w, a.h = n.h / 2;
            b.x = n.x, b.y = n.y + a.h, b.w = n.w, b.h = n.h - a.h;
        }
        nodes[c] = a;
        nodes[c + 1] = b;
        nodes[best].child = c;
        nodes[best].state = node::split;
        best = c;
    }

    nodes[best].state = node::used_leaf;
    ++used;
    return best;
}

void CUIModels::page::free(const s32 n)
{
    VERIFY(nodes[n].state == node::used_leaf);
    nodes[n].state = node::free_leaf;
    --used;

    // merge free siblings back into their parent
    for (s32 p = nodes[n].parent; p >= 0; p = nodes[p].parent)
    {
        const s32 c = nodes[p].child;
        if (nodes[c].state != node::free_leaf || nodes[c + 1].state != node::free_leaf)
            break;
        nodes[c].state = node::released;
        nodes[c + 1].state = node::released;
        free_pairs.push_back(c);
        nodes[p].child = -1;
        nodes[p].state = node::free_leaf;
    }
}

//////////////////////////////////////////////////////////////////////////
// tiles

void CUIModels::create_page()
{
    page& pg = pages.emplace_back();
    string64 name, mask_name;
    xr_sprintf(name, "$user$ui3d_page_%u", static_cast<u32>(pages.size() - 1));
    xr_sprintf(mask_name, "%s_mask", name);
    pg.name = name;
    pg.rt.create(name, page_size, page_size, DXGI_FORMAT_R8G8B8A8_UNORM);
    pg.mask.create(mask_name, page_size, page_size, DXGI_FORMAT_R8_UNORM);
    pg.nodes.push_back(node{.x = 0, .y = 0, .w = static_cast<u16>(page_size), .h = static_cast<u16>(page_size)});

    RImplementation.get_imm_context().cmd_list.ClearRT(pg.rt, {});
    RImplementation.get_imm_context().cmd_list.ClearRT(pg.mask, {1.f, 1.f, 1.f, 1.f});

    Msg("* [ui3d] atlas page %s created (%u x %u)", pg.name.c_str(), page_size, page_size);
}

CUIModels::tile* CUIModels::find(const u32 id)
{
    const u32 slot = id & 0xffffu;
    if (slot == 0 || slot > tiles.size())
        return nullptr;
    tile& t = tiles[slot - 1];
    return t.used && t.gen == (id >> 16) ? &t : nullptr;
}

const CUIModels::tile* CUIModels::find(const u32 id) const { return const_cast<CUIModels*>(this)->find(id); }

void CUIModels::clear_tile(const tile& t)
{
    const page& pg = pages[t.page];
    if (!t.has_pixels || !pg.rt->pSurface || !pg.mask->pSurface)
        return;

    const node& n = pg.nodes[t.node];
    const D3D11_BOX rect{n.x, n.y, 0, n.x + t.w, n.y + t.h, 1};
    const size_t count = size_t(t.w) * t.h;
    if (clear_colour.size() < count)
    {
        clear_colour.resize(count, 0);
        clear_mask.resize(count, 255);
    }

    auto* context = HW.get_context(CHW::IMM_CTX_ID);
    context->UpdateSubresource(pg.rt->pSurface, 0, &rect, clear_colour.data(), t.w * 4, 0);
    context->UpdateSubresource(pg.mask->pSurface, 0, &rect, clear_mask.data(), t.w, 0);
}

void CUIModels::release(const u32 slot)
{
    tile& t = tiles[slot - 1];
    if (t.key)
        keyed.erase(t.key);
    clear_tile(t);
    pages[t.page].free(t.node);
    const u16 gen = t.gen + 1;
    t = {};
    t.gen = gen;
    free_tiles.push_back(slot);
}

u32 CUIModels::evict_stale()
{
    // not drawn for 3 frames: scrolled out, hidden, or a closed dialog the GC has not collected yet
    u32 count = 0;
    for (u32 slot = 1; slot <= tiles.size(); ++slot)
    {
        const tile& t = tiles[slot - 1];
        if (t.used && Device.dwFrame - t.last_frame > 3)
        {
            release(slot);
            ++count;
        }
    }
    return count;
}

bool CUIModels::evict_cached(const u32 w, const u32 h, u32& page_id, s32& n)
{
    xr_vector<u32> cached;
    for (u32 slot = 1; slot <= tiles.size(); ++slot)
    {
        const tile& t = tiles[slot - 1];
        if (t.used && t.key && !t.refs)
            cached.push_back(slot);
    }
    if (cached.empty())
        return false;
    std::ranges::sort(cached, [this](const u32 a, const u32 b) { return tiles[a - 1].last_frame < tiles[b - 1].last_frame; });

    // one at a time: a freed cell only makes room on its own page, and merges with free neighbours
    u32 count = 0;
    bool done = false;
    for (const u32 slot : cached)
    {
        const u32 p = tiles[slot - 1].page;
        release(slot);
        ++count;
        n = pages[p].alloc(w, h);
        if (n >= 0)
        {
            page_id = p;
            done = true;
            break;
        }
    }
    stat_cache_evicted += count;
    Msg("* [ui3d] %u cached tiles evicted for a %u x %u tile%s", count, w, h, done ? "" : ": not enough");
    return done;
}

u32 CUIModels::tile_alloc(u32 w, u32 h)
{
    w = std::clamp(w, 1u, page_size);
    h = std::clamp(h, 1u, page_size);

    u32 page_id = 0;
    s32 n = -1;
    for (; page_id < pages.size(); ++page_id)
    {
        n = pages[page_id].alloc(w, h);
        if (n >= 0)
            break;
    }
    // past cache_pages, cached tiles give their room before a new page is made
    if (n < 0 && pages.size() >= cache_pages)
        evict_cached(w, h, page_id, n);
    if (n < 0 && pages.size() >= max_pages)
    {
        // full: make room from the tiles nobody draws any more
        if (const u32 evicted = evict_stale())
        {
            Msg("* [ui3d] atlas full: %u tiles not drawn for 3 frames evicted", evicted);
            for (page_id = 0; page_id < pages.size(); ++page_id)
            {
                n = pages[page_id].alloc(w, h);
                if (n >= 0)
                    break;
            }
        }
        if (n < 0)
        {
            static u32 logged_frame = 0;
            if (logged_frame != Device.dwFrame)
                Msg("! [ui3d] no space for a %u x %u tile: all %u atlas pages are full of tiles in use", w, h, max_pages);
            logged_frame = Device.dwFrame;
            return 0;
        }
    }
    if (n < 0)
    {
        create_page();
        page_id = static_cast<u32>(pages.size() - 1);
        n = pages[page_id].alloc(w, h);
        R_ASSERT(n >= 0);
    }

    u32 slot;
    if (!free_tiles.empty())
    {
        slot = free_tiles.back();
        free_tiles.pop_back();
    }
    else
    {
        tiles.emplace_back();
        slot = static_cast<u32>(tiles.size());
        R_ASSERT(slot <= 0xffffu);
    }

    tile& t = tiles[slot - 1];
    t.page = page_id;
    t.node = n;
    t.w = w;
    t.h = h;
    t.used = true;
    t.valid = false;
    t.last_frame = Device.dwFrame;
    return u32(t.gen) << 16 | slot;
}

u32 CUIModels::tile_shared(const u64 key, const u32 w, const u32 h)
{
    if (const auto it = keyed.find(key); it != keyed.end())
    {
        tile& t = tiles[it->second - 1];
        // the key holds the size: another size is a hash collision, that model gets its own tile
        if (t.w != std::clamp(w, 1u, page_size) || t.h != std::clamp(h, 1u, page_size))
            return tile_alloc(w, h);
        ++t.refs;
        ++stat_shared_hits;
        return u32(t.gen) << 16 | it->second;
    }

    const u32 id = tile_alloc(w, h);
    if (!id)
        return 0;
    ++stat_shared_misses;
    tile& t = tiles[(id & 0xffffu) - 1];
    t.key = key;
    t.refs = 1;
    keyed.emplace(key, id & 0xffffu);
    return id;
}

u32 CUIModels::tile_rekey(const u32 id, const u64 key)
{
    tile* t = find(id);
    if (!t)
        return 0;
    if (t->key == key)
        return id;

    const u32 slot = id & 0xffffu;
    if (key)
    {
        if (const auto it = keyed.find(key); it != keyed.end())
        {
            if (tiles[it->second - 1].refs)
                return 0;
            release(it->second);
        }
    }

    if (t->key)
        keyed.erase(t->key);
    // Any other holders resolve their own image key again before drawing.
    ++t->gen;
    t->key = key;
    t->refs = key ? 1u : 0u;
    t->valid = false;
    t->discard_on_free = false;
    if (key)
        keyed.emplace(key, slot);
    return u32(t->gen) << 16 | slot;
}

void CUIModels::tile_free(const u32 id, const bool keep_cached)
{
    tile* t = find(id);
    if (!t)
        return;
    // An obsolete image stays available to any remaining holders, then gives its rectangle back.
    if (t->key)
    {
        if (t->refs)
            --t->refs;
        t->discard_on_free |= !keep_cached;
        if (t->refs || !t->discard_on_free)
            return;
    }
    release(id & 0xffffu);
}

void CUIModels::stats(ui_model_stats& s) const
{
    s = {};
    s.renders = stat_renders;
    s.shared_hits = stat_shared_hits;
    s.shared_misses = stat_shared_misses;
    s.cache_evicted = stat_cache_evicted;
    s.pages = static_cast<u32>(pages.size());
    s.page_size = page_size;
    for (const tile& t : tiles)
    {
        if (!t.used)
            continue;
        ++s.tiles;
        if (t.key && !t.refs)
            ++s.cached;
    }
}

bool CUIModels::tile_texture(const u32 id, shared_str& texture, Frect& rect)
{
    tile* tp = find(id);
    if (!tp)
        return false;
    // a rig cvar changed (editor sliders, console): every tile renders again. Checked here, not only in render: static models render only
    // when their tile is invalid, so a check inside render alone never ran for them
    check_rig();
    tile& t = *tp;
    t.last_frame = Device.dwFrame;
    if (!t.valid)
        return false;
    const page& pg = pages[t.page];
    const node& n = pg.nodes[t.node];
    texture = pg.name;
    rect.set(static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.x + t.w), static_cast<float>(n.y + t.h));
    return true;
}

void CUIModels::invalidate_all()
{
    for (tile& t : tiles)
        t.valid = false;
}

void CUIModels::get_tiles(xr_vector<ui_model_tile_info>& out) const
{
    out.clear();
    for (u32 slot = 1; slot <= tiles.size(); ++slot)
    {
        const tile& t = tiles[slot - 1];
        if (!t.used)
            continue;
        const node& n = pages[t.page].nodes[t.node];
        ui_model_tile_info& i = out.emplace_back();
        i.id = u32(t.gen) << 16 | slot;
        i.page = t.page;
        i.rect.set(static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.x + t.w), static_cast<float>(n.y + t.h));
        i.cell.set(static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.x + n.w), static_cast<float>(n.y + n.h));
        i.key = t.key;
        i.refs = t.refs;
        i.last_frame = t.last_frame;
        i.valid = t.valid;
    }
}

u32 CUIModels::evict_all_cached()
{
    u32 count = 0;
    for (u32 slot = 1; slot <= tiles.size(); ++slot)
    {
        const tile& t = tiles[slot - 1];
        if (t.used && t.key && !t.refs)
        {
            release(slot);
            ++count;
        }
    }
    stat_cache_evicted += count;
    return count;
}

void CUIModels::imgui_page(const u32 page_id, const bool mask, const Fvector2& size, const Fvector2& uv0, const Fvector2& uv1, const bool nearest)
{
    if (page_id >= pages.size())
        return;
    const page& pg = pages[page_id];
    ID3DShaderResourceView* srv = (mask ? pg.mask : pg.rt)->pTexture->get_SRView();
    if (!srv)
        return;

    if (!imgui_premul_bs)
    {
        // the tile is premultiplied (hud_ui3d: ONE, INV_SRC_ALPHA)
        D3D11_BLEND_DESC desc{};
        desc.RenderTarget[0].BlendEnable = TRUE;
        desc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
        desc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        R_CHK(HW.pDevice->CreateBlendState(&desc, &imgui_premul_bs));
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImGuiPlatformIO& pio = ImGui::GetPlatformIO();

    // the mask (R8) is shown as it is (red), the colour premultiplied
    if (!mask)
    {
        dl->AddCallback(
            [](const ImDrawList*, const ImDrawCmd* cmd) {
                constexpr FLOAT bf[4]{};
                HW.get_context(CHW::IMM_CTX_ID)->OMSetBlendState(static_cast<ID3D11BlendState*>(cmd->UserCallbackData), bf, UINT(-1));
            },
            imgui_premul_bs);
    }
    if (nearest && pio.DrawCallback_SetSamplerNearest)
        dl->AddCallback(pio.DrawCallback_SetSamplerNearest, nullptr);

    ImGui::Image(srv, ImVec2{size.x, size.y}, ImVec2{uv0.x, uv0.y}, ImVec2{uv1.x, uv1.y});

    if (nearest && pio.DrawCallback_SetSamplerLinear)
        dl->AddCallback(pio.DrawCallback_SetSamplerLinear, nullptr);
    if (!mask)
    {
        dl->AddCallback(
            [](const ImDrawList*, const ImDrawCmd*) {
                if (ID3D11BlendState* bs = ImGui_ImplDX11_GetBlendState())
                {
                    constexpr FLOAT bf[4]{};
                    HW.get_context(CHW::IMM_CTX_ID)->OMSetBlendState(bs, bf, UINT(-1));
                }
            },
            nullptr);
    }
}

void CUIModels::imgui_rig()
{
    // the cvars of xrRender_console.cpp (r_ui3d_*): check_rig sees a change and renders every tile again
    ImGui::SliderInt("SSAA (r_ui3d_ssaa)", &ps_r_ui3d_ssaa, 1, 4);
    ImGui::SliderInt("SSAA small tiles (r_ui3d_ssaa_small)", &ps_r_ui3d_ssaa_small, 1, 4);
    ImGui::SliderFloat3("Key light direction", &ps_r_ui3d_key_dir.x, -1.f, 1.f);
    ImGui::ColorEdit3("Key light colour", &ps_r_ui3d_key_color.x, ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
    ImGui::SliderFloat3("Fill light direction", &ps_r_ui3d_fill_dir.x, -1.f, 1.f);
    ImGui::ColorEdit3("Fill light colour", &ps_r_ui3d_fill_color.x, ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
    ImGui::ColorEdit3("Ambient", &ps_r_ui3d_ambient.x, ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
    ImGui::SliderFloat("Exposure", &ps_r_ui3d_exposure, 0.1f, 8.f);
    ImGui::SliderFloat("Mip LOD bias (r_ui3d_mipbias)", &ps_r_ui3d_mipbias, -3.f, 3.f);
    ImGui::TextDisabled("Colours are linear; values over 1 are allowed (drag the numbers)");
}

void CUIModels::destroy()
{
    _RELEASE(imgui_premul_bs);
    s_light.destroy();
    s_resolve.destroy();
    rt_position.destroy();
    rt_albedo.destroy();
    rt_lit.destroy();
    rt_depth.destroy();
    pages.clear();
    tiles.clear();
    free_tiles.clear();
    keyed.clear();
    clear_colour.clear();
    clear_mask.clear();
    scratch_w = scratch_h = 0;
}

void CUIModels::ensure_scratch(const u32 w, const u32 h)
{
    if (w <= scratch_w && h <= scratch_h)
        return;

    // grow in steps of 256 px, never shrink
    u32 nw = std::min(max_scratch, std::max(scratch_w, (w + 255u) & ~255u));
    u32 nh = std::min(max_scratch, std::max(scratch_h, (h + 255u) & ~255u));
    // a wide tile then a tall one would grow it to a big square: past 1.5 x the budget, just this tile's size
    if (nw * nh > max_scratch_pixels + max_scratch_pixels / 2)
    {
        nw = std::min(max_scratch, (w + 255u) & ~255u);
        nh = std::min(max_scratch, (h + 255u) & ~255u);
    }

    rt_position.destroy();
    rt_albedo.destroy();
    rt_lit.destroy();
    rt_depth.destroy();

    rt_position.create("$user$ui3d_position", nw, nh, DXGI_FORMAT_R16G16B16A16_FLOAT);
    rt_albedo.create("$user$ui3d_albedo", nw, nh, DXGI_FORMAT_R8G8B8A8_UNORM);
    rt_lit.create("$user$ui3d_lit", nw, nh, DXGI_FORMAT_R8G8B8A8_UNORM); // tonemapped sRGB, premultiplied
    rt_depth.create("$user$ui3d_depth", nw, nh, DXGI_FORMAT_R24G8_TYPELESS);

    scratch_w = nw;
    scratch_h = nh;

    Msg("* [ui3d] scratch targets %u x %u", nw, nh);
}

void CUIModels::check_rig()
{
    const rig_state now{ps_r_ui3d_ssaa, ps_r_ui3d_ssaa_small, ps_r_ui3d_key_dir, ps_r_ui3d_key_color, ps_r_ui3d_fill_dir, ps_r_ui3d_fill_color, ps_r_ui3d_ambient, ps_r_ui3d_exposure, ps_r_ui3d_mipbias};
    if (std::memcmp(&now, &rig, sizeof(rig)) != 0)
    {
        rig = now;
        invalidate_all();
    }
}

//////////////////////////////////////////////////////////////////////////
// render

void CUIModels::render(const u32 id, const ui_model_view& view, IUIModelSource& source)
{
    tile* tp = find(id);
    if (!tp)
        return;

    ZoneScoped;

    check_rig();

    tile& t = *tp;
    t.last_frame = Device.dwFrame;
    ++stat_renders;

    u32 ss = static_cast<u32>(std::clamp(ps_r_ui3d_ssaa, 1, 4));
    if (std::max(t.w, t.h) <= small_tile)
        ss = std::max(ss, static_cast<u32>(std::clamp(ps_r_ui3d_ssaa_small, 1, 4)));
    while (ss > 1 && (t.w * ss > max_scratch || t.h * ss > max_scratch || t.w * ss * t.h * ss > max_scratch_pixels))
        --ss;
    const u32 sw = std::min(t.w * ss, max_scratch);
    const u32 sh = std::min(t.h * ss, max_scratch);

    ensure_scratch(sw, sh);
    if (!s_light)
    {
        s_light.create("ui3d_light");
        s_resolve.create("ui3d_resolve");
    }

    auto& dsgraph = RImplementation.get_imm_context();
    auto& cmd_list = dsgraph.cmd_list;
    CRenderTarget* T = RImplementation.Target;
    ID3D11DeviceContext* ctx = HW.get_context(CHW::IMM_CTX_ID);

    PIX_EVENT_CTX(cmd_list, ui3d_model);

    // UI state, restored at the end
    ID3DRenderTargetView* saved_rt[3]{cmd_list.get_RT(0), cmd_list.get_RT(1), cmd_list.get_RT(2)};
    ID3DDepthStencilView* saved_zb = cmd_list.get_ZB();
    const u32 saved_w = T->get_width(cmd_list), saved_h = T->get_height(cmd_list);
    UINT n_vp = 1;
    D3D11_VIEWPORT saved_vp{};
    ctx->RSGetViewports(&n_vp, &saved_vp);
    UINT n_sc = 1;
    D3D11_RECT saved_sc{};
    ctx->RSGetScissorRects(&n_sc, &saved_sc);
    const bool sc_override = cmd_list.StateManager.IsScissorOverridden();
    const BOOL sc_value = cmd_list.StateManager.GetScissorOverrideValue();
    cmd_list.StateManager.OverrideScissoring(true, FALSE);

    // both priorities in the normal phase: the context may be left in another state by the scene (dsgraph build: add_leafs_dynamic)
    const u32 saved_phase = dsgraph.phase;
    const bool saved_pmask[2]{dsgraph.pmask[0], dsgraph.pmask[1]}, saved_pmask_wmark = dsgraph.pmask_wmark;
    dsgraph.phase = CRender::PHASE_NORMAL;
    dsgraph.r_pmask(true, true);

    // the tile camera (shader constants read Device: eye position, inverse view, ...)
    const Fmatrix saved_view = Device.mView, saved_project = Device.mProject, saved_full = Device.mFullTransform, saved_inv_view = Device.mInvView;
    const Fvector saved_pos = Device.vCameraPosition, saved_dir = Device.vCameraDirection, saved_top = Device.vCameraTop, saved_right = Device.vCameraRight;
    const Fvector3 saved_jitter = ps_r_taa_jitter;
    const Fvector2 saved_jitter_full = ps_r_taa_jitter_full;

    Device.mView = view.view;
    Device.mProject = view.project;
    Device.mFullTransform.mul(view.project, view.view);
    Device.mInvView.invert(view.view);
    Device.vCameraPosition = Device.mInvView.c;
    Device.vCameraDirection = Device.mInvView.k;
    Device.vCameraTop = Device.mInvView.j;
    Device.vCameraRight = Device.mInvView.i;
    cmd_list.set_xform_view(Device.mView);
    cmd_list.set_xform_project(Device.mProject);
    ps_r_taa_jitter.set(0.f, 0.f, -1.f);
    ps_r_taa_jitter_full.set(0.f, 0.f);

    active = true;
    {
        // ortho: z_ndc = (z - zn) / (zf - zn) (build_projection_ortho: _33 = 1 / (zf - zn), _43 = zn / (zn - zf)); perspective: the pixel shader
        // takes the view z from w
        const Fmatrix& p = view.project;
        const float range = view.ortho ? 1.f / p._33 : 0.f;
        s_mode.set(1.f, view.ortho ? 1.f : 0.f, 0.f, 0.f);
        s_proj.set(1.f / p._11, 1.f / p._22, view.ortho ? -p._43 * range : 0.f, range);
        s_ground = view.ground;
    }
    SSManager.SetUI3DMode(true); // textures with the tiles' own mip LOD bias (r_ui3d_mipbias)

    // 1. G-buffer
    {
        PIX_EVENT_CTX(cmd_list, ui3d_gbuffer);
        T->u_setrt(cmd_list, sw, sh, rt_position->pRT, rt_albedo->pRT, nullptr, rt_depth->pZRT[CHW::IMM_CTX_ID]);
        set_viewport(cmd_list, 0, 0, sw, sh);
        cmd_list.ClearRT(rt_position, {});
        cmd_list.ClearRT(rt_albedo, {});
        cmd_list.ClearZB(rt_depth, 1.f);

        dsgraph.marker++;
        source.ui_model_add_visuals();
        dsgraph.r_dsgraph_render_ui(0);
    }

    // 2. light
    {
        PIX_EVENT_CTX(cmd_list, ui3d_light);
        T->u_setrt(cmd_list, sw, sh, rt_lit->pRT, nullptr, nullptr, nullptr);
        set_viewport(cmd_list, 0, 0, sw, sh);
        cmd_list.set_CullMode(CULL_NONE);
        cmd_list.set_Stencil(FALSE);
        cmd_list.set_Element(s_light->E[0]);

        const Fvector3 key = dir_or(ps_r_ui3d_key_dir, Fvector3{0.45f, -0.55f, 0.7f});
        const Fvector3 fill = dir_or(ps_r_ui3d_fill_dir, Fvector3{-0.75f, 0.1f, 0.65f});
        cmd_list.set_c("ui3d_tile", static_cast<float>(sw) / scratch_w, static_cast<float>(sh) / scratch_h, 1.f / scratch_w, 1.f / scratch_h);
        cmd_list.set_c("ui3d_proj", view.ortho ? 1.f : 0.f, view.tan_half_fov_x, view.tan_half_fov_y, 0.f);
        cmd_list.set_c("ui3d_l0_dir", key.x, key.y, key.z, 0.f);
        cmd_list.set_c("ui3d_l0_color", ps_r_ui3d_key_color.x, ps_r_ui3d_key_color.y, ps_r_ui3d_key_color.z, 0.f);
        cmd_list.set_c("ui3d_l1_dir", fill.x, fill.y, fill.z, 0.f);
        cmd_list.set_c("ui3d_l1_color", ps_r_ui3d_fill_color.x, ps_r_ui3d_fill_color.y, ps_r_ui3d_fill_color.z, 0.f);
        cmd_list.set_c("ui3d_ambient", ps_r_ui3d_ambient.x, ps_r_ui3d_ambient.y, ps_r_ui3d_ambient.z, ps_r_ui3d_exposure);
        // BRDF inputs of the scene's lights: unit colour (the rig colours are applied in the shader), specular as for a white light
        cmd_list.set_c("Ldynamic_color", 1.f, 1.f, 1.f, u_diffuse2s(1.f, 1.f, 1.f));

        T->DrawScreenTriangle(cmd_list);
    }

    // 3. forward: priority 1 and strict sorted over the lit colour
    {
        PIX_EVENT_CTX(cmd_list, ui3d_forward);
        T->u_setrt(cmd_list, sw, sh, rt_lit->pRT, nullptr, nullptr, rt_depth->pZRT[CHW::IMM_CTX_ID]);
        set_viewport(cmd_list, 0, 0, sw, sh);
        dsgraph.r_dsgraph_render_ui(1);
        dsgraph.r_dsgraph_render_ui_sorted_emissive();
    }

    // 4. resolve into the atlas page
    {
        PIX_EVENT_CTX(cmd_list, ui3d_resolve);
        const page& pg = pages[t.page];
        const node& n = pg.nodes[t.node];
        // colour and the outline mask (w: its search radius in tile pixels; 0: not wanted, written as "far")
        T->u_setrt(cmd_list, page_size, page_size, pg.rt->pRT, pg.mask->pRT, nullptr, nullptr);
        set_viewport(cmd_list, n.x, n.y, t.w, t.h);
        cmd_list.set_CullMode(CULL_NONE);
        cmd_list.set_Stencil(FALSE);
        cmd_list.set_Element(s_resolve->E[0]);
        cmd_list.set_c("ui3d_resolve", static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(ss), view.outline_mask ? ui_model_outline_max : 0.f);
        // the tile's size in supersampled pixels: the outline search stays inside it (the scratch targets past it keep older tiles' colour)
        cmd_list.set_c("ui3d_resolve_size", static_cast<float>(t.w * ss), static_cast<float>(t.h * ss), 0.f, 0.f);
        T->DrawScreenTriangle(cmd_list);
    }

    active = false;
    SSManager.SetUI3DMode(false);

    dsgraph.phase = saved_phase;
    dsgraph.r_pmask(saved_pmask[0], saved_pmask[1], saved_pmask_wmark);

    // restore
    Device.mView = saved_view;
    Device.mProject = saved_project;
    Device.mFullTransform = saved_full;
    Device.mInvView = saved_inv_view;
    Device.vCameraPosition = saved_pos;
    Device.vCameraDirection = saved_dir;
    Device.vCameraTop = saved_top;
    Device.vCameraRight = saved_right;
    cmd_list.set_xform_view(Device.mView);
    cmd_list.set_xform_project(Device.mProject);
    ps_r_taa_jitter = saved_jitter;
    ps_r_taa_jitter_full = saved_jitter_full;

    cmd_list.unbind_textures();
    T->u_setrt(cmd_list, saved_w, saved_h, saved_rt[0], saved_rt[1], saved_rt[2], saved_zb);
    if (n_vp)
        ctx->RSSetViewports(1, &saved_vp);
    if (sc_override)
    {
        cmd_list.StateManager.OverrideScissoring(true, sc_value);
        if (n_sc)
            ctx->RSSetScissorRects(1, &saved_sc);
    }
    else
        cmd_list.StateManager.OverrideScissoring(false);

    t.valid = true;
    t.has_pixels = true;
}
