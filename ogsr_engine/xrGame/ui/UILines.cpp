// File:		UILines.cpp
// Description:	Multi-line Text Control
// Created:		12.03.2005
// Author:		Serge Vynnycheko
// Mail:		narrator@gsc-game.kiev.ua
//
// Copyright 2005 GSC Game World

#include "StdAfx.h"

#include "UILines.h"
#include "HUDmanager.h"
#include "UIXmlInit.h"
#include "uilinestd.h"
#include "../string_table.h"

CUILines::CUILines()
{
    m_pFont = nullptr;
    m_eTextAlign = CGameFont::alLeft;
    m_eVTextAlign = valTop;
    m_dwTextColor = 0xffffffff;
    m_TextOffset.set(0.0f, 0.0f);
    m_text = "";
    uFlags.zero();

    //SetVisible(true);
    uFlags.set(flNeedReparse, FALSE);
    uFlags.set(flComplexMode, FALSE);
    uFlags.set(flPasswordMode, FALSE);
    uFlags.set(flColoringMode, TRUE);
    //uFlags.set(flCutWordsMode, FALSE);
    uFlags.set(flRecognizeNewLine, TRUE);

    m_wndSize.set(0.f, 0.f);
    m_wndPos.set(0.f, 0.f);
}

CUILines::~CUILines() = default;

void CUILines::SetTextComplexMode(bool mode)
{
    uFlags.set(flComplexMode, mode);
    if (mode)
        uFlags.set(flPasswordMode, FALSE);
}

bool CUILines::GetTextComplexMode() const { return uFlags.test(flComplexMode) ? true : false; }

void CUILines::SetPasswordMode(bool mode)
{
    uFlags.set(flPasswordMode, mode);
    if (mode)
        uFlags.set(flComplexMode, false);
}

void CUILines::SetColoringMode(bool mode) { uFlags.set(flColoringMode, mode); }

void CUILines::SetEllipsis(bool mode) { uFlags.set(flEllipsis, mode); }

void CUILines::SetUseNewLineMode(bool mode) { uFlags.set(flRecognizeNewLine, mode); }

void CUILines::SetText(LPCSTR text)
{
    if (!m_pFont)
        m_pFont = UI().Font().pFontLetterica16Russian;

    if (text && text[0] != 0)
    {
        if (m_text == text)
            return;

        m_text = text;
        m_text_mask.clear();
        for (auto it = m_text.cbegin(), it_end = m_text.cend(); it != it_end; ++it)
        {
            if (m_pFont->IsMultibyte() && *reinterpret_cast<const unsigned char*>(&*it) > std::numeric_limits<char>::max() &&
                it + 1 != it_end) // Костыльный поиск юникодных символов. Но для хрея пойдет, тут в рендере юникодного текста и так костыль на костыле
            {
                m_text_mask.emplace_back(true);
                m_text_mask.emplace_back(true);
                ++it;
            }
            else
            {
                m_text_mask.emplace_back(false);
            }
        }

        uFlags.set(flNeedReparse, TRUE);
    }
    else
    {
        m_text = "";
        m_text_mask.clear();

        Reset();
    }
}

void CUILines::SetTextST(LPCSTR str_id) { SetText(*CStringTable().translate(str_id)); }

float get_str_width(CGameFont* pFont, char ch)
{
    float ll = pFont->SizeOf_(ch);
    UI().ClientToScreenScaledWidth(ll);
    return ll;
}

LPCSTR CUILines::GetText() { return m_text.c_str(); }

void CUILines::Reset() { m_lines.clear(); }

