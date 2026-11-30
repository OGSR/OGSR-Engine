#include "stdafx.h"
#include "UIWindow.h"
#include "../UICursor.h"
#include "../MainMenu.h"

#include "../Include/xrRender/DebugRender.h"
#include "../Include/xrRender/UIRender.h"

#include <imgui.h>

// #define LOG_ALL_WNDS
#ifdef LOG_ALL_WNDS
int ListWndCount = 0;
struct DBGList
{
    int num;
    bool closed;
};
xr_vector<DBGList> dbg_list_wnds;
void dump_list_wnd()
{
    Msg("------Total  wnds %d", dbg_list_wnds.size());
    xr_vector<DBGList>::iterator _it = dbg_list_wnds.begin();
    for (; _it != dbg_list_wnds.end(); ++_it)
        if (!(*_it).closed)
            Msg("--leak detected ---- wnd = %d", (*_it).num);
}
#else
void dump_list_wnd() {}
#endif

xr_vector<Frect> g_wnds_rects;
BOOL g_show_wnd_rect2 = FALSE;

void clean_wnd_rects()
{
#ifdef DEBUG
    DRender->DestroyDebugShader(IDebugRender::dbgShaderWindow);
#endif // DEBUG
}

void add_rect_to_draw(Frect r) { g_wnds_rects.push_back(r); }
void draw_rect(Frect& r, u32 color)
{
#ifdef DEBUG

    DRender->SetDebugShader(IDebugRender::dbgShaderWindow);

    //.	UIRender->StartLineStrip	(5);
    UIRender->StartPrimitive(5, IUIRender::ptLineStrip, UI().m_currentPointType);

    UIRender->PushPoint(r.lt.x, r.lt.y, 0, color, 0, 0);
    UIRender->PushPoint(r.rb.x, r.lt.y, 0, color, 0, 0);
    UIRender->PushPoint(r.rb.x, r.rb.y, 0, color, 0, 0);
    UIRender->PushPoint(r.lt.x, r.rb.y, 0, color, 0, 0);
    UIRender->PushPoint(r.lt.x, r.lt.y, 0, color, 0, 0);

    //.	UIRender->FlushLineStrip();
    UIRender->FlushPrimitive();

#endif // DEBUG
}
void draw_wnds_rects()
{
    if (g_wnds_rects.empty())
        return;

    xr_vector<Frect>::iterator it = g_wnds_rects.begin();
    xr_vector<Frect>::iterator it_e = g_wnds_rects.end();

    for (; it != it_e; ++it)
    {
        Frect& r = *it;
        UI().ClientToScreenScaled(r.lt, r.lt.x, r.lt.y);
        UI().ClientToScreenScaled(r.rb, r.rb.x, r.rb.y);
        draw_rect(r, color_rgba(255, 0, 0, 255));
    };

    g_wnds_rects.clear();
}

void CUIWindow::SetPPMode()
{
    m_bPP = true;
    MainMenu()->RegisterPPDraw(this);
    Show(false);
};

void CUIWindow::ResetPPMode()
{
    if (GetPPMode())
    {
        MainMenu()->UnregisterPPDraw(this);
        m_bPP = false;
    }
}

CUIWindow::CUIWindow()
    : m_pParentWnd(nullptr), m_pMouseCapturer(nullptr), m_pMessageTarget(nullptr), m_pKeyboardCapturer(nullptr), m_bAutoDelete(false), m_bCursorOverWindow(false), m_bPP(false),
      m_dwFocusReceiveTime(0), m_bCustomDraw(false)
{
    Show(true);
    Enable(true);
#ifdef LOG_ALL_WNDS
    ListWndCount++;
    m_dbg_id = ListWndCount;
    dbg_list_wnds.push_back(DBGList());
    dbg_list_wnds.back().num = m_dbg_id;
    dbg_list_wnds.back().closed = false;
#endif
}

