#pragma once
#include "UIDragDropListEx.h"

class CUIOutfitDragDropList : public CUIDragDropListEx
{
    typedef CUIDragDropListEx inherited;
    CUIStatic* m_background;
    shared_str m_default_outfit;
    void SetOutfit(CUICellItem* itm);

    // outfit_slot_style_3d: модель актора на m_background вместо иконки; пересобирается, когда меняется визуал или оружие в руках
    // (m_actor_model_key)
    xr_string m_actor_model_key;
    void UpdateActorModel();
    Frect ModelArea(); // площадь модели в координатах списка: шире него, по центру

    // мышь над моделью: ПКМ зажать и тянуть - поворот, колесо - зум
    float m_actor_model_yaw{};
    int m_zoom_steps{}; // шаги колеса (+1 - на 10% ближе): модель пересобирается без сброса зума
    bool m_rotating{};
    Fvector2 m_rotate_prev{};
    void UpdateRotation();

    // ui_outfit_anim (консоль, подбор анимаций): эта анимация по кругу вместо обычных
    shared_str m_preview_anim;
    bool m_preview_free{}; // тело тоже двигается (без HoldPoseExcept)

public:
    CUIOutfitDragDropList();
    virtual ~CUIOutfitDragDropList();

    virtual void SetItem(CUICellItem* itm); // auto
    virtual void SetItem(CUICellItem* itm, Fvector2 abs_pos); // start at cursor pos
    virtual void SetItem(CUICellItem* itm, Ivector2 cell_pos); // start at cell
    virtual CUICellItem* RemoveItem(CUICellItem* itm, bool force_root);
    virtual void Draw();
    virtual void Update();
    virtual bool OnMouse(float x, float y, EUIMessages mouse_action);
    void SetDefaultOutfit(LPCSTR default_outfit);

    // консольная ui_outfit_anim: name - по кругу (free - тело тоже двигается), пустое - обычные анимации; подсказки - анимации модели
    static void PreviewAnim(LPCSTR name, bool free);
    static void FillAnimTips(xr_vector<shared_str>& tips);
};