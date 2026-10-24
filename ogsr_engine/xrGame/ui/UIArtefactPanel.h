#pragma once
#include "UIWindow.h"
#include "../inventory_space.h"

class CUIXml;
class CArtefact;

// the belt's artefacts on the HUD in a row, each the size of its inventory icon x scale: a cell of its section in icon mode (its 3D model
// or its 2D icon), the cells kept while the belt shows the same artefacts
class CUIArtefactPanel : public CUIWindow
{
public:
    CUIArtefactPanel() = default;
    ~CUIArtefactPanel() = default;

    virtual void InitIcons(const TIItemContainer& artefacts);
    void InitFromXML(CUIXml& xml, LPCSTR path, int index);

protected:
    float m_fScale;
    Fvector2 m_cell_size;
    xr_vector<shared_str> m_sections; // the artefacts the cells show, in order
};
