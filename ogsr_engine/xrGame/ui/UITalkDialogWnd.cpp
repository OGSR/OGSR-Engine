#include "stdafx.h"
#include <dinput.h>
#include "UITalkDialogWnd.h"

#include "xrUIXmlParser.h"
#include "UIXmlInit.h"
#include "UIScrollView.h"
#include "UI3tButton.h"
#include "../UI.h"
#include "../actor.h"
#include "../HUDManager.h"
#include "../UIGameSP.h"
#include "UIPdaWnd.h"
#include "UIDiaryWnd.h"
#include "UICellItem.h"
#include "UICellItemFactory.h"

#define TALK_XML "talk.xml"
#define TRADE_CHARACTER_XML "trade_character.xml"

//////////////////////////////////////////////////////////////////////////

CUITalkDialogWnd::CUITalkDialogWnd() : m_pNameTextFont(NULL) 
{ 
    SetFadeDurationDefault();
    m_ClickedQuestionID = "";
}

CUITalkDialogWnd::~CUITalkDialogWnd() { xr_delete(m_uiXml); }

void CUITalkDialogWnd::Init(float x, float y, float width, float height)
{
    m_uiXml = xr_new<CUIXml>();
    bool xml_result = m_uiXml->Init(CONFIG_PATH, UI_PATH, TALK_XML);
    R_ASSERT3(xml_result, "xml file not found", TALK_XML);
    CUIXmlInit ml_init;

    inherited::Init(x, y, width, height);

    AttachChild(&UIStaticTop);
    CUIXmlInit::InitStatic(*m_uiXml, "top_background", 0, &UIStaticTop);
    AttachChild(&UIStaticBottom);
    CUIXmlInit::InitStatic(*m_uiXml, "bottom_background", 0, &UIStaticBottom);

    //иконки с изображение нас и партнера по торговле
    AttachChild(&UIOurIcon);
    CUIXmlInit::InitStatic(*m_uiXml, "left_character_icon", 0, &UIOurIcon);
    AttachChild(&UIOthersIcon);
    CUIXmlInit::InitStatic(*m_uiXml, "right_character_icon", 0, &UIOthersIcon);
    UIOurIcon.AttachChild(&UICharacterInfoLeft);
    UICharacterInfoLeft.Init(0.0f, 0.0f, UIOurIcon.GetWidth(), UIOurIcon.GetHeight(), TRADE_CHARACTER_XML);
    UIOthersIcon.AttachChild(&UICharacterInfoRight);
    UICharacterInfoRight.Init(0.0f, 0.0f, UIOthersIcon.GetWidth(), UIOthersIcon.GetHeight(), TRADE_CHARACTER_XML);

    //основной фрейм диалога
    AttachChild(&UIDialogFrame);
    CUIXmlInit::InitFrameLine(*m_uiXml, "frame_line_window", 0, &UIDialogFrame);
    UIDialogFrame.UITitleText.SetElipsis(CUIStatic::eepEnd, 10);
    // Фрейм с нащими фразами
    AttachChild(&UIOurPhrasesFrame);
    CUIXmlInit::InitFrameLine(*m_uiXml, "frame_line_window", 1, &UIOurPhrasesFrame);
    UIOurPhrasesFrame.UITitleText.SetElipsis(CUIStatic::eepEnd, 10);

    //Ответы
    UIAnswersList = xr_new<CUIScrollView>();
    UIAnswersList->SetAutoDelete(true);
    UIDialogFrame.AttachChild(UIAnswersList);
    CUIXmlInit::InitScrollView(*m_uiXml, "answers_list", 0, UIAnswersList);
    UIAnswersList->SetWindowName("---UIAnswersList");

    //Вопросы
    UIQuestionsList = xr_new<CUIScrollView>();
    UIQuestionsList->SetAutoDelete(true);
    UIOurPhrasesFrame.AttachChild(UIQuestionsList);
    CUIXmlInit::InitScrollView(*m_uiXml, "questions_list", 0, UIQuestionsList);
    UIQuestionsList->SetWindowName("---UIQuestionsList");

    //кнопка перехода в режим торговли
    AttachChild(&UIToTradeButton);
    CUIXmlInit::Init3tButton(*m_uiXml, "button", 0, &UIToTradeButton);
    UIToTradeButton.SetWindowName("trade_btn");

    //Элементы автоматического добавления
    CUIXmlInit::InitAutoStatic(*m_uiXml, "auto_static", this);

    // шрифт для индикации имени персонажа в окне разговора
    CUIXmlInit::InitFont(*m_uiXml, "font", 0, m_iNameTextColor, m_pNameTextFont);

    CGameFont* pFont = NULL;
    CUIXmlInit::InitFont(*m_uiXml, "font", 1, m_uOurReplicsColor, pFont);

    SetWindowName("----CUITalkDialogWnd");

    Register(&UIToTradeButton);
    AddCallback("question_item", LIST_ITEM_CLICKED, fastdelegate::MakeDelegate(this, &CUITalkDialogWnd::OnQuestionClicked));
    AddCallback("trade_btn", BUTTON_CLICKED, fastdelegate::MakeDelegate(this, &CUITalkDialogWnd::OnTradeClicked));

    // Load sounds
    if (m_uiXml->NavigateToNode("action_sounds", 0))
    {
        XML_NODE* stored_root = m_uiXml->GetLocalRoot();
        m_uiXml->SetLocalRoot(m_uiXml->NavigateToNode("action_sounds", 0));

        create_ui_snd(sounds[eTalkSndOpen], m_uiXml->Read("snd_open", 0, nullptr));
        create_ui_snd(sounds[eTalkSndClose], m_uiXml->Read("snd_close", 0, nullptr));
        create_ui_snd(sounds[eTalkSndSay], m_uiXml->Read("snd_say", 0, nullptr));

        m_uiXml->SetLocalRoot(stored_root);
    }
}

