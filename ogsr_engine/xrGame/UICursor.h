#pragma once

#include "ui_base.h"
class CUIStatic;

class CUICursor : public pureRender, public CUIResetNotifier
{
    bool bVisible;
    Fvector2 vPos;
    Fvector2 vPrevPos;
    bool m_b_use_win_cursor;
    CUIStatic* m_static;
    void InitInternal();

public:
    CUICursor();
    virtual ~CUICursor();
    void OnRender() override;
    void OnUIReset() override;

    Fvector2 GetCursorPositionDelta();

    Fvector2 GetCursorPosition();
    void SetUICursorPosition(const Fvector2& pos);
    void UpdateCursorPosition(int _dx, int _dy);

    bool IsVisible() { return bVisible; }
    void Show() { bVisible = true; }
    void Hide() { bVisible = false; }
};
