#pragma once
#include "embedded_editor_window.h"

struct CUIDebugState;

class CUIDebuggable
{
public:
    virtual ~CUIDebuggable();

    void RegisterDebuggable();
    void UnregisterDebuggable();

    virtual pcstr GetDebugType() = 0;

    virtual bool FillDebugTree(const CUIDebugState& debugState) = 0;
    virtual void FillDebugInfo() = 0;
};

inline pcstr CUIDebuggable::GetDebugType() { return "CUIDebuggable"; }

struct CUIDebugState
{
    CUIDebuggable* selected{};
    mutable CUIDebuggable* newSelected{};
    bool drawWndRects{true};
    bool coloredRects{true};

    void select(CUIDebuggable* debuggable) const
    {
        if (selected == debuggable)
            newSelected = nullptr;
        else
            newSelected = debuggable;
    }
};

class CUIDebugger
{
public:
    xr_vector<CUIDebuggable*> m_root_windows;

    CUIDebugState m_state;

    // Window rects collected by the UI Editor tree, in game screen pixels (0..Device.dwWidth/dwHeight).
    // They are drawn by the "Game" editor window over its image of the main RT, see DrawRects().
    struct DebugRect
    {
        Fvector2 lt, rb;
        u32 color; // ImGui colour (IM_COL32), not D3DCOLOR
        bool highlighted;
    };

    void AddRect(const Fvector2& lt, const Fvector2& rb, u32 color, bool highlighted);
    // Maps the collected rects onto [view_min, view_max] (the game image in the current ImGui window) and clears them.
    void DrawRects(const ImVec2& view_min, const ImVec2& view_max);

    CUIDebugger();

    void Register(CUIDebuggable* debuggable);
    void Unregister(CUIDebuggable* debuggable);

    // void OnFrame() override;

    [[nodiscard]]
    CUIDebuggable* GetSelected() const
    {
        return m_state.selected;
    }
    void SetSelected(CUIDebuggable* debuggable);

    [[nodiscard]]
    bool ShouldDrawRects() const
    {
        return m_state.drawWndRects;
    }

private:
    xr_vector<DebugRect> m_rects;

    // pcstr tool_name() override { return "UI Debugger"; }
};

class CImGuiUIEditorWnd : public CImGuiEditorWnd
{
public:
    CImGuiUIEditorWnd() : CImGuiEditorWnd("UI Editor") {}
    CImGuiUIEditorWnd(LPSTR name) : CImGuiEditorWnd(name) {}
    void Render() override;
};