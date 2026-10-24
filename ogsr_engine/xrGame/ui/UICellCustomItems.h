#pragma once
#include "UICellItem.h"
#include "../Weapon.h"

class CUIInventoryCellItem : public CUICellItem
{
    typedef CUICellItem inherited;

protected:
    bool b_auto_drag_childs;
    // the item's m_cell_item is this cell (an inventory list's cell, create_cell_item(itm)); an icon of the item (create_icon_cell_item)
    // leaves it to the list's cell, and forgets the item when it is destroyed (ForgetItem)
    bool m_bound{};

public:
    CUIInventoryCellItem(CInventoryItem* itm, bool bind = true);
    // a cell of an item section without an object (create_cell_item(section)): an icon (script UI, HUD, PDA)
    CUIInventoryCellItem(const shared_str& section);
    virtual void Update();
    virtual bool EqualTo(CUICellItem* itm);
    virtual CUIDragItem* CreateDragItem();
    CInventoryItem* object() { return static_cast<CInventoryItem*>(m_pData); }

    // the item is being destroyed: the icons made of it (not bound) no longer point to it
    static void ForgetItem(const CInventoryItem* itm);

    // Real Wolf: Для коллбеков. 25.07.2014.
    virtual void OnFocusReceive();
    virtual void OnFocusLost();
    virtual bool OnMouse(float, float, EUIMessages);
    // Real Wolf: Для метода get_cell_item(). 25.07.2014.
    virtual ~CUIInventoryCellItem();
};

class CUIAmmoCellItem : public CUIInventoryCellItem
{
    typedef CUIInventoryCellItem inherited;

public:
    CUIAmmoCellItem(CWeaponAmmo* itm, bool bind = true);
    CUIAmmoCellItem(const shared_str& section);
    virtual ~CUIAmmoCellItem() = default;

    virtual void Update();
    virtual void UpdateItemText() override;
    virtual bool EqualTo(CUICellItem* itm);
    CWeaponAmmo* object() { return static_cast<CWeaponAmmo*>(m_pData); }
    bool Allows3DIcon() const override { return cell_icons().ammo; }
};

class CUIWeaponCellItem : public CUIInventoryCellItem
{
    typedef CUIInventoryCellItem inherited;

public:
    enum eAddonType
    {
        eSilencer = 0,
        eScope,
        eLauncher,
        eMaxAddon
    };
    CUIStatic* m_addons[eMaxAddon];

protected:
    Fvector2 m_addon_offset[eMaxAddon];
    // the addons the weapon may take (the object's, or the section's *_status = 2 and *_name); the scope follows the object's
    shared_str m_addon_names[eMaxAddon];
    void InitAddonsFromSection(const shared_str& section);
    void CreateIcon(eAddonType, CIconParams& params);
    void DestroyIcon(eAddonType);
    CUIStatic* GetIcon(eAddonType);
    const shared_str& AddonName(eAddonType t);
    void UpdateAddon(eAddonType t, bool attached, bool reinit);
    void InitAddon(CUIStatic* s, CIconParams& params, Fvector2 offset, bool b_rotate);
    void InitAllAddons(CUIStatic* s_silencer, CUIStatic* s_scope, CUIStatic* s_launcher, bool b_vertical);
    void LayoutCell(const Fvector2& cell_size, bool vertical) override;
    // the attached addons: the object's, without one (a cell of a section, a forgotten item) Params().is_*
    bool is_scope();
    bool is_silencer();
    bool is_launcher();

public:
    CUIWeaponCellItem(CWeapon* itm, bool bind = true);
    CUIWeaponCellItem(const shared_str& section);
    virtual ~CUIWeaponCellItem();

    // the world model with the attached addons ([ui3d_cell_icons] weapons); the addon icons hidden meanwhile
    bool Allows3DIcon() const override { return cell_icons().weapons; }
    void Setup3DModel(CUIModel& m) override;
    u64 Icon3DState() override;

    virtual void Update();
    CWeapon* object() { return (CWeapon*)m_pData; }
    virtual void OnAfterChild(CUIDragDropListEx* parent_list);
    CUIDragItem* CreateDragItem();
    virtual bool EqualTo(CUICellItem* itm);
    CUIStatic* get_addon_static(u32 idx) { return m_addons[idx]; }
    Fvector2 get_addon_offset(u32 idx) { return m_addon_offset[idx]; }
};