void CUILines::ParseText(bool force)
{
    /* if (!fsimilar(m_oldWidth, m_wndSize.x))
    {
        m_oldWidth = m_wndSize.x;

        uFlags.set(flNeedReparse, TRUE);
    }*/

    if (!force && (!uFlags.test(flComplexMode) || !uFlags.test(flNeedReparse)))
        return;

    if (!m_pFont)
        return;

    CUIFontScale fc{m_pFont};
    fc.SetScale(text_scale.x, text_scale.y);

    Reset();

    CUILine* line = xr_new<CUILine>();

    if (uFlags.test(flColoringMode))
    {
        line = ParseTextToColoredLine(m_text);
    }
    else
    {
        line = xr_new<CUILine>();
        line->AddSubLine(m_text, GetTextColor());
    }

    if (uFlags.test(flRecognizeNewLine))
    {
        line->ProcessNewLines(); // process "\n"
    }

    {
        constexpr float __eps = 5.f;

        const float max_width = m_wndSize.x;
        float curr_width{};

        CUILine tmp_line;

        const size_t sbl_cnt = line->m_subLines.size();
        for (size_t sbl_idx{}; sbl_idx < sbl_cnt; ++sbl_idx)
        {
            const bool b_last_subl = sbl_idx == sbl_cnt - 1;
            CUISubLine& sbl = line->m_subLines[sbl_idx];
            const size_t sub_len = sbl.m_text.length();

            size_t curr_w_pos{}, last_space_idx{};

            for (size_t idx{}; idx < sub_len;)
            {
                bool is_wide_char = m_pFont->IsMultibyte() && *reinterpret_cast<const unsigned char*>(&sbl.m_text[idx]) > std::numeric_limits<char>::max() && idx + 1 < sub_len;

                auto get_str_width = [](CGameFont* pFont, const char ch) {
                    float fDelta = pFont->SizeOf_(ch);
                    return fDelta;
                };

                auto get_wstr_width = [&](CGameFont* pFont, const char* ch) {
                    u16 wchar{};
                    const int wchars_num = MultiByteToWideChar(CP_UTF8, 0, ch, 2, reinterpret_cast<LPWSTR>(&wchar), 1);

                    // Msg("--MultiByteToWideChar returned symbol [%u]", wchar);

                    if (wchars_num < 1) // Такое бывает на неподдерживаемых языках кроме rus/eng, мб ещё в каких то редких случаях
                    {
                        // Msg("!!--MultiByteToWideChar returned 0 symbols. Something strange! String: [%s]", ch);
                        is_wide_char = false;
                        return get_str_width(pFont, *ch);
                    }

                    float fDelta = pFont->SizeOf_(wchar);
                    return fDelta;
                };

                /*
                if (is_wide_char)
                    Msg("--Size of W symbol [%d] is [%f], curr_width: [%f], max_width: [%f]", sbl.m_text[idx], get_Wstr_width(m_pFont, &sbl.m_text[idx]), curr_width, max_width);
                else
                    Msg("~~Size of A symbol [%d] is [%f], curr_width: [%f], max_width: [%f]", sbl.m_text[idx], get_str_width(m_pFont, sbl.m_text[idx]), curr_width, max_width);
                */

                float char_width = is_wide_char ? get_wstr_width(m_pFont, &sbl.m_text[idx])
                                                : get_str_width(m_pFont, sbl.m_text[idx]);

                UI().ClientToScreenScaledWidth(char_width);

                if (!is_wide_char && iswspace(sbl.m_text[idx]))
                {
                    last_space_idx = idx;
                }

                const bool bOver = curr_width + char_width + __eps > max_width;
                const bool b_last_ch = idx == sub_len - (is_wide_char ? 2 : 1);

                if (bOver || b_last_ch)
                {
                    if (last_space_idx && !b_last_ch)
                    {
                        idx = last_space_idx;
                        is_wide_char = false;
                        last_space_idx = 0;
                    }

                    xr_string buff{sbl.m_text.c_str() + curr_w_pos, idx - curr_w_pos + (is_wide_char ? 2 : 1)};
                    tmp_line.AddSubLine(std::move(buff), sbl.m_color);
                    curr_w_pos = idx + (is_wide_char ? 2 : 1);
                }
                else
                {
                    curr_width += char_width;
                }

                if (bOver || b_last_ch && sbl.m_last_in_line)
                {
                    m_lines.push_back(tmp_line);
                    tmp_line.Clear();
                    curr_width = 0.0f;
                }

                ++idx;

                if (is_wide_char)
                {
                    ++idx;
                }
            }

            if (b_last_subl && !tmp_line.IsEmpty())
            {
                m_lines.push_back(tmp_line);
                tmp_line.Clear();
                curr_width = 0.0f;
            }
        }
    }

    if (m_eTextAlign == CGameFont::alJustified)
    {
        for (auto& m_line : m_lines)
        {
            m_line.ProcessSpaces();
        }
    }

    xr_delete(line);
    uFlags.set(flNeedReparse, FALSE);
}

float CUILines::GetVisibleHeight()
{
    CUIFontScale fc{m_pFont};
    fc.SetScale(text_scale.x, text_scale.y);

    float _curr_h = m_pFont->CurrentHeight_();
    UI().ClientToScreenScaledHeight(_curr_h);

    if (uFlags.test(flComplexMode))
    {
        if (uFlags.test(flNeedReparse))
            ParseText();

		return _curr_h * m_lines.size();
    }
    else
        return _curr_h;
}

