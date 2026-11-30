#pragma once
#include "inventory_item_object.h"
#include "../xr_3da/Feel_Touch.h"
#include "HudSound.h"
#include "CustomZone.h"
#include "Artefact.h"
#include "ai_sounds.h"
#include "CustomDetectorZones.h"

class CUIArtefactDetectorBase;

class CCustomDetector : public CHudItemObject
{
    typedef CHudItemObject inherited;

protected:
    CUIArtefactDetectorBase* m_ui{};
    bool m_bFastAnimMode{};
    bool m_bNeedActivation{};

public:
    CCustomDetector();
    virtual ~CCustomDetector();

    virtual BOOL net_Spawn(CSE_Abstract* DC) override;
    virtual void Load(LPCSTR section) override;

    virtual void OnH_A_Chield() override;
    virtual void OnH_B_Independent(bool just_before_destroy) override;

    virtual void shedule_Update(u32 dt) override;
    virtual void UpdateCL() override;

    bool IsWorking() const;

    virtual void OnMoveToSlot(const SInvItemPlace& prev) override;
    virtual void OnMoveToRuck(const SInvItemPlace& prev) override;

    virtual void OnActiveItem() override;
    virtual void OnHiddenItem() override;
    virtual void OnStateSwitch(u32 S, u32 oldState) override;
    virtual void OnAnimationEnd(u32 state) override;
    virtual void UpdateXForm() override;

    void ToggleDetector(bool bFastMode);
    void HideDetector(bool bFastMode);
    void ShowDetector(bool bFastMode);
    virtual void ForceHide();
    float m_fAfDetectRadius;
    virtual bool CheckCompatibility(CHudItem* itm) override;

    virtual u32 ef_detector_type() const override { return 1; }

protected:
    bool CheckCompatibilityInt(CHudItem* itm, u16* slot_to_activate);
    void TurnDetectorInternal(bool b);
    //void UpdateNightVisionMode(bool b_off);
    void UpdateVisibility();
    virtual void UpfateWork();
    virtual void UpdateAf() {}
    virtual void CreateUI() {}

    bool m_bWorking;
    float m_fAfVisRadius;

    CAfList m_artefacts;

    virtual size_t GetWeaponTypeForCollision() const override { return Detector; }
    virtual Fvector GetPositionForCollision() override;
    virtual Fvector GetDirectionForCollision() override;
};