#include "UIInventoryUtilities.h"

void CUITalkDialogWnd::Show()
{
    InventoryUtilities::SendInfoToActor("ui_talk");
    inherited::Show(true);
    inherited::Enable(true);

    ResetAll();
    PlaySnd(eTalkSndOpen);
}

void CUITalkDialogWnd::Hide()
{
    InventoryUtilities::SendInfoToActor("ui_talk_hide");
    inherited::Show(false);
    inherited::Enable(false);
    PlaySnd(eTalkSndClose);
}

void CUITalkDialogWnd::OnQuestionClicked(CUIWindow* w, void*)
{
    PlaySnd(eTalkSndSay);
    m_ClickedQuestionID = ((CUIQuestionItem*)w)->m_s_value;
    GetMessageTarget()->SendMessage(this, TALK_DIALOG_QUESTION_CLICKED);
}

void CUITalkDialogWnd::OnTradeClicked(CUIWindow* w, void*) { GetTop()->SendMessage(this, TALK_DIALOG_TRADE_BUTTON_CLICKED); }

//пересылаем сообщение родительскому окну для обработки
//и фильтруем если оно пришло от нашего дочернего окна
void CUITalkDialogWnd::SendMessage(CUIWindow* pWnd, s16 msg, void* pData) { CUIWndCallback::OnEvent(pWnd, msg, pData); }

void CUITalkDialogWnd::ClearAll()
{
    UIAnswersList->Clear();
    ClearQuestions();
}

void CUITalkDialogWnd::ClearQuestions() { UIQuestionsList->Clear(); }

