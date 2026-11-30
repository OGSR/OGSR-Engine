#pragma once
#include "inventory_space.h"
#include "GameObject.h"

// a container the actor searches through the actor menu (mmDeadBodySearch): a stash (CInventoryBox) or a car's trunk (CCar)
class IInventoryBox
{
public:
    xr_vector<u16> m_items;

protected:
    bool m_in_use{};
    bool m_can_take{true};
    bool m_closed{};

    // GE_OWNERSHIP_TAKE / REJECT (and the trade variants) on the owner object
    void ProcessEvent(CGameObject* self, NET_Packet& P, u16 type);
    virtual void OnInUse(bool status) {}

public:
    virtual ~IInventoryBox() = default;

    virtual CGameObject& object() = 0;
    // how far from the object's position the actor may stand with the menu open
    virtual float UseDistance() { return 3.f; }

    void AddAvailableItems(TIItemContainer& items_container) const;
    bool IsEmpty() const { return m_items.empty(); }

    void set_in_use(bool status)
    {
        if (m_in_use != status)
        {
            m_in_use = status;
            OnInUse(status);
        }
    }
    bool in_use() const { return m_in_use; }

    bool can_take() const { return m_can_take; }
    bool closed() const { return m_closed; }
};

class CInventoryBox : public CGameObject, public IInventoryBox
{
    typedef CGameObject inherited;

public:
    CInventoryBox();
    virtual ~CInventoryBox();

    virtual void OnEvent(NET_Packet& P, u16 type);
    virtual BOOL net_Spawn(CSE_Abstract* DC);
    virtual void net_Destroy();
    virtual void net_Relcase(CObject* O);
    virtual void UpdateCL();

    CGameObject& object() override { return *this; }

    void set_can_take(bool status);
    void set_closed(bool status, LPCSTR reason);

protected:
    void SE_update_status();
};
