#pragma once

#include "script_export_space.h"
#include "ui\xrUIXmlParser.h"

class CUIWindow;
class CUIFrameWindow;
class CUIStatic;
class CUICheckButton;
class CUISpinNum;
class CUISpinText;
class CUISpinFlt;
class CUIComboBox;
class CUIButton;
class CUI3tButton;
class CUICheckButton;
class CUIListWnd;
class CUITabControl;
class CUIFrameLineWnd;
class CUILabel;
class CUIEditBox;
class CUIEditBoxEx;
class CUITextBanner;
class CUIMultiTextStatic;
class CUIAnimatedStatic;
class CUIArtefactPanel;
class CUITrackBar;
class CUIMMShniaga;
class CUIScrollView;
class CUIProgressBar;

class CScriptXmlInit
{
public:
    DECLARE_SCRIPT_REGISTER_FUNCTION

    CScriptXmlInit() = default;
    CScriptXmlInit(const CScriptXmlInit&) = delete;
    CScriptXmlInit& operator=(const CScriptXmlInit&) = delete;

    void ParseFile(LPCSTR xml_file);
    void ParseShTexInfo(LPCSTR xml_file);

    void InitWindow(LPCSTR path, int index, CUIWindow* pWnd);
    void InitAutoStaticGroup(LPCSTR path, CUIWindow* pWnd);

    CUIListWnd* InitList(LPCSTR path, CUIWindow* parent);
    CUIFrameWindow* InitFrame(LPCSTR path, CUIWindow* parent);
    CUIFrameLineWnd* InitFrameLine(LPCSTR path, CUIWindow* parent);
    CUILabel* InitLabel(LPCSTR path, CUIWindow* parent);
    CUIEditBox* InitEditBox(LPCSTR path, CUIWindow* parent);
    CUIEditBoxEx* InitEditBoxEx(LPCSTR path, CUIWindow* parent);
    CUIStatic* InitStatic(LPCSTR path, CUIWindow* parent);
    CUIStatic* InitAnimStatic(LPCSTR path, CUIWindow* parent);
    CUICheckButton* InitCheck(LPCSTR path, CUIWindow* parent);
    CUISpinNum* InitSpinNum(LPCSTR path, CUIWindow* parent);
    CUISpinFlt* InitSpinFlt(LPCSTR path, CUIWindow* parent);
    CUISpinText* InitSpinText(LPCSTR path, CUIWindow* parent);
    CUIComboBox* InitComboBox(LPCSTR path, CUIWindow* parent);
    CUIButton* InitButton(LPCSTR path, CUIWindow* parent);
    CUI3tButton* Init3tButton(LPCSTR path, CUIWindow* parent);
    CUITabControl* InitTab(LPCSTR path, CUIWindow* parent);
    CUITrackBar* InitTrackBar(LPCSTR path, CUIWindow* parent);
    CUIMMShniaga* InitMMShniaga(LPCSTR path, CUIWindow* parent);
    CUIWindow* InitKeyBinding(LPCSTR path, CUIWindow* parent);
    CUIScrollView* InitScrollView(LPCSTR path, CUIWindow* parent);
    CUIProgressBar* InitProgressBar(LPCSTR path, CUIWindow* parent);

protected:
    CUIXml m_xml;
};

add_to_type_list(CScriptXmlInit)
#undef script_type_list
#define script_type_list save_type_list(CScriptXmlInit)