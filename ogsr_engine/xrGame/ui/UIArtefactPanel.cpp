#include "StdAfx.h"
#include "UIArtefactPanel.h"
#include "UIInventoryUtilities.h"
#include "UIXmlInit.h"
#include "../artifact.h"
#include "UICellItem.h"
#include "UICellItemFactory.h"

void CUIArtefactPanel::InitFromXML(CUIXml& xml, LPCSTR path, int index)
{
    CUIXmlInit::InitWindow(xml, path, index, this);
    m_cell_size.x = xml.ReadAttribFlt(path, index, "cell_width");
    m_cell_size.y = xml.ReadAttribFlt(path, index, "cell_height");
    m_fScale = xml.ReadAttribFlt(path, index, "scale");
}

void CUIArtefactPanel::InitIcons(const TIItemContainer& artefacts)
{
    xr_vector<shared_str> sections;
    for (const auto& art : artefacts)
        if (const auto artefact = smart_cast<CArtefact*>(art))
            sections.push_back(artefact->cNameSect());

    // the same artefacts in the same order (the panel is set again on every belt change): the cells stay
    if (sections == m_sections)
        return;
    m_sections = std::move(sections);

    DetachAll();

    const float iIndent = 1.0f;
    const float _s = m_cell_size.x / m_cell_size.y;
    float x = 0.0f;

    for (const shared_str& section : m_sections)
    {
        CIconParams params(section);
        const Frect& r = params.original_rect();
        const float iHeight = m_fScale * (r.bottom - r.top);
        const float iWidth = _s * m_fScale * (r.right - r.left);

        CUICellItem* cell = create_cell_item(section);
        cell->SetAutoDelete(true);
        cell->SetIconOnly(true);
        cell->SetWndRect(x, 0.0f, iWidth, iHeight);
        AttachChild(cell);

        x = x + iIndent + iWidth;
    }
}