void CUILines::SetTextColor(u32 color)
{
    if (color == m_dwTextColor)
        return;
    // в complex mode цвет запекается в сублайны при парсинге - без репарса light_anim (мигание) не применяется
    uFlags.set(flNeedReparse, true);
    m_dwTextColor = color;
}

void CUILines::SetFont(CGameFont* pFont)
{
    if (pFont == m_pFont)
        return;
    uFlags.set(flNeedReparse, true);
    m_pFont = pFont;
}

LPCSTR GetElipsisText(CGameFont* pFont, float width, LPCSTR source_text, LPSTR buff, int buff_len)
{
    float text_len = pFont->SizeOf_(source_text);
    UI().ClientToScreenScaledWidth(text_len);

    if (text_len < width)
    {
        return source_text;
    }

    buff[0] = 0;
    float el_len = pFont->SizeOf_("..");
    UI().ClientToScreenScaledWidth(el_len);

    float total = 0.0f;
    u16 pos = 0;

    while (total + el_len < width)
    {
        const char c = *(source_text + pos);
        float ch_len = pFont->SizeOf_(c);
        UI().ClientToScreenScaledWidth(ch_len);

        if (total + ch_len + el_len < width)
            buff[pos] = c;

        total += ch_len;
        ++pos;

        buff[pos] = 0;
    }

    xr_strcat(buff, buff_len, "..");
    return buff;
}

void CUILines::Draw(float x, float y)
{
    x += m_TextOffset.x;
    y += m_TextOffset.y;

    if (m_text.size() == 0)
        return;

    R_ASSERT(m_pFont);

    CUIFontScale fc{m_pFont};
    fc.SetScale(text_scale.x, text_scale.y);

    m_pFont->SetColor(m_dwTextColor);

    if (!uFlags.is(flComplexMode))
    {
        Fvector2 text_pos;
        text_pos.set(0, 0);

        text_pos.x = x + GetIndentByAlign();
        text_pos.y = y + GetVIndentByAlign();
        UI().ClientToScreenScaled(text_pos);

        if (uFlags.test(flPasswordMode))
        {
            static string256 passText;

            const int sz = static_cast<int>(m_text.size());
            for (int i = 0; i < sz; i++)
                passText[i] = '*';

            passText[sz] = 0;

            m_pFont->SetAligment((CGameFont::EAligment)m_eTextAlign);
            m_pFont->Out(text_pos.x, text_pos.y, "%s", passText);
        }
        else
        {
            m_pFont->SetAligment((CGameFont::EAligment)m_eTextAlign);
            if (uFlags.test(flEllipsis))
            {
                const u32 buff_len = sizeof(char) * xr_strlen(m_text.c_str()) + 1;

                char* p = static_cast<char*>(_alloca(buff_len));
                LPCSTR str = GetElipsisText(m_pFont, m_wndSize.x, m_text.c_str(), p, buff_len);

                m_pFont->Out(text_pos.x, text_pos.y, "%s", str);
            }
            else
                m_pFont->Out(text_pos.x, text_pos.y, "%s", m_text.c_str());
        }
    }
    else
    {
        ParseText();

        const float max_width = m_wndSize.x;

        Fvector2 pos{};

        // get vertical indent
        pos.x = x + GetIndentByAlign();
        pos.y = y + GetVIndentByAlign();

        float height = m_pFont->CurrentHeight_();
        UI().ClientToScreenScaledHeight(height);

        const u32 size = m_lines.size();

        m_pFont->SetAligment((CGameFont::EAligment)m_eTextAlign);
        for (int i = 0; i < static_cast<int>(size); i++)
        {
            m_lines[i].Draw(m_pFont, pos.x, pos.y, max_width);

            pos.y += height;
        }
    }
    m_pFont->OnRender();
}

void CUILines::OnDeviceReset() { uFlags.set(flNeedReparse, TRUE); }

float CUILines::GetIndentByAlign() const
{
    switch (m_eTextAlign)
    {
    case CGameFont::alCenter: {
        return m_wndSize.x / 2;
    }
    break;
    case CGameFont::alLeft: {
        return 0;
    }
    break;
    case CGameFont::alRight: {
        return m_wndSize.x;
    }
    break;
    case CGameFont::alJustified: {
        return 0;
    }
    break;
    default: NODEFAULT;
    }
#ifdef DEBUG
    return 0;
#endif
}

