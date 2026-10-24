#include "stdafx.h"

#include "imgui.h"
#include <format>
#include "embedded_editor_ui3d.h"
#include "../ui/UIModel.h"
#include "../ui/UICellItem.h"

extern BOOL g_ui3d_cell_icons;
extern float g_ui3d_cell_icons_scale;

namespace
{
ImVec4 to_imgui(const u32 argb)
{
    return ImVec4{color_get_R(argb) / 255.f, color_get_G(argb) / 255.f, color_get_B(argb) / 255.f, color_get_A(argb) / 255.f};
}

u32 from_imgui(const ImVec4& c)
{
    const auto b = [](const float v) { return static_cast<u32>(std::clamp(iFloor(v * 255.f + 0.5f), 0, 255)); };
    return color_argb(b(c.w), b(c.x), b(c.y), b(c.z));
}

bool model_alive(const CUIModel* m)
{
    const auto& live = CUIModel::Live();
    return m && std::find(live.begin(), live.end(), m) != live.end();
}

// a model's name in lists: its section, else its visual
xr_string model_label(const CUIModel& m)
{
    if (m.Section().size())
        return m.Section().c_str();
    const shared_str v = m.VisualName();
    return v.size() ? v.c_str() : "<no visual>";
}

const ui_model_tile_info* find_tile(const xr_vector<ui_model_tile_info>& tiles, const u32 id)
{
    for (const auto& t : tiles)
        if (t.id == id)
            return &t;
    return nullptr;
}

xr_string cell_icons_lines(const ui3d_cell_icons_settings& c)
{
    xr_string s = "[ui3d_cell_icons]\n";
    string256 line;
    xr_sprintf(line, "enabled = %s\nenabled_for_weapons = %s\nenabled_for_ammo = %s\ntilt = %g\n", c.enabled ? "true" : "false", c.weapons ? "true" : "false",
               c.ammo ? "true" : "false", c.tilt);
    s += line;
    const auto outline = [&](LPCSTR name, const ui3d_cell_icons_settings::outline& o) {
        if (!o.set)
            return;
        xr_sprintf(line, "%s = %u, %u, %u, %u, %g, %g\n", name, color_get_R(o.color), color_get_G(o.color), color_get_B(o.color), color_get_A(o.color), o.width, o.softness);
        s += line;
    };
    outline("outline_default", c.def);
    for (u32 i = 0; i < std::size(c.outlines); ++i)
        outline(ui3d_cell_icons_settings::outline_names[i], c.outlines[i]);
    return s;
}
} // namespace

