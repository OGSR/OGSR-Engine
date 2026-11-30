#pragma once

#include "UI3tButton.h"
#include "UIOptionsItem.h"

class UIHint;

class CUICheckButton final : public CUI3tButton, public CUIOptionsItem
{
    typedef CUI3tButton inherited;

public:
    CUICheckButton();
    virtual ~CUICheckButton();

    virtual void Update();

    // CUIOptionsItem
    virtual void SetCurrentOptValue(); // opt->current
    virtual void SaveBackUpOptValue(); // current->backup
    virtual void SaveOptValue(); // current->opt
    virtual void UndoOptValue(); // backup->current
    virtual bool IsChangedOptValue() const; // backup!=current

    virtual void OnFocusReceive();
    virtual void OnFocusLost();
    virtual void Show(bool status);
    virtual bool OnMouseAction(float x, float y, EUIMessages mouse_action);
    virtual bool OnMouseDown(int mouse_btn);

    void InitCheckButton(Fvector2 pos, Fvector2 size, LPCSTR texture_name);

    // состояние кнопки
    IC bool GetCheck() const { return GetButtonState() == BUTTON_PUSHED; }
    IC void SetCheck(bool ch) { SetButtonState(ch ? BUTTON_PUSHED : BUTTON_NORMAL); }
    IC void SetCheckTextOnOff(bool show) { m_opt_show_text_on_off = show; }

    void SetDependControl(CUIWindow* pWnd);

    pcstr GetDebugType() override { return "CUICheckButton"; }

private:
    bool m_opt_backup_value;
    bool m_opt_show_text_on_off = false;
    void InitTexture2(LPCSTR texture_name);
    CUIWindow* m_pDependControl;
};