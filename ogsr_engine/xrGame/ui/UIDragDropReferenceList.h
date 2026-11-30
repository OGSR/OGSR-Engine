#pragma once
#include "UIDragDropListEx.h"
#include "../../xrServerEntities/inventory_space.h"
class CInventoryOwner;

class CUIDragDropReferenceList : public CUIDragDropListEx
{
private:
    typedef CUIDragDropListEx inherited;
    typedef xr_vector<CUIStatic*> ITEMS_REFERENCES_VEC;
    typedef ITEMS_REFERENCES_VEC::iterator ITEMS_REFERENCES_VEC_IT;
    ITEMS_REFERENCES_VEC m_references;

public:
    CUIDragDropReferenceList();
    virtual ~CUIDragDropReferenceList();
    virtual void SetItem(CUICellItem* itm);
    virtual void SetItem(CUICellItem* itm, Fvector2 abs_pos);
    virtual void SetItem(CUICellItem* itm, Ivector2 cell_pos);
    virtual CUICellItem* RemoveItem(CUICellItem* itm, bool force_root);

    void Initialize(bool is_horizontal = true);
    CUICellContainer* GetContainer() { return m_container; };
    void LoadItemTexture(LPCSTR section, Ivector2 cell_pos);
    void ReloadReferences(CInventoryOwner* pActor);

    bool horizontal = true;

    virtual void OnItemDBClick(CUIWindow* w, void* pData);
    virtual void OnItemDrop(CUIWindow* w, void* pData);
};