void CImGuiUI3dWnd::Render()
{
    if (!RenderBegin())
    {
        RenderEnd();
        return;
    }

    if (!model_alive(m_selected))
        m_selected = nullptr;
    if (m_follow_hovered)
        if (CUIModel* h = CUIModel::Hovered())
            m_selected = h;

    if (ImGui::BeginTabBar("##ui3d_tabs"))
    {
        if (ImGui::BeginTabItem("Atlas"))
        {
            RenderAtlas();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Icon"))
        {
            RenderIcon();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Settings"))
        {
            RenderSettings();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    RenderEnd();
}

void CImGuiUI3dWnd::RenderAtlas()
{
    ui_model_stats s;
    ::Render->ui_model_get_stats(s);
    ImGui::Text("Pages: %u (%u x %u)   tiles: %u (cached, nobody holds them: %u)   models alive: %u", s.pages, s.page_size, s.page_size, s.tiles, s.cached,
                static_cast<u32>(CUIModel::Live().size()));
    ImGui::Text("Renders: %u   shared tiles found: %u, made: %u   cached evicted: %u", s.renders, s.shared_hits, s.shared_misses, s.cache_evicted);

    if (ImGui::Button("Render all again"))
        ::Render->ui_model_invalidate_all();
    ImGui::SameLine();
    if (ImGui::Button("Free cached tiles"))
    {
        string128 msg;
        xr_sprintf(msg, "%u cached tiles freed", ::Render->ui_model_evict_cached());
        m_status = msg;
    }
    ImGui::SameLine();
    bool cache = !!g_ui3d_tile_cache;
    if (ImGui::Checkbox("Shared tile cache (ui3d_tile_cache)", &cache))
        g_ui3d_tile_cache = cache;
    if (!m_status.empty())
        ImGui::TextDisabled("%s", m_status.c_str());

    if (!s.pages)
    {
        ImGui::TextDisabled("No atlas pages yet: open a window with 3D models (the inventory)");
        return;
    }

    m_page = std::clamp(m_page, 0, static_cast<int>(s.pages) - 1);
    ImGui::SetNextItemWidth(160.f);
    ImGui::SliderInt("Page", &m_page, 0, static_cast<int>(s.pages) - 1);
    ImGui::SameLine();
    ImGui::Checkbox("Outline mask", &m_mask);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(160.f);
    ImGui::SliderFloat("Zoom", &m_zoom, 0.1f, 4.f, "%.2f", ImGuiSliderFlags_Logarithmic);
    ImGui::SameLine();
    ImGui::ColorEdit4("Background", &m_background.x, ImGuiColorEditFlags_NoInputs);

    constexpr ImU32 col_shared = IM_COL32(80, 220, 100, 255), col_cached = IM_COL32(150, 150, 150, 255), col_own = IM_COL32(240, 200, 60, 255),
                    col_empty = IM_COL32(230, 70, 60, 255), col_selected = IM_COL32(255, 255, 255, 255);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col_shared), "shared");
    ImGui::SameLine();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col_cached), "cached");
    ImGui::SameLine();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col_own), "own (moving, animated, particles)");
    ImGui::SameLine();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col_empty), "no image yet");
    ImGui::SameLine();
    ImGui::TextDisabled("(hover a tile for its models, click selects it)");

    xr_vector<ui_model_tile_info> tiles;
    ::Render->ui_model_get_tiles(tiles);

    // NoMove: a press on the page must not drag the editor window
    ImGui::BeginChild("##ui3d_atlas", ImVec2{0.f, 0.f}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoMove);
    {
        const float side = static_cast<float>(s.page_size) * m_zoom;
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, ImVec2{p0.x + side, p0.y + side}, ImGui::ColorConvertFloat4ToU32(m_background));
        ::Render->ui_model_imgui_page(static_cast<u32>(m_page), m_mask, Fvector2{side, side}, Fvector2{0.f, 0.f}, Fvector2{1.f, 1.f}, m_zoom >= 1.f);

        // the image has no id: hover/click of it is unreliable (the press goes to the window), a real item over the page takes them
        ImGui::SetCursorScreenPos(p0);
        ImGui::InvisibleButton("##ui3d_atlas_page", ImVec2{side, side});
        const bool image_hovered = ImGui::IsItemHovered();
        const bool image_clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
        const ImVec2 mouse = ImGui::GetIO().MousePos;

        const u32 selected_tile = m_selected ? m_selected->tile() : 0;
        const ui_model_tile_info* hot = nullptr;
        for (const auto& t : tiles)
        {
            if (t.page != static_cast<u32>(m_page))
                continue;
            const ImVec2 a{p0.x + t.rect.x1 * m_zoom, p0.y + t.rect.y1 * m_zoom}, b{p0.x + t.rect.x2 * m_zoom, p0.y + t.rect.y2 * m_zoom};
            const ImU32 col = !t.valid ? col_empty : !t.key ? col_own : t.refs ? col_shared : col_cached;
            const bool sel = selected_tile && t.id == selected_tile;
            dl->AddRect(a, b, sel ? col_selected : col, 0.f, 0, sel ? 3.f : 1.f);
            if (image_hovered && mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y)
                hot = &t;
        }

        if (hot)
        {
            const ImVec2 a{p0.x + hot->rect.x1 * m_zoom, p0.y + hot->rect.y1 * m_zoom}, b{p0.x + hot->rect.x2 * m_zoom, p0.y + hot->rect.y2 * m_zoom};
            dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 40));

            CUIModel* first = nullptr;
            ImGui::BeginTooltip();
            ImGui::Text("tile %u: %.0f x %.0f at %.0f, %.0f (cell %.0f x %.0f)", hot->id & 0xffffu, hot->rect.width(), hot->rect.height(), hot->rect.x1, hot->rect.y1,
                        hot->cell.width(), hot->cell.height());
            if (hot->key)
                ImGui::Text("shared, key %016llx, held by %u model(s)%s", hot->key, hot->refs, hot->refs ? "" : " (cached)");
            else
                ImGui::TextUnformatted("own tile of one model (rendered every frame or not shareable)");
            ImGui::Text("%s, drawn %u frame(s) ago", hot->valid ? "has an image" : "no image yet", Device.dwFrame - hot->last_frame);
            for (CUIModel* m : CUIModel::Live())
            {
                if (m->tile() != hot->id)
                    continue;
                if (!first)
                    first = m;
                ImGui::BulletText("%s", model_label(*m).c_str());
            }
            if (!first)
                ImGui::TextDisabled("no live model holds this tile, nothing to select");
            ImGui::EndTooltip();

            if (first && image_clicked)
            {
                m_selected = first;
                m_follow_hovered = false;
            }
        }
    }
    ImGui::EndChild();
}

