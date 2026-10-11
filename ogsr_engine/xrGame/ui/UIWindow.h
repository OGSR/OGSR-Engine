#pragma once
#include "../xr_level_controller.h"
class CUIWindow;

#include "UIMessages.h"
#include "../script_export_space.h"
#include "uiabstract.h"

class CUIWindow : public CUISimpleWindow
{
public:
    using CUISimpleWindow::Init;

    CUIWindow();
    virtual ~CUIWindow();

    ////////////////////////////////////
    //инициализация
    virtual void Init(Frect* pRect);

    ////////////////////////////////////
    //работа с дочерними и родительскими окнами
    virtual void AttachChild(CUIWindow* pChild, bool bottom = false);
    virtual void DetachChild(CUIWindow* pChild, bool from_destructor = false);
    virtual void DoDetachChild(CUIWindow* pChild, bool from_destructor = false);
    virtual bool IsChild(CUIWindow* pChild) const;
    virtual void DetachAll();
    int GetChildNum() { return m_ChildWndList.size(); }

    void DetachFromParent();

    void SetParent(CUIWindow* pNewParent);
    CUIWindow* GetParent() const { return m_pParentWnd; }

    //получить окно самого верхнего уровня
    CUIWindow* GetTop()
    {
        if (m_pParentWnd == NULL)
            return this;
        else
            return m_pParentWnd->GetTop();
    }
    CUIWindow* GetCurrentMouseHandler();
    CUIWindow* GetChildMouseHandler();

    //поднять на вершину списка выбранное дочернее окно
    bool BringToTop(CUIWindow* pChild);
    bool BringToBottom(CUIWindow* pChild);

    //поднять на вершину списка всех родителей окна и его самого
    void BringAllToTop();

    virtual bool OnMouse(float x, float y, EUIMessages mouse_action);
    virtual void OnMouseMove();
    virtual void OnMouseScroll(float iDirection);
    virtual bool OnDbClick();
    virtual bool OnMouseDown(int mouse_btn);
    virtual bool OnMouseUp(int mouse_btn);
    virtual void OnFocusReceive();
    virtual void OnFocusLost();
    virtual void ResetFocus();
    virtual void UpdateFocus(bool = false);
    virtual void CommitFocus(bool = false);
    virtual bool CapturesFocusToo();
    bool HasChildMouseHandler();

    //захватить/освободить мышь окном
    //сообщение посылается дочерним окном родительскому
    void SetMouseCapture(CUIWindow* pChildWindow, bool capture_status);
    CUIWindow* GetMouseCapturer();

    //окошко, которому пересылаются сообщения,
    //если NULL, то шлем на GetParent()
    void SetMessageTarget(CUIWindow* pWindow) { m_pMessageTarget = pWindow; }
    CUIWindow* GetMessageTarget();

    //реакция на клавиатуру
    virtual bool OnKeyboard(int dik, EUIMessages keyboard_action);
    virtual bool OnKeyboardHold(int dik);
    virtual void SetKeyboardCapture(CUIWindow* pChildWindow, bool capture_status);

    //обработка сообщений не предусмотреных стандартными обработчиками
    //ф-ция должна переопределяться
    // pWnd - указатель на окно, которое послало сообщение
    // pData - указатель на дополнительные данные, которые могут понадобиться
    virtual void SendMessage(CUIWindow* pWnd, s16 msg, void* pData = NULL);

    //запрещение/разрешение на ввод с клавиатуры
    virtual void Enable(bool status) { m_bIsEnabled = status; }
    virtual bool IsEnabled() { return m_bIsEnabled; }

    //убрать/показать окно и его дочерние окна
    // With SetFadeDuration() > 0 the window fades in/out, otherwise it toggles instantly.
    virtual void Show(bool status);
    // Logical state: false as soon as Show(false) is called, even while the fade-out is still drawing.
    IC bool IsShown() { return GetVisible() && m_fade_state != eFadeOut; }
    void ShowChildren(bool show);

    void SetFadeDuration(float seconds) { m_fade_duration = seconds; }
    void SetFadeDurationDefault() { m_fade_duration = -1.f; } //-- -1 == value from g_UIFadeTime
    float GetFadeDuration() const { return m_fade_duration; }
    IC bool IsFading() const { return m_fade_state != eFadeNone; }

    // Jumps to the end of the current fade (e.g. to hide a window instantly regardless of its duration).
    void FinishFade();
    // Current opacity of this window alone (not multiplied by parents), 0..1.
    float GetFadeAlpha() const;

    // Draws the window with its fade opacity applied to everything it renders, including children.
    // Use this instead of Draw() wherever a window that may fade is drawn by its owner.
    void DrawFaded();

    //абсолютные координаты
    IC void GetAbsoluteRect(Frect& r);
    IC void GetAbsolutePos(Fvector2& p)
    {
        Frect abs;
        GetAbsoluteRect(abs);
        p.set(abs.x1, abs.y1);
    }