void CUITalkDialogWnd::AddQuestion(LPCSTR str, LPCSTR value, int number)
{
    CUIQuestionItem* itm = xr_new<CUIQuestionItem>(m_uiXml, "question_item");
    std::string question_text{str};
    ++number; // zero-based index

    if (number <= 10)
    {
        if (Core.Features.test(xrCore::Feature::show_dialog_numbers))
        {
            if (itm->m_num_text)
            {
                string16 buff;
                sprintf_s(buff, "%d.", number == 10 ? 0 : number);
                itm->m_num_text->SetText(buff);
            }
            else
            {
                question_text = std::to_string(number == 10 ? 0 : number) + ". " + question_text;                
            }
        }

        itm->m_text->SetAccelerator(DIK_ESCAPE + number, 0);
    }

    itm->Init(value, question_text.c_str());
    itm->SetFadeDurationDefault();
    itm->Show(true);
    itm->SetWindowName("question_item");
    UIQuestionsList->AddWindow(itm, true);
    Register(itm);
}
#include "../game_news.h"
#include "../level.h"
#include "../actor.h"
#include "../alife_registry_wrappers.h"
void CUITalkDialogWnd::AddAnswer(LPCSTR SpeakerName, LPCSTR str, bool bActor)
{
    CUIAnswerItem* itm = xr_new<CUIAnswerItem>(m_uiXml, bActor ? "actor_answer_item" : "other_answer_item");
    itm->Init(str, SpeakerName);
    itm->SetFadeDurationDefault();
    itm->Show(true);
    UIAnswersList->AddWindow(itm, true);
    UIAnswersList->ScrollToEnd();

    GAME_NEWS_DATA news_data;
    xr_string str_;
    str_ = SpeakerName;
    str_ += " >> ";
    str_ += str;

    news_data.m_type = GAME_NEWS_DATA::eTalk;
    news_data.news_text = str_.c_str();
    //.	news_data.texture_name			= "ui\\ui_icons_npc";
    CUICharacterInfo& ci = bActor ? UICharacterInfoLeft : UICharacterInfoRight;

    news_data.texture_name = ci.IconName();
    news_data.tex_rect = ci.UIIcon().GetUIStaticItem().GetOriginalRect();
    news_data.tex_rect.x2 = news_data.tex_rect.width();
    news_data.tex_rect.y2 = news_data.tex_rect.height();
    // news_data.receive_time			= Level().GetGameTime();

    Actor()->PushNewsData(news_data);
    CUIGameSP* pGameSP = smart_cast<CUIGameSP*>(HUD().GetUI()->UIGame());
    if (pGameSP)
        pGameSP->PdaMenu->UIDiaryWnd->AddNews();
}

void CUITalkDialogWnd::AddIconedAnswer(LPCSTR text, LPCSTR texture_name, Frect texture_rect, LPCSTR templ_name)
{
    CUIAnswerItemIconed* itm = xr_new<CUIAnswerItemIconed>(m_uiXml, templ_name);
    itm->Init(text, texture_name, texture_rect);
    itm->SetFadeDurationDefault();
    itm->Show(true);
    UIAnswersList->AddWindow(itm, true);
    UIAnswersList->ScrollToEnd();
}

void CUITalkDialogWnd::AddItemAnswer(LPCSTR text, LPCSTR item_section, LPCSTR templ_name)
{
    CUIAnswerItemIconed* itm = xr_new<CUIAnswerItemIconed>(m_uiXml, templ_name);
    itm->InitItem(text, item_section);
    itm->SetFadeDurationDefault();
    itm->Show(true);
    UIAnswersList->AddWindow(itm, true);
    UIAnswersList->ScrollToEnd();
}
void CUITalkDialogWnd::SetOsoznanieMode(bool b)
{
    UIOurIcon.Show(!b);
    UIOthersIcon.Show(!b);

    UIAnswersList->Show(!b);
    UIDialogFrame.Show(!b);

    UIToTradeButton.Show(!b);
}

void CUITalkDialogWnd::PlaySnd(eSndAction a)
{
    if (sounds[a]._handle() && (!sounds[a]._feedback() /* || sounds[a].play_progress() > 0.3f*/))
        sounds[a].play_no_feedback(nullptr, sm_2D);
}

void CUIQuestionItem::SendMessage(CUIWindow* pWnd, s16 msg, void* pData) { CUIWndCallback::OnEvent(pWnd, msg, pData); }