CUIWindow::~CUIWindow()
{
    VERIFY(!(GetParent() && IsAutoDelete()));

    CUIWindow* parent = GetParent();
    if (parent)
        parent->DetachChild(this, true);

    DetachAll();

    if (GetPPMode())
        MainMenu()->UnregisterPPDraw(this);

#ifdef LOG_ALL_WNDS
    xr_vector<DBGList>::iterator _it = dbg_list_wnds.begin();
    bool bOK = false;
    for (; _it != dbg_list_wnds.end(); ++_it)
    {
        if ((*_it).num == m_dbg_id && !(*_it).closed)
        {
            bOK = true;
            (*_it).closed = true;
            dbg_list_wnds.erase(_it);
            break;
        }
        if ((*_it).num == m_dbg_id && (*_it).closed)
        {
            Msg("--CUIWindow [%d] already deleted", m_dbg_id);
            bOK = true;
        }
    }
    if (!bOK)
        Msg("CUIWindow::~CUIWindow.[%d] cannot find window in list", m_dbg_id);
#endif
}

void CUIWindow::Draw()
{
    for (const auto& it : m_ChildWndList)
    {
        if (!it->IsShown())
            continue;

        if (it->GetCustomDraw())
            continue;

        it->Draw();
    }

#ifdef DEBUG
    if (g_show_wnd_rect2)
    {
        Frect r;
        GetAbsoluteRect(r);
        add_rect_to_draw(r);
    }
#endif
}

void CUIWindow::Draw(float x, float y)
{
    SetWndPos(Fvector2().set(x, y));
    Draw();
}

void CUIWindow::Update()
{
    if (GetUICursor().IsVisible())
    {
        bool cursor_on_window;

        Fvector2 temp = GetUICursor().GetCursorPosition();
        Frect r;
        GetAbsoluteRect(r);
        cursor_on_window = !!r.in(temp);
        // RECEIVE and LOST focus
        if (m_bCursorOverWindow != cursor_on_window)
        {
            if (cursor_on_window)
                OnFocusReceive();
            else
                OnFocusLost();
        }
    }

    for (WINDOW_LIST_it it = m_ChildWndList.begin(); m_ChildWndList.end() != it; ++it)
    {
        if (!(*it)->IsShown())
            continue;
        (*it)->Update();
    }
}

void CUIWindow::AttachChild(CUIWindow* pChild, bool bottom)
{
    if (!pChild)
        return;

    VERIFY(!IsChild(pChild));
    pChild->SetParent(this);
    if (bottom)
        m_ChildWndList.push_front(pChild);
    else
        m_ChildWndList.push_back(pChild);
}

void CUIWindow::DoDetachChild(CUIWindow* pChild, bool from_destructor)
{
    if (!pChild)
        return;

    if (GetMouseCapturer() == pChild)
        SetCapture(pChild, false);

    pChild->SetParent(nullptr);

    if (from_destructor && pChild->IsAutoDelete())
    {
        Msg("!![" __FUNCTION__ "] detaching autodelete window from destructor : [%s]", pChild->WindowName_script());
        // LogStackTrace("");
    }

    if (pChild->IsAutoDelete() && !from_destructor)
        xr_delete(pChild);
}

void CUIWindow::DetachChild(CUIWindow* pChild, bool from_destructor)
{
    if (!pChild)
        return;

    __try
    {
        m_ChildWndList.remove(pChild);
    }
    __except (ExceptStackTrace("Exception catched in m_ChildWndList.remove(pChild)"))
    {
        FATAL("Exception catched in m_ChildWndList.remove(pChild)! Please send logs and minidumps to the engine developers!");
    }

    DoDetachChild(pChild, from_destructor);
}

void CUIWindow::DetachAll()
{
    const auto tmp_m_ChildWndList = m_ChildWndList; //-V826
    m_ChildWndList.clear();
    for (CUIWindow* pChild : tmp_m_ChildWndList)
        DoDetachChild(pChild);
}

void CUIWindow::GetAbsoluteRect(Frect& r)
{
    if (GetParent() == nullptr)
    {
        GetWndRect(r);
        return;
    }
    GetParent()->GetAbsoluteRect(r);

    Frect rr;
    GetWndRect(rr);
    r.left += rr.left;
    r.top += rr.top;
    r.right = r.left + GetWidth();
    r.bottom = r.top + GetHeight();
}

