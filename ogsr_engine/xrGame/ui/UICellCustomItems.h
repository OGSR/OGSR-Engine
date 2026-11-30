#pragma once
#include "UICellItem.h"
#include "../Weapon.h"

class CUIInventoryCellItem : public CUICellItem
{
    typedef CUICellItem inherited;

protected:
    // an icon of the item outside the lists (create_icon_cell_item): forgets the item when it is destroyed (ForgetItem)
    bool m_icon_of_item{};

public:
    CUIInventoryCellItem(CInventoryItem* itm, bool icon = false);
    // a cell of an item section without an object (create_cell_item(section)): an icon (script UI, HUD, PDA)
    CUIInventoryCellItem(const shared_str& section);
    ~CUIInventoryCellItem() override;

    // the item is being destroyed: the icons made of it no longer point to it
    static void ForgetItem(const CInventoryItem* itm);

    virtual bool EqualTo(CUICellItem* itm);
    virtual void UpdateItemText();
    CUIDragItem* CreateDragItem();
    virtual bool IsHelper();
    virtual void SetIsHelper(bool is_helper);
    bool IsHelperOrHasHelperChild();
    virtual void OnFocusReceive();
    virtual void OnFocusLost();
    virtual bool OnMouseAction(float x, float y, EUIMessages action) override;
    void Update();
    CInventoryItem* object() { return (CInventoryItem*)m_pData; }
};

class CUIAmmoCellItem : public CUIInventoryCellItem
{
    typedef CUIInventoryCellItem inherited;

protected:
    virtual void UpdateItemText();

public:
    CUIAmmoCellItem(CWeaponAmmo* itm, bool icon = false);
    CUIAmmoCellItem(const shared_str& section);

    u32 CalculateAmmoCount();
    virtual bool EqualTo(CUICellItem* itm);
    virtual CUIDragItem* CreateDragItem();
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

protected:
    CUIStatic* m_addons[eMaxAddon]{};
    Fvector2 m_addon_offset[eMaxAddon]{};
    // the addons of a cell of a section (*_status = 2 and *_name in the section, the scope the first of scopes_sect); a cell of an object:
    // the object's
    shared_str m_addon_names[eMaxAddon];
    void InitAddonsFromSection(const shared_str& section);
    void CreateIcon(eAddonType, CIconParams& params);
    void DestroyIcon(eAddonType);
    CUIStatic* GetIcon(eAddonType) const;
    shared_str AddonName(eAddonType t);
    void UpdateAddon(eAddonType t, bool attached, bool reinit);
    void InitAddon(CUIStatic* s, CIconParams& params, Fvector2 offset, bool b_rotate);
    void InitAllAddons(CUIStatic* s_silencer, CUIStatic* s_scope, CUIStatic* s_launcher, bool b_vertical);
    void LayoutCell(bool vertical) override;
    // the attached addons: the object's, without one (a cell of a section, a forgotten item) Params().is_*
    bool is_scope();
    bool is_silencer();
    bool is_launcher();

public:
    CUIWeaponCellItem(CWeapon* itm, bool icon = false);
    CUIWeaponCellItem(const shared_str& section);
    ~CUIWeaponCellItem() override = default;

    // the world model with the attached addons ([ui3d_cell_icons] weapons); the addon icons hidden meanwhile
    bool Allows3DIcon() const override { return cell_icons().weapons; }
    void Setup3DModel(CUIModel& m) override;
    u64 Icon3DState() override;

    virtual void Update();
    virtual void Draw();
    virtual void SetTextureColor(u32 color);

    CWeapon* object() { return (CWeapon*)m_pData; }
    virtual void OnAfterChild(CUIDragDropListEx* parent_list);
    virtual CUIDragItem* CreateDragItem();
    virtual bool EqualTo(CUICellItem* itm);
    CUIStatic* get_addon_static(u32 idx) { return m_addons[idx]; }
};

// a cell of a creature section (create_cell_item(section), a mutant; not an inventory item): its model alive in an idle motion, rendered
// every frame, nothing without the model (no 2D icon). The section's optional lines: ui3d_icon_anim (the motion; default stand_idle_0 or the
// first idle one of the model), ui3d_icon_rotation (default a three-quarter view), ui3d_icon_projection (default perspective), ui3d_icon_fov,
// ui3d_icon_scale, ui3d_icon_cell (the cell's shape for InitIcon; default 2, 1)
class CUICreatureCellItem : public CUICellItem
{
protected:
    void Setup3DModel(CUIModel& m) override;
    void Pose3DModel(CUIModel& m, bool vertical) override {}
    float Cell3DScale() const override { return 1.3f; } // a moving model's frame is its bones' box, looser than the mesh; ui3d_icon_scale on top

public:
    CUICreatureCellItem(const shared_str& section);

    bool Allows3DIcon() const override { return true; }
};

// a creature section's model as CUICreatureCellItem shows it (the lines above): the visual, the view and the idle motion; nothing without a model
void setup_creature_model(CUIModel& m, LPCSTR section);

class CBuyItemCustomDrawCell : public ICustomDrawCellItem
{
    CGameFont* m_pFont;
    string16 m_string;

public:
    CBuyItemCustomDrawCell(LPCSTR str, CGameFont* pFont);
    virtual void OnDraw(CUICellItem* cell);
};