CUIQuestionItem::CUIQuestionItem(CUIXml* xml_doc, LPCSTR path)
{
    m_text = xr_new<CUI3tButton>();
    m_text->SetAutoDelete(true);
    AttachChild(m_text);

    string512 str;
    CUIXmlInit xml_init;

    strcpy_s(str, path);
    xml_init.InitWindow(*xml_doc, str, 0, this);

    m_min_height = xml_doc->ReadAttribFlt(path, 0, "min_height", 15.0f);

    strconcat(sizeof(str), str, path, ":content_text");
    xml_init.Init3tButton(*xml_doc, str, 0, m_text);

    Register(m_text);
    m_text->SetWindowName("text_button");
    AddCallback("text_button", BUTTON_CLICKED, fastdelegate::MakeDelegate(this, &CUIQuestionItem::OnTextClicked));

    strconcat(sizeof(str), str, path, ":num_text");

    if (Core.Features.test(xrCore::Feature::show_dialog_numbers) && xml_doc->NavigateToNode(str, 0))
    {
        m_num_text = xr_new<CUIStatic>();
        m_num_text->SetAutoDelete(true);
        AttachChild(m_num_text);
        xml_init.InitStatic(*xml_doc, str, 0, m_num_text);
    }
}

void CUIQuestionItem::Init(LPCSTR val, LPCSTR text)
{
    m_s_value = val;
    m_text->SetText(text);
    m_text->AdjustHeightToText();
    float new_h = _max(m_min_height, m_text->GetWndPos().y + m_text->GetHeight());
    SetHeight(new_h);
}

void CUIQuestionItem::OnTextClicked(CUIWindow* w, void*) { GetMessageTarget()->SendMessage(this, LIST_ITEM_CLICKED, (void*)this); }

CUIAnswerItem::CUIAnswerItem(CUIXml* xml_doc, LPCSTR path)
{
    m_text = xr_new<CUIStatic>();
    m_text->SetAutoDelete(true);
    m_name = xr_new<CUIStatic>();
    m_name->SetAutoDelete(true);
    AttachChild(m_text);
    AttachChild(m_name);

    string512 str;
    CUIXmlInit xml_init;

    strcpy_s(str, path);
    xml_init.InitWindow(*xml_doc, str, 0, this);

    m_min_height = xml_doc->ReadAttribFlt(path, 0, "min_height", 15.0f);
    m_bottom_footer = xml_doc->ReadAttribFlt(path, 0, "bottom_footer", 0.0f);
    strconcat(sizeof(str), str, path, ":content_text");
    xml_init.InitStatic(*xml_doc, str, 0, m_text);

    strconcat(sizeof(str), str, path, ":name_caption");
    xml_init.InitStatic(*xml_doc, str, 0, m_name);
    SetAutoDelete(true);
}

void CUIAnswerItem::Init(LPCSTR text, LPCSTR name)
{
    m_name->SetText(name);
    m_text->SetText(text);
    m_text->AdjustHeightToText();
    float new_h = _max(m_min_height, m_text->GetWndPos().y + m_text->GetHeight());
    new_h += m_bottom_footer;
    SetHeight(new_h);
}

CUIAnswerItemIconed::CUIAnswerItemIconed(CUIXml* xml_doc, LPCSTR path) : CUIAnswerItem(xml_doc, path)
{
    m_icon = xr_new<CUIStatic>();
    m_icon->SetAutoDelete(true);
    AttachChild(m_icon);

    string512 str;
    CUIXmlInit xml_init;

    strconcat(sizeof(str), str, path, ":msg_icon");
    xml_init.InitStatic(*xml_doc, str, 0, m_icon);
}

void CUIAnswerItemIconed::Init(LPCSTR text, LPCSTR texture_name, Frect texture_rect)
{
    inherited::Init(text, "");
    m_icon->CreateShader(texture_name, "hud\\default");
    m_icon->GetUIStaticItem().SetOriginalRect(texture_rect.x1, texture_rect.y1, texture_rect.x2, texture_rect.y2);
    m_icon->TextureAvailable(true);
    m_icon->TextureOn();
    m_icon->SetStretchTexture(true);
}

void CUIAnswerItemIconed::InitItem(LPCSTR text, LPCSTR item_section)
{
    inherited::Init(text, "");
    m_icon->TextureOff();
    if (!is_cell_item_section(item_section))
    {
        Msg("! [%s] [%s] is not an item section", __FUNCTION__, item_section ? item_section : "");
        return;
    }
    CUICellItem* cell = create_cell_item(item_section);
    cell->SetAutoDelete(true);
    cell->SetWindowName(item_icon_cell_name);
    cell->InitIcon(m_icon);
}