// реакция на мышь
// координаты курсора всегда, кроме начального вызова
// задаются относительно текущего окна

#define DOUBLE_CLICK_TIME 250

bool CUIWindow::OnMouseAction(float x, float y, EUIMessages mouse_action)
{
    const Frect wndRect = GetWndRect();

    cursor_pos.x = x;
    cursor_pos.y = y;

    if (WINDOW_LBUTTON_DOWN == mouse_action)
    {
        static u32 _last_db_click_frame = 0;
        u32 dwCurTime = Device.dwTimeContinual;

        if ((_last_db_click_frame != Device.dwFrame) && (dwCurTime - m_dwLastClickTime < DOUBLE_CLICK_TIME))
        {
            mouse_action = WINDOW_LBUTTON_DB_CLICK;
            _last_db_click_frame = Device.dwFrame;
        }

        m_dwLastClickTime = dwCurTime;
    }

    if (GetParent() == nullptr)
    {
        if (!wndRect.in(cursor_pos))
            return false;
        // получить координаты относительно окна
        cursor_pos.x -= wndRect.left;
        cursor_pos.y -= wndRect.top;
    }

    // если есть дочернее окно,захватившее мышь, то
    // сообщение направляем ему сразу
    if (m_pMouseCapturer)
    {
        m_pMouseCapturer->OnMouseAction(cursor_pos.x - m_pMouseCapturer->GetWndRect().left, cursor_pos.y - m_pMouseCapturer->GetWndRect().top, mouse_action);
        return true;
    }

    // handle any action
    switch (mouse_action)
    {
    case WINDOW_MOUSE_MOVE: OnMouseMove(); break;
    case WINDOW_MOUSE_WHEEL_DOWN: OnMouseScroll(WINDOW_MOUSE_WHEEL_DOWN); break;
    case WINDOW_MOUSE_WHEEL_UP: OnMouseScroll(WINDOW_MOUSE_WHEEL_UP); break;
    case WINDOW_LBUTTON_DOWN:
        if (OnMouseDown(MOUSE_1))
            return true;
        break;
    case WINDOW_RBUTTON_DOWN:
        if (OnMouseDown(MOUSE_2))
            return true;
        break;
    case WINDOW_CBUTTON_DOWN:
        if (OnMouseDown(MOUSE_3))
            return true;
        break;
    case WINDOW_LBUTTON_DB_CLICK:
        if (OnDbClick())
            return true;
        break;
    default: break;
    }

    // Проверка на попадание мыши в окно,
    // происходит в обратном порядке, чем рисование окон
    //(последние в списке имеют высший приоритет)
    WINDOW_LIST copy = m_ChildWndList;

    for (auto it = copy.rbegin(); it != copy.rend(); ++it)
    {
        CUIWindow* w = *it;

        if (!w)
            continue;

        auto sw = smart_cast<CUISimpleWindow*>(w);

        if (sw)
        {
            if (sw->GetAlignment() != waNone && sw->GetAlignment() != waLeft && sw->GetAlignment() != waRight && sw->GetAlignment() != waTop && sw->GetAlignment() != waBottom &&
                sw->GetAlignment() != waCenter)
                return false;
        }

        Frect wndRect = w->GetWndRect();
        if (wndRect.in(cursor_pos))
        {
            if (w->IsEnabled())
            {
                if (w->OnMouseAction(cursor_pos.x - w->GetWndRect().left, cursor_pos.y - w->GetWndRect().top, mouse_action))
                    return true;
            }
        }
        else if (w->IsEnabled() && w->CursorOverWindow())
        {
            if (w->OnMouseAction(cursor_pos.x - w->GetWndRect().left, cursor_pos.y - w->GetWndRect().top, mouse_action))
                return true;
        }
    }

    return false;
}

void CUIWindow::OnMouseMove() {}

void CUIWindow::OnMouseScroll(float iDirection) {}