float CUILines::GetVIndentByAlign()
{
    switch (m_eVTextAlign)
    {
    case valTop: return 0;
    case valCenter: return (m_wndSize.y - GetVisibleHeight()) / 2;
    case valBotton: return m_wndSize.y - GetVisibleHeight();
    default: NODEFAULT;
    }
#ifdef DEBUG
    return 0;
#endif
}

// %c[255,255,255,255]
u32 CUILines::GetColorFromText(const xr_string& str) const
{
    StrSize begin, end, comma1_pos, comma2_pos, comma3_pos;

    begin = str.find(BEGIN);
    end = str.find(END, begin);
    //R_ASSERT2(npos != begin, "CUISubLine::GetColorFromText -- can't find beginning tag %c[");
    //R_ASSERT2(npos != end, "CUISubLine::GetColorFromText -- can't find ending tag ]");
    if (begin == npos || end == npos)
        return m_dwTextColor;

    // try default color
    if (npos != str.find("%c[default]", begin, end - begin))
        return m_dwTextColor;

    // Try predefined in XML colors
    for (CUIXmlInit::ColorDefs::const_iterator it = CUIXmlInit::GetColorDefs()->begin(); it != CUIXmlInit::GetColorDefs()->end(); ++it)
    {
        int cmp = str.compare(begin + 3, end - begin - 3, *it->first);
        if (cmp == 0)
            return it->second;
    }

    // try parse values separated by commas
    comma1_pos = str.find(",", begin);
    comma2_pos = str.find(",", comma1_pos + 1);
    comma3_pos = str.find(",", comma2_pos + 1);

    //R_ASSERT2(npos != comma1_pos, "CUISubLine::GetColorFromText -- can't find first comma");
    //R_ASSERT2(npos != comma2_pos, "CUISubLine::GetColorFromText -- can't find second comma");
    //R_ASSERT2(npos != comma3_pos, "CUISubLine::GetColorFromText -- can't find third comma");
    if (comma1_pos == npos || comma2_pos == npos || comma3_pos == npos)
        return m_dwTextColor;

    u32 a, r, g, b;
    xr_string single_color;

    begin += 3;

    single_color = str.substr(begin, comma1_pos - 1);
    a = atoi(single_color.c_str());
    single_color = str.substr(comma1_pos + 1, comma2_pos - 1);
    r = atoi(single_color.c_str());
    single_color = str.substr(comma2_pos + 1, comma3_pos - 1);
    g = atoi(single_color.c_str());
    single_color = str.substr(comma3_pos + 1, end - 1);
    b = atoi(single_color.c_str());

    return color_argb(a, r, g, b);
}

CUILine* CUILines::ParseTextToColoredLine(const xr_string& str)
{
    CUILine* line = xr_new<CUILine>();
    xr_string tmp(str);

    u32 color;

    do
    {
        xr_string entry;
        CutFirstColoredTextEntry(entry, color, tmp);
        line->AddSubLine(std::move(entry), subst_alpha(color, color_get_A(GetTextColor())));
    } while (!tmp.empty());

    return line;
}

void CUILines::CutFirstColoredTextEntry(xr_string& entry, u32& color, xr_string& text) const
{
    entry.clear();

    StrSize begin = text.find(BEGIN);
    const StrSize end = text.find(END, begin);
    if (xr_string::npos == end)
        begin = end;
    StrSize begin2 = text.find(BEGIN, end);
    const StrSize end2 = text.find(END, begin2);
    if (xr_string::npos == end2)
        begin2 = end2;

    // if we do not have any color entry or it is single with 0 position
    if (xr_string::npos == begin)
    {
        entry = text;
        color = m_dwTextColor;
        text.clear();
    }
    else if (0 == begin && xr_string::npos == begin2)
    {
        entry = text;
        color = GetColorFromText(entry);
        entry.replace(begin, end - begin + 1, "");
        text.clear();
    }
    // if we have color entry not at begin
    else if (0 != begin)
    {
        entry = text.substr(0, begin);
        color = m_dwTextColor;
        text.replace(0, begin, "");
    }
    // if we have two color entries. and first has 0 position
    else if (0 == begin && xr_string::npos != begin2)
    {
        entry = text.substr(0, begin2);
        color = GetColorFromText(entry);
        entry.replace(begin, end - begin + 1, "");
        text.replace(0, begin2, "");
    }
}
