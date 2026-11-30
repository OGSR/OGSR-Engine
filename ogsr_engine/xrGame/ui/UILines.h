#pragma once

#include "UILine.h"
#include "uiabstract.h"

class CUIFontScale
{
private:
    CGameFont* m_pFont;
    float scale_x{1.f};
    float scale_y{1.f};

public:
    CUIFontScale(CGameFont* f) : m_pFont(f)
    {
        scale_x = f->GetWidthScale();
        scale_y = f->GetHeightScale();
    }

    ~CUIFontScale()
    {
        m_pFont->SetWidthScale(scale_x);
        m_pFont->SetHeightScale(scale_y);
    }

    void SetScale(float x, float y) const 
    {
        m_pFont->SetWidthScale(!fis_zero(scale_x) ? scale_x : 1 * x); 
        m_pFont->SetHeightScale(!fis_zero(scale_y) ? scale_y : 1 * y);
    }
}; 

class CUILines
{
    friend class CUICustomEdit;
    friend class CUICDkey;

public:
    CUILines();
    virtual ~CUILines();

    void SetText(LPCSTR text);
    void SetTextST(LPCSTR text);
    LPCSTR GetText();
    //--
    void SetTextColor(u32 color);
    u32 GetTextColor() { return m_dwTextColor; }
    void SetFont(CGameFont* pFont);
    CGameFont* GetFont() { return m_pFont; }
    void SetTextAlignment(ETextAlignment al) { m_eTextAlign = al; }
    ETextAlignment GetTextAlignment() { return m_eTextAlign; }
    void SetVTextAlignment(EVTextAlignment al) { m_eVTextAlign = al; }
    EVTextAlignment GetVTextAlignment() { return m_eVTextAlign; }

    void SetTextComplexMode(bool mode = true);
    bool GetTextComplexMode() const;
    void SetPasswordMode(bool mode = true);
    bool IsPasswordMode() { return !!uFlags.test(flPasswordMode); };

    void SetColoringMode(bool mode);
    //void SetCutWordsMode(bool mode);
    void SetUseNewLineMode(bool mode);
    void SetEllipsis(bool mode);

    void Draw(float x, float y);

    // CDeviceResetNotifier methods
    virtual void OnDeviceReset();

    // own methods
    void Reset();
    void ParseText(bool force = false);

    float GetVisibleHeight();
	
    Fvector2 m_TextOffset;
    Fvector2 m_wndSize;
    Fvector2 m_wndPos;

    void SetScale(float x, float y)
    {
        text_scale.x = x;
        text_scale.y = y;

        uFlags.set(flNeedReparse, TRUE);
    }

    Fvector2& GetScale() { return text_scale; }

    u32 GetLinesCount() const { return m_lines.size(); }

private:
    Fvector2 text_scale{1.f, 1.f};

    u32 max_text_len = static_cast<u32>(-1);
    float max_text_len_f{};

    // %c[255,255,255,255]
    u32 GetColorFromText(const xr_string& str) const;
    float GetIndentByAlign() const;
    float GetVIndentByAlign();
    void CutFirstColoredTextEntry(xr_string& entry, u32& color, xr_string& text) const;
    CUILine* ParseTextToColoredLine(const xr_string& str);

    // IUITextControl data
    using Text = xr_string;
    using LinesVector = xr_vector<CUILine>;
    using LinesVector_it = LinesVector::iterator;

    LinesVector m_lines; // parsed text

    Text m_text;
    xr_vector<bool> m_text_mask;

    ETextAlignment m_eTextAlign;
    EVTextAlignment m_eVTextAlign;

    u32 m_dwTextColor;

    CGameFont* m_pFont;

    enum
    {
        flNeedReparse = (1 << 0),
        flComplexMode = (1 << 1),
        flPasswordMode = (1 << 2),
        flColoringMode = (1 << 3),
        //flCutWordsMode = (1 << 4),
        flRecognizeNewLine = (1 << 5),
        flEllipsis = (1 << 6)
    };

private:
    Flags8 uFlags;
    float m_oldWidth{};
};
