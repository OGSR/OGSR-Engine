#include "stdAfx.h"
#include "embedded_editor_ui.h"
#include "embedded_editor_helper.h"
#include "imgui_internal.h"
#include "../../xr_3da/device.h"
#include "ui_base.h"
#include "string_table.h"

CUIDebuggable::~CUIDebuggable() { UnregisterDebuggable(); }

void CUIDebuggable::RegisterDebuggable() { UI().Debugger().Register(this); }

void CUIDebuggable::UnregisterDebuggable() { UI().Debugger().Unregister(this); }

void CUIDebugger::Register(CUIDebuggable* debuggable)
{
    m_root_windows.emplace_back(debuggable);
}

void CUIDebugger::Unregister(CUIDebuggable* debuggable)
{
    const auto it = std::find(m_root_windows.begin(), m_root_windows.end(), debuggable);
    if (it != m_root_windows.end())
        m_root_windows.erase(it);
}

void CUIDebugger::SetSelected(CUIDebuggable* debuggable)
{
    m_state.selected = debuggable;
    m_state.newSelected = debuggable;
}

void CUIDebugger::AddRect(const Fvector2& lt, const Fvector2& rb, u32 color, bool highlighted) { m_rects.push_back({lt, rb, color, highlighted}); }

void CUIDebugger::DrawRects(const ImVec2& view_min, const ImVec2& view_max)
{
    if (!m_rects.empty() && Device.dwWidth && Device.dwHeight)
    {
        const ImVec2 scale{(view_max.x - view_min.x) / static_cast<float>(Device.dwWidth), (view_max.y - view_min.y) / static_cast<float>(Device.dwHeight)};
        const auto to_view = [&](const Fvector2& p) { return ImVec2{view_min.x + p.x * scale.x, view_min.y + p.y * scale.y}; };

        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        draw_list->PushClipRect(view_min, view_max, true);

        // plain rects first, the hovered one on top of them
        for (const auto& r : m_rects)
            if (!r.highlighted)
                draw_list->AddRect(to_view(r.lt), to_view(r.rb), r.color);
        for (const auto& r : m_rects)
            if (r.highlighted)
                draw_list->AddRect(to_view(r.lt), to_view(r.rb), r.color, 0.f, 0, 2.f);

        draw_list->PopClipRect();
    }

    m_rects.clear();
}

CUIDebugger::CUIDebugger()
{
    ImGui::SetAllocatorFunctions([](size_t size, void* /*user_data*/) { return xr_malloc(size); }, [](void* ptr, void* /*user_data*/) { xr_free(ptr); });
    // ImGui::SetCurrentContext(Device.editor().GetImGuiContext());
}

void CImGuiUIEditorWnd::Render()
{
    if (!RenderBegin())
    {
        RenderEnd();
        return;
    }

    // a reference, not a copy: a static copy froze m_root_windows at the first frame (dangling pointers once
    // those windows die, new ones never shown) and the checkboxes below changed only the copy's state
    auto& m_debugger = UI().Debugger();

    ImGui::Checkbox("Draw rects", &m_debugger.m_state.drawWndRects);
    ImGui::BeginDisabled(!m_debugger.m_state.drawWndRects);
    ImGui::Checkbox("Colored rects", &m_debugger.m_state.coloredRects);
    ImGui::EndDisabled();

    constexpr ImGuiTableFlags flags =
        ImGuiTableFlags_Resizable | ImGuiTableFlags_Reorderable | ImGuiTableFlags_BordersInner | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY;

    if (ImGui::BeginTable("Tree and properties", 2, flags))
    {
        ImGui::TableSetupColumn("Tree");
        ImGui::TableSetupColumn("Selected element properties", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        ImGui::TableNextColumn();

        for (const auto& window : m_debugger.m_root_windows)
        {
            window->FillDebugTree(m_debugger.m_state);
            if (m_debugger.m_state.selected != m_debugger.m_state.newSelected)
                m_debugger.m_state.selected = m_debugger.m_state.newSelected;
        }

        ImGui::TableNextColumn();

        if (m_debugger.m_state.selected)
            m_debugger.m_state.selected->FillDebugInfo();

        ImGui::EndTable();
    }

    RenderEnd();
}