bool CUIWindow::OnDbClick()
{
    if (GetMessageTarget())
        GetMessageTarget()->SendMessage(this, WINDOW_LBUTTON_DB_CLICK);
    return false;
}

bool CUIWindow::OnMouseDown(int mouse_btn) { return false; }

void CUIWindow::OnMouseUp(int mouse_btn) {}

void CUIWindow::OnFocusReceive()
{
    m_dwFocusReceiveTime = Device.dwTimeGlobal;
    m_bCursorOverWindow = true;

    if (GetMessageTarget())
        GetMessageTarget()->SendMessage(this, WINDOW_FOCUS_RECEIVED, nullptr);
}

void CUIWindow::OnFocusLost()
{
    m_dwFocusReceiveTime = 0;
    m_bCursorOverWindow = false;

    if (GetMessageTarget())
        GetMessageTarget()->SendMessage(this, WINDOW_FOCUS_LOST, nullptr);
}

// Сообщение, посылаемое дочерним окном,
// о том, что окно хочет захватить мышь,
// все сообщения от нее будут направляться только
// ему в независимости от того где мышь
void CUIWindow::SetCapture(CUIWindow* pChildWindow, bool capture_status)
{
    if (GetParent())
    {
        GetParent()->SetCapture(this, capture_status);
    }

    if (capture_status)
    {
        // оповестить дочернее окно о потере фокуса мыши
        if (nullptr != m_pMouseCapturer)
            m_pMouseCapturer->SendMessage(this, WINDOW_MOUSE_CAPTURE_LOST);

        m_pMouseCapturer = pChildWindow;
    }
    else
    {
        m_pMouseCapturer = nullptr;
    }
}

// реакция на клавиатуру
bool CUIWindow::OnKeyboardAction(int dik, EUIMessages keyboard_action)
{
    // если есть дочернее окно,захватившее клавиатуру, то сообщение направляем ему сразу
    if (m_pKeyboardCapturer)
    {
        if (m_pKeyboardCapturer->OnKeyboardAction(dik, keyboard_action))
        {
            return true;
        }
    }

    size_t processed = 0;
    auto iter = m_ChildWndList.rbegin();
    while (iter != m_ChildWndList.rend())
    {
        const auto size = m_ChildWndList.size();

        auto* Wnd = *(iter++);

        ASSERT_FMT_DBG(Wnd, "!![%s][%s] Child wnd is nullptr! Something strange!", __FUNCTION__, this->WindowName_script());

        if (Wnd && Wnd->IsEnabled())
        {
            if (Wnd->OnKeyboardAction(dik, keyboard_action))
            {
                return true;
            }
        }

        if (size != m_ChildWndList.size())
        {
            iter = m_ChildWndList.rbegin();
            std::advance(iter, processed);
        }
        else
        {
            processed++;
        }
    }

    return false;
}

bool CUIWindow::OnKeyboardHold(int dik)
{
    if (m_pKeyboardCapturer)
        if (m_pKeyboardCapturer->OnKeyboardHold(dik))
            return true;

    size_t processed = 0;
    auto iter = m_ChildWndList.rbegin();
    while (iter != m_ChildWndList.rend())
    {
        const auto size = m_ChildWndList.size();

        auto* Wnd = *(iter++);

        ASSERT_FMT_DBG(Wnd, "!![%s][%s] Child wnd is nullptr! Something strange!", __FUNCTION__, this->WindowName_script());

        if (Wnd && Wnd->IsEnabled())
        {
            if (Wnd->OnKeyboardHold(dik))
            {
                return true;
            }
        }

        if (size != m_ChildWndList.size())
        {
            iter = m_ChildWndList.rbegin();
            std::advance(iter, processed);
        }
        else
        {
            processed++;
        }
    }

    return false;
}

void CUIWindow::SetKeyboardCapture(CUIWindow* pChildWindow, bool capture_status)
{
    if (nullptr != GetParent())
        GetParent()->SetKeyboardCapture(this, capture_status);

    if (capture_status)
    {
        // оповестить дочернее окно о потере фокуса клавиатуры
        if (nullptr != m_pKeyboardCapturer)
            m_pKeyboardCapturer->SendMessage(this, WINDOW_KEYBOARD_CAPTURE_LOST);

        m_pKeyboardCapturer = pChildWindow;
    }
    else
        m_pKeyboardCapturer = nullptr;
}

// обработка сообщений
void CUIWindow::SendMessage(CUIWindow* pWnd, s16 msg, void* pData)
{
    //оповестить дочерние окна
    for (auto& it : m_ChildWndList)
    {
        if (it->IsEnabled())
            it->SendMessage(pWnd, msg, pData);
    }
}

CUIWindow* CUIWindow::GetCurrentMouseHandler() { return GetTop()->GetChildMouseHandler(); }

CUIWindow* CUIWindow::GetChildMouseHandler()
{
    CUIWindow* pWndResult;
    WINDOW_LIST::reverse_iterator it = m_ChildWndList.rbegin();

    for (; it != m_ChildWndList.rend(); ++it)
    {
        Frect wndRect = (*it)->GetWndRect();
        // very strange code.... i can't understand difference between
        // first and second condition. I Got It from OnMouseAction() method;
        if (wndRect.in(cursor_pos))
        {
            if ((*it)->IsEnabled())
            {
                return pWndResult = (*it)->GetChildMouseHandler();
            }
        }
        else if ((*it)->IsEnabled() && (*it)->CursorOverWindow())
        {
            return pWndResult = (*it)->GetChildMouseHandler();
        }
    }

    return this;
}

// для перевода окна и потомков в исходное состояние
void CUIWindow::Reset() { m_pMouseCapturer = nullptr; }

void CUIWindow::ResetAll()
{
    for (auto& it : m_ChildWndList)
    {
        it->Reset();
    }
}

CUIWindow* CUIWindow::GetMessageTarget() { return m_pMessageTarget ? m_pMessageTarget : GetParent(); }

bool CUIWindow::IsChild(CUIWindow* pPossibleChild) const
{
    const WINDOW_LIST::const_iterator it = std::find(m_ChildWndList.begin(), m_ChildWndList.end(), pPossibleChild);
    return it != m_ChildWndList.end();
}

CUIWindow* CUIWindow::FindChild(const shared_str name)
{
    if (WindowName() == name)
        return this;

    WINDOW_LIST::const_iterator it = m_ChildWndList.begin();
    const WINDOW_LIST::const_iterator it_e = m_ChildWndList.end();
    for (; it != it_e; ++it)
    {
        CUIWindow* pRes = (*it)->FindChild(name);
        if (pRes != nullptr)
            return pRes;
    }
    return nullptr;
}

void CUIWindow::SetParent(CUIWindow* pNewParent)
{
    VERIFY(!(m_pParentWnd && m_pParentWnd->IsChild(this)));

    m_pParentWnd = pNewParent;
}

void CUIWindow::ShowChildren(bool show)
{
    for (auto& it : m_ChildWndList)
        it->Show(show);
}

static bool is_in(Frect const& a, Frect const& b) // b in a
{
    return (a.x1 < b.x1) && (a.x2 > b.x2) && (a.y1 < b.y1) && (a.y2 > b.y2);
}

bool fit_in_rect(CUIWindow* w, Frect const& vis_rect, float border, float dx16pos) // this = hint wnd
{
    float const cursor_height = 43.0f;
    Fvector2 cursor_pos = GetUICursor().GetCursorPosition();
    if (UI().is_widescreen())
    {
        cursor_pos.x -= dx16pos;
    }

    if (!vis_rect.in(cursor_pos))
    {
        return false;
    }

    Frect rect;
    rect.set(-border, -border, w->GetWidth() - 2.0f * border, w->GetHeight() - 2.0f * border);
    rect.add(cursor_pos.x, cursor_pos.y);

    rect.sub(0.0f, rect.height() - border);
    if (!is_in(vis_rect, rect))
    {
        rect.sub(rect.width() - border, 0.0f);
    }
    if (!is_in(vis_rect, rect))
    {
        rect.add(0.0f, rect.height() - border);
    }
    if (!is_in(vis_rect, rect))
    {
        rect.add(rect.width() - border, cursor_height);
    }

    float yn = rect.top - vis_rect.height() + rect.height() - border + cursor_height;
    if (!is_in(vis_rect, rect))
    {
        rect.sub(0.0f, yn);
    }
    if (!is_in(vis_rect, rect))
    {
        rect.sub(rect.width() - border, 0.0f);
    }

    w->SetWndPos(rect.lt);
    return true;
}

