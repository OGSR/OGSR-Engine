#include "stdafx.h"
#include "UIEncyclopediaArticleWnd.h"
#include "UIStatic.h"
#include "../encyclopedia_article.h"
#include "UIXmlInit.h"
#include "../string_table.h"
#include "UICellItem.h"
#include "UICellItemFactory.h"

CUIEncyclopediaArticleWnd::CUIEncyclopediaArticleWnd() : m_Article(NULL) {}

CUIEncyclopediaArticleWnd::~CUIEncyclopediaArticleWnd() {}

void CUIEncyclopediaArticleWnd::Init(LPCSTR xml_name, LPCSTR start_from)
{
    CUIXml uiXml;
    bool xml_result = uiXml.Init(CONFIG_PATH, UI_PATH, xml_name);
    R_ASSERT3(xml_result, "xml file not found", xml_name);

    CUIXmlInit xml_init;

    string512 str;

    strcpy_s(str, sizeof(str), start_from);
    xml_init.InitWindow(uiXml, str, 0, this);

    strconcat(sizeof(str), str, start_from, ":image");
    m_UIImage = xr_new<CUIStatic>();
    m_UIImage->SetAutoDelete(true);
    xml_init.InitStatic(uiXml, str, 0, m_UIImage);
    AttachChild(m_UIImage);

    strconcat(sizeof(str), str, start_from, ":text_cont");
    m_UIText = xr_new<CUIStatic>();
    m_UIText->SetAutoDelete(true);
    xml_init.InitStatic(uiXml, str, 0, m_UIText);
    AttachChild(m_UIText);
}

void CUIEncyclopediaArticleWnd::SetArticle(CEncyclopediaArticle* article)
{
    // the previous article's item icon
    m_UIImage->DetachAll();
    if (article->data()->image.TextureAvailable())
    {
        m_UIImage->SetWndSize(article->data()->image.GetWndSize());
        const shared_str& ltx = article->data()->ltx;
        if (is_cell_item_section(ltx.c_str()))
        {
            // an item's icon: the section's cell in icon mode (its 3D model or 2D icon) at its inventory size in the middle of the image
            m_UIImage->TextureOff();
            CUICellItem* cell = create_cell_item(ltx);
            cell->SetAutoDelete(true);
            cell->SetWindowName(item_icon_cell_name);
            cell->InitIcon(m_UIImage, 1.f);
        }
        else
        {
            m_UIImage->SetShader(article->data()->image.GetShader());
            m_UIImage->SetOriginalRect(article->data()->image.GetStaticItem()->GetOriginalRect());
            m_UIImage->TextureOn();
        }

        float img_x = (GetWidth() - m_UIImage->GetWidth()) / 2.0f;
        img_x = _max(0.0f, img_x);
        m_UIImage->SetWndPos(img_x, m_UIImage->GetWndPos().y);
    };
    m_UIText->SetText(*CStringTable().translate(article->data()->text.c_str()));
    m_UIText->AdjustHeightToText();

    AdjustLauout();
}

void CUIEncyclopediaArticleWnd::AdjustLauout()
{
    m_UIText->SetWndPos(m_UIText->GetWndPos().x, m_UIImage->GetWndPos().y + m_UIImage->GetHeight());
    SetHeight(m_UIImage->GetWndPos().y + m_UIImage->GetHeight() + m_UIText->GetHeight());
}

void CUIEncyclopediaArticleWnd::SetArticle(LPCSTR article)
{
    CEncyclopediaArticle A;
    A.Load(article);
    SetArticle(&A);
}
