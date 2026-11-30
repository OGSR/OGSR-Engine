///////////////////////////////////////////////////////////////
// encyclopedia_article.h
// структура, хранящая и загружающая статьи в энциклопедию
///////////////////////////////////////////////////////////////

#pragma once

#include "encyclopedia_article_defs.h"
#include "xml_str_id_loader.h"
#include "shared_data.h"

#include "ui/UIStatic.h"

//////////////////////////////////////////////////////////////////////////
// SInfoPortionData: данные для InfoProtion
//////////////////////////////////////////////////////////////////////////
struct SArticleData : CSharedResource
{
    shared_str name;
    shared_str group;

    // картинка
    CUIStatic image;

    // текст статьи
    xr_string text;

    // секция ltx, откуда читать данные: an item section, its icon is the section's cell (CUIEncyclopediaArticleWnd::SetArticle)
    shared_str ltx;

    // there is an image: a texture, or the item icon of ltx (its 2D icon or its 3D model only)
    bool HasImage();

    // Тип статьи
    ARTICLE_DATA::EArticleType articleType;
    shared_str ui_template_name;
};

class CEncyclopediaArticle;

class CEncyclopediaArticle : public CSharedClass<SArticleData, shared_str, false>, public CXML_IdToIndex<CEncyclopediaArticle>
{
private:
    typedef CSharedClass<SArticleData, shared_str, false> inherited_shared;
    typedef CXML_IdToIndex<CEncyclopediaArticle> id_to_index;

    friend id_to_index;

public:
    CEncyclopediaArticle();
    virtual ~CEncyclopediaArticle();

    virtual void Load(shared_str str_id);

protected:
    shared_str m_ArticleId;
    virtual void load_shared(LPCSTR);
    static void InitXmlIdToIndex();

public:
    const shared_str Id() { return m_ArticleId; }
    SArticleData* data()
    {
        VERIFY(inherited_shared::get_sd());
        return inherited_shared::get_sd();
    }
};