bool CUIWindow::FillDebugTree(const CUIDebugState& debugState)
{
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_OpenOnArrow;

    if (debugState.selected == this)
        flags |= ImGuiTreeNodeFlags_Selected;

    if (m_ChildWndList.empty())
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_Bullet;

    ImGui::PushID(this);

    const bool open = ImGui::TreeNodeEx("CUIWindow", flags, "%s (%s)", WindowName().c_str(), GetDebugType());

    if (ImGui::IsItemClicked())
        debugState.select(this);

    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);

    if (debugState.drawWndRects && (IsShown() || hovered))
    {
        Frect rect;
        GetAbsoluteRect(rect);
        UI().ClientToScreenScaled(rect.lt, rect.lt.x, rect.lt.y);
        UI().ClientToScreenScaled(rect.rb, rect.rb.x, rect.rb.y);

        // ImGui colours are IM_COL32 (ABGR), color_rgba() is D3DCOLOR (ARGB) and would swap red and blue.
        // The colour is a hash of 'this', so it stays the same from frame to frame (no *blinking*)
        u32 color = IM_COL32(255, 0, 0, 255);

        if (hovered)
            color = IM_COL32(255, 255, 0, 255);
        else if (debugState.coloredRects)
        {
            u64 h = reinterpret_cast<uintptr_t>(this);
            h ^= h >> 33;
            h *= 0xff51afd7ed558ccdull;
            h ^= h >> 33;
            color = IM_COL32(64 + (h & 0xBF), 64 + ((h >> 8) & 0xBF), 64 + ((h >> 16) & 0xBF), 255);
        }

        // rect is in game screen pixels; the "Game" editor window maps it onto its image of the frame
        UI().Debugger().AddRect(rect.lt, rect.rb, color, hovered);
    }

    if (open)
    {
        for (const auto& child : m_ChildWndList)
        {
            child->FillDebugTree(debugState);
        }
        if (!m_ChildWndList.empty())
            ImGui::TreePop();
    }

    ImGui::PopID();

    return open;
}

void CUIWindow::FillDebugInfo()
{
    if (!ImGui::CollapsingHeader(CUIWindow::GetDebugType()))
        return;

    ImGui::DragFloat2("Position", (float*)&m_wndPos);
    ImGui::DragFloat2("Size", (float*)&m_wndSize);

    ImGui::Checkbox("Visible", &m_bShowMe);
    ImGui::Checkbox("Enabled", &m_bIsEnabled);

    ImGui::Separator();
    ImGui::BeginDisabled();
    ImGui::Checkbox("Auto delete", &m_bAutoDelete);
    ImGui::Checkbox("Cursor over window", &m_bCursorOverWindow);
    ImGui::Checkbox("Custom draw", &m_bCustomDraw);

    ImGui::DragScalar("Last click time", ImGuiDataType_U32, &m_dwLastClickTime);
    ImGui::DragScalar("Focus receive time", ImGuiDataType_U32, &m_dwFocusReceiveTime);
    ImGui::EndDisabled();

    ImGui::Separator();
    ImGui::LabelText("Parent", "%s", m_pParentWnd ? m_pParentWnd->WindowName().c_str() : "none");
    ImGui::LabelText("Mouse capturer", "%s", m_pMouseCapturer ? m_pMouseCapturer->WindowName().c_str() : "none");
    ImGui::LabelText("Keyboard capturer", "%s", m_pKeyboardCapturer ? m_pKeyboardCapturer->WindowName().c_str() : "none");
    ImGui::LabelText("Message target", "%s", m_pMessageTarget ? m_pMessageTarget->WindowName().c_str() : "none");
}