void CImGuiUI3dWnd::RenderIcon()
{
    ImGui::Checkbox("Follow the hovered inventory cell", &m_follow_hovered);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Hover an item in the inventory while the editor is not active (Main: Active off), then edit it here");

    // the models alive
    ImGui::SetNextItemWidth(240.f);
    ImGui::InputTextWithHint("##ui3d_filter", "Filter by section / visual...", m_filter, sizeof(m_filter));
    ImGui::SameLine();
    ImGui::TextDisabled("%u models alive", static_cast<u32>(CUIModel::Live().size()));
    if (ImGui::BeginChild("##ui3d_models", ImVec2{0.f, 140.f}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY))
    {
        for (CUIModel* m : CUIModel::Live())
        {
            const xr_string label = model_label(*m);
            if (m_filter[0] && !strstr(label.c_str(), m_filter))
                continue;
            string256 item;
            xr_sprintf(item, "%s   [%u x %u%s%s]##%p", label.c_str(), m->TileWidth(), m->TileHeight(), m->TileImageKey() ? ", shared" : "",
                       m->IsDynamicModel() ? ", every frame" : "", static_cast<void*>(m));
            if (ImGui::Selectable(item, m == m_selected))
            {
                m_selected = m;
                m_follow_hovered = false;
            }
        }
    }
    ImGui::EndChild();

    if (!m_selected)
    {
        ImGui::TextDisabled("No model selected: hover an inventory cell, pick one above or click a tile in the atlas");
        return;
    }

    CUIModel& m = *m_selected;
    const shared_str& section = m.Section();
    ImGui::SeparatorText(model_label(m).c_str());
    ImGui::Text("visual: %s", m.VisualName().c_str());
    ImGui::Text("tile %u: %u x %u, %s%s%s", m.tile() & 0xffffu, m.TileWidth(), m.TileHeight(), m.TileImageKey() ? "shared" : "own", m.IsDynamicModel() ? ", rendered every frame" : "",
                m.IsParticles() ? (m.IsAnomaly() ? ", anomaly" : ", particles") : "");

    // the model's tile, magnified
    xr_vector<ui_model_tile_info> tiles;
    ::Render->ui_model_get_tiles(tiles);
    ui_model_stats s;
    ::Render->ui_model_get_stats(s);
    if (const ui_model_tile_info* t = find_tile(tiles, m.tile()); t && t->valid && s.page_size)
    {
        ImGui::SetNextItemWidth(160.f);
        ImGui::SliderFloat("Preview zoom", &m_preview_zoom, 1.f, 6.f, "%.1f");
        const float ps = static_cast<float>(s.page_size);
        const Fvector2 uv0{t->rect.x1 / ps, t->rect.y1 / ps}, uv1{t->rect.x2 / ps, t->rect.y2 / ps};
        const Fvector2 size{t->rect.width() * m_preview_zoom, t->rect.height() * m_preview_zoom};
        for (const bool mask : {false, true})
        {
            const ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddRectFilled(p0, ImVec2{p0.x + size.x, p0.y + size.y}, ImGui::ColorConvertFloat4ToU32(m_background));
            ::Render->ui_model_imgui_page(t->page, mask, size, uv0, uv1, true);
            if (!mask)
                ImGui::SameLine();
        }
    }
    else
        ImGui::TextDisabled("The tile has no image (not drawn yet)");

    if (!section.size())
    {
        ImGui::TextDisabled("Not made from a section: no config fixes for it");
        return;
    }

    // orientation and size: a fix of the section (the inventory cells of the section make their models again)
    ImGui::SeparatorText("Icon fix of the section");
    const bool fixed_rotation = !!pSettings->line_exist(section, "ui3d_icon_rotation");
    if (fixed_rotation)
        ImGui::TextColored(ImVec4{1.f, 0.8f, 0.3f, 1.f}, "ui3d_icon_rotation is set: a fixed rotation, the turn goes on top of it, the up axis is not used");

    const auto store_turn = [&] {
        ui3d_icon_fix& f = ui3d_icon_fixes::edit(section);
        f.turn_set = true;
        f.turn = m.GetIconTurn();
        ui3d_icon_fixes::changed();
    };

    ImGui::TextUnformatted("Turn around the screen's axes:");
    constexpr LPCSTR axis_names[3]{"X (right)", "Y (up)", "Z (into the screen)"};
    constexpr float steps[4]{-90.f, -45.f, 45.f, 90.f};
    for (int axis = 0; axis < 3; ++axis)
    {
        ImGui::PushID(axis);
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%-20s", axis_names[axis]);
        for (const float step : steps)
        {
            ImGui::SameLine();
            string16 b;
            xr_sprintf(b, "%+g", step);
            if (ImGui::Button(b))
            {
                m.TurnIcon(axis, step);
                store_turn();
            }
        }
        ImGui::PopID();
    }

    Fvector pos = ui3d_icon_fixes::position(section);
    if (ImGui::DragFloat3("ui3d_icon_position", &pos.x, 0.0001f, 0.f, 0.f, "%.4f"))
    {
        ui3d_icon_fix& f = ui3d_icon_fixes::edit(section);
        f.position_set = true;
        f.position.set(pos);
        m.SetPosition(pos);
        ui3d_icon_fixes::changed();
    }

    Fvector turn = m.GetIconTurn();
    if (ImGui::DragFloat3("ui3d_icon_turn (HPB)", &turn.x, 1.f, -180.f, 180.f, "%.1f"))
    {
        m.SetIconTurn(turn);
        store_turn();
    }

    float scale = ui3d_icon_fixes::scale(section);
    if (ImGui::DragFloat("ui3d_icon_scale", &scale, 0.01f, 0.05f, 10.f, "%.2f"))
    {
        ui3d_icon_fix& f = ui3d_icon_fixes::edit(section);
        f.scale_set = true;
        f.scale = scale;
        m.SetScale(scale);
        ui3d_icon_fixes::changed();
    }

    float cell_scale = ui3d_icon_fixes::cell_scale(section);
    if (ImGui::DragFloat("ui3d_cell_scale (cells only)", &cell_scale, 0.01f, 0.05f, 10.f, "%.2f"))
    {
        ui3d_icon_fix& f = ui3d_icon_fixes::edit(section);
        f.cell_scale_set = true;
        f.cell_scale = cell_scale;
        ui3d_icon_fixes::changed();
    }

    int up = ui3d_icon_fixes::up_axis(section) + 1;
    if (ImGui::Combo("ui3d_icon_up_axis", &up, "by size\0x\0y\0z\0"))
    {
        ui3d_icon_fix& f = ui3d_icon_fixes::edit(section);
        f.up_axis_set = true;
        f.up_axis = up - 1;
        ui3d_icon_fixes::changed();
    }

    if (const ui3d_icon_fix* f = ui3d_icon_fixes::find(section); f && !f->empty())
    {
        const xr_string lines = ui3d_icon_fixes::lines(section, *f);
        ImGui::InputTextMultiline("##ui3d_lines", const_cast<char*>(lines.c_str()), lines.size() + 1, ImVec2{-1.f, ImGui::GetTextLineHeight() * 6.f}, ImGuiInputTextFlags_ReadOnly);
        if (ImGui::Button("Copy lines"))
            ImGui::SetClipboardText(lines.c_str());
        ImGui::SameLine();
        if (ImGui::Button("Remove the fix"))
        {
            ui3d_icon_fixes::remove(section);
            // back to the config's own values on this model too (not a cell: no rebuild)
            m.SetPosition(ui3d_icon_fixes::position(section));
            m.SetIconTurn(ui3d_icon_fixes::turn_deg(section));
            m.SetScale(ui3d_icon_fixes::scale(section));
        }
    }
    else
        ImGui::TextDisabled("No fix for [%s]: the config's values", section.c_str());

    // every fix of the session
    ImGui::SeparatorText("Fixes of this session");
    auto& all = ui3d_icon_fixes::all();
    string_path path{};
    if (ImGui::Button("Save to file"))
        m_status = ui3d_icon_fixes::save(path) ? xr_string{"saved: "} + path : xr_string{"! not written: "} + path;
    ImGui::SameLine();
    if (ImGui::Button("Load from file"))
        m_status = ui3d_icon_fixes::load(path) ? xr_string{"loaded: "} + path : xr_string{"! no file: "} + path;
    ImGui::SameLine();
    if (ImGui::Button("Copy all"))
    {
        xr_string text;
        for (const auto& [sect, fix] : all)
            if (!fix.empty())
                text += ui3d_icon_fixes::lines(sect, fix);
        ImGui::SetClipboardText(text.c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear all"))
        ui3d_icon_fixes::clear();
    if (!m_status.empty())
        ImGui::TextDisabled("%s", m_status.c_str());

    for (const auto& [sect, fix] : all)
    {
        if (fix.empty())
            continue;
        if (ImGui::Selectable(sect.c_str(), sect == section))
        {
            // a live model of that section
            for (CUIModel* other : CUIModel::Live())
                if (other->Section() == sect)
                {
                    m_selected = other;
                    m_follow_hovered = false;
                    break;
                }
        }
    }
}

void CImGuiUI3dWnd::RenderSettings()
{
    if (ImGui::CollapsingHeader("Inventory cell icons", ImGuiTreeNodeFlags_DefaultOpen))
    {
        bool on = !!g_ui3d_cell_icons;
        if (ImGui::Checkbox("3D icons (console ui3d_cell_icons)", &on))
            g_ui3d_cell_icons = on;
        ImGui::SetNextItemWidth(200.f);
        ImGui::SliderFloat("Size in the cell (ui3d_cell_icons_scale)", &g_ui3d_cell_icons_scale, 0.25f, 4.f, "%.2f");

        ui3d_cell_icons_settings& c = ui3d_cell_icons();
        ImGui::SeparatorText("[ui3d_cell_icons]");
        ImGui::Checkbox("enabled for weapons", &c.weapons);
        ImGui::SameLine();
        ImGui::Checkbox("enabled for ammo", &c.ammo);
        ImGui::SameLine();
        ImGui::Checkbox("enabled for everything else", &c.enabled);
        ImGui::SetNextItemWidth(200.f);
        if (ImGui::SliderFloat("tilt (degrees)", &c.tilt, 0.f, 45.f, "%.1f"))
            ui3d_icon_fixes::changed();

        const auto outline = [](LPCSTR name, ui3d_cell_icons_settings::outline& o, const bool optional) {
            ImGui::PushID(name);
            if (optional)
            {
                ImGui::Checkbox("##set", &o.set);
                ImGui::SameLine();
            }
            ImGui::BeginDisabled(!o.set);
            ImVec4 col = to_imgui(o.color);
            if (ImGui::ColorEdit4("##col", &col.x, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar))
                o.color = from_imgui(col);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(110.f);
            ImGui::SliderFloat("##width", &o.width, 0.f, ui_model_outline_max, "width %.1f");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(110.f);
            ImGui::SliderFloat("##soft", &o.softness, 0.f, ui_model_outline_max, "soft %.1f");
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextUnformatted(name);
            ImGui::PopID();
        };
        outline("outline_default", c.def, false);
        for (u32 i = 0; i < std::size(c.outlines); ++i)
            outline(ui3d_cell_icons_settings::outline_names[i], c.outlines[i], true);
        ImGui::TextDisabled("A state without its own outline uses the default one");

        if (ImGui::Button("Copy [ui3d_cell_icons]"))
            ImGui::SetClipboardText(cell_icons_lines(c).c_str());
    }

    if (ImGui::CollapsingHeader("3D models in UI"))
    {
        int projection = static_cast<int>(g_ui3d_projection);
        if (ImGui::Combo("Projection (ui3d_projection)", &projection, "model's own\0ortho\0perspective\0"))
            g_ui3d_projection = static_cast<u32>(projection);
        ImGui::SliderInt("Still models rendered per frame (ui3d_static_per_frame)", &g_ui3d_static_per_frame, 1, 256);
        bool debug = !!m_b3dStaticDebug;
        if (ImGui::Checkbox("Free mouse rotation, logged (g_3d_static_debug)", &debug))
            m_b3dStaticDebug = debug;
    }

    if (ImGui::CollapsingHeader("Light rig and supersampling"))
        ::Render->ui_model_imgui_rig();
}