    void GetWndRect_script(Frect& rect) { CUISimpleWindow::GetWndRect(rect); }
    void SetWndRect_script(float x, float y, float width, float height) { CUISimpleWindow::SetWndRect(x, y, width, height); }
    void SetWndRect_script(Frect rect) { CUISimpleWindow::SetWndRect(rect); }

    IC float GetPosLeft() const { return m_wndPos.x; }
    IC float GetPosTop() const { return m_wndPos.y; }

    //прорисовка окна
    virtual void Draw();
    virtual void Draw(float x, float y);
    //обновление окна передпрорисовкой
    virtual void Update();

    void SetPPMode();
    void ResetPPMode();
    IC bool GetPPMode() { return m_bPP; };
    //для перевода окна и потомков в исходное состояние
    virtual void Reset();
    void ResetAll();

    //временно!!!! (а может уже и нет)
    virtual void SetFont(CGameFont* pFont) { m_pFont = pFont; }
    CGameFont* GetFont()
    {
        if (m_pFont)
            return m_pFont;
        if (m_pParentWnd == NULL)
            return m_pFont;
        else
            return m_pParentWnd->GetFont();
    }

    using WINDOW_LIST = xr_list<CUIWindow*>;
    using WINDOW_LIST_it = WINDOW_LIST::iterator;

    WINDOW_LIST& GetChildWndList() { return m_ChildWndList; }

    IC bool IsAutoDelete() { return m_bAutoDelete; }
    IC void SetAutoDelete(bool auto_delete) { m_bAutoDelete = auto_delete; }

    // Name of the window
    const shared_str WindowName() const;
    void SetWindowName(LPCSTR wn, BOOL ifnset = FALSE);
    LPCSTR WindowName_script() { return *m_windowName; }
    CUIWindow* FindChild(const shared_str name, u32 max_nested = 15);
    CUIWindow* FindChild(LPCSTR s) { return FindChild(shared_str(s)); }

    IC bool CursorOverWindow() const { return m_bCursorOverWindow; }

    IC bool GetCustomDraw() const { return m_bCustomDraw; }
    IC void SetCustomDraw(bool b) { m_bCustomDraw = b; }

    IC void SetPriority(int index) { priority_index = index; }
    IC int GetPriority() const { return priority_index; }
    void SortByPriority();

protected:
    int priority_index{};
    
    bool m_bCustomDraw{};

    shared_str m_windowName;
    //список дочерних окон
    WINDOW_LIST m_ChildWndList;

    //указатель на родительское окно
    CUIWindow* m_pParentWnd;

    //дочернее окно которое, захватило ввод мыши
    CUIWindow* m_pMouseCapturer;

    //кто изначально иницировал
    //захват фокуса, только он теперь
    //может весь фокус и освободить
    CUIWindow* m_pOrignMouseCapturer;

    //дочернее окно которое, захватило ввод клавиатуры
    CUIWindow* m_pKeyboardCapturer;

    //кому шлем сообщения
    CUIWindow* m_pMessageTarget;

    CGameFont* m_pFont;

    // Последняя позиция мышки
    Fvector2 cursor_pos;

    u32 m_dwFocusReceiveTime;

    //флаг автоматического удаления во время вызова деструктора
    bool m_bAutoDelete;

    // Флаг разрешающий/запрещающий генерацию даблклика
    bool m_bPP;
    //разрешен ли ввод пользователя
    bool m_bIsEnabled;

    // Если курсор над окном
    bool m_bCursorOverWindow;
    bool m_bCursorOverWindowChanged;
    bool m_bClickable;

#ifdef DEBUG
    int m_dbg_id;
    Flags32 m_dbg_flag;
#endif

    static void create_ui_snd(ref_sound& S, LPCSTR fName);

    // Fade in/out. Opacity is not written into child colors: DrawFaded() multiplies g_UIAlphaMul,
    // which the UI renderer and fonts apply to everything drawn, so nested fades combine naturally.
    enum EFadeState
    {
        eFadeNone = 0,
        eFadeIn,
        eFadeOut
    };
    EFadeState m_fade_state{eFadeNone};
    float m_fade_duration{0.f};
    u32 m_fade_start_time{0}; // shifted back when a fade reverses midway, so it continues from the current opacity
    // A window is visible right after construction, so its first Show(true) must still fade in from zero.
    bool m_fade_used{false};

    float GetEffectiveFadeDuration() const;
    float GetFadeProgress() const;
    void UpdateFade();

public:
    inline float GetMousePosX() const { return cursor_pos.x; }
    inline float GetMousePosY() const { return cursor_pos.y; }

    DECLARE_SCRIPT_REGISTER_FUNCTION
};

add_to_type_list(CUIWindow)
#undef script_type_list
#define script_type_list save_type_list(CUIWindow)
