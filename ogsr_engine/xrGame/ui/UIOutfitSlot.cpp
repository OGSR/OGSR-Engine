#include "stdafx.h"
#include "UIOutfitSlot.h"
#include "UIStatic.h"
#include "UICellItem.h"
#include "../CustomOutfit.h"
#include "../actor.h"
#include "UIInventoryUtilities.h"
#include "UIModel.h"
#include "../UICursor.h"
#include "../ui_base.h"
#include "../xr_level_controller.h"
#include "../../xr_3da/xr_input.h"
#include "../Weapon.h"
#include "../inventory.h"
// outfit_slot_style_3d: в слоте модель актора; рисуется на m_background, как иконка старого режима (old_outfit_slot_style)
static bool outfit_slot_3d() { return Core.Features.test(xrCore::Feature::outfit_slot_style_3d); }
static bool outfit_slot_background() { return Core.Features.test(xrCore::Feature::old_outfit_slot_style) || outfit_slot_3d(); }
// список слота костюма инвентаря, для консольной ui_outfit_anim
static CUIOutfitDragDropList* g_outfit_slot{};

CUIOutfitDragDropList::CUIOutfitDragDropList()
{
    m_background = xr_new<CUIStatic>();
    m_background->SetAutoDelete(true);
    if (outfit_slot_background())
        AttachChild(m_background);
    m_default_outfit = "npc_icon_without_outfit";
    g_outfit_slot = this;
}

CUIOutfitDragDropList::~CUIOutfitDragDropList()
{
    if (g_outfit_slot == this)
        g_outfit_slot = nullptr;
}

#include "../level.h"
#include "../game_base_space.h"

void CUIOutfitDragDropList::SetOutfit(CUICellItem* itm)
{
    /*
    static Fvector2 fNoOutfit			= pSettings->r_fvector2(m_default_outfit, "full_scale_icon");
    Frect								r;
    r.x1								= fNoOutfit.x*ICON_GRID_WIDTH;
    r.y1								= fNoOutfit.y*ICON_GRID_HEIGHT;
    r.x2								= r.x1+CHAR_ICON_FULL_WIDTH*ICON_GRID_WIDTH;
    r.y2								= r.y1+CHAR_ICON_FULL_HEIGHT*ICON_GRID_HEIGHT;
    */
    // модель актора (outfit_slot_style_3d) - на своей, более широкой площади (SetModelArea), иконка - на списке
    if (m_background->GetModel())
    {
        const Frect area = ModelArea();
        m_background->Init(area.left, area.top, area.width(), area.height());
    }
    else
        m_background->Init(0, 0, GetWidth(), GetHeight());

    m_background->SetStretchTexture(true);

    {
        if (itm)
        {
            PIItem _iitem = (PIItem)itm->m_pData;
            CCustomOutfit* pOutfit = smart_cast<CCustomOutfit*>(_iitem);
            VERIFY(pOutfit);
            /*
            r.lt			= pOutfit->GetIconPos();
            r.x1			*= ICON_GRID_WIDTH;
            r.y1			*= ICON_GRID_HEIGHT;
            */
            m_background->InitTexture(pOutfit->GetFullIconName().c_str());
        }
        else
        {
            m_background->InitTexture("npc_icon_without_outfit");
        }
        /*
        r.x2			= r.x1+CHAR_ICON_FULL_WIDTH*ICON_GRID_WIDTH;
        r.y2			= r.y1+CHAR_ICON_FULL_HEIGHT*ICON_GRID_HEIGHT;

        m_background->SetShader				(InventoryUtilities::GetCharIconsShader());
        m_background->SetOriginalRect		(r);
        */
    }

    m_background->TextureAvailable(true);
    m_background->TextureOn();
}

void CUIOutfitDragDropList::SetDefaultOutfit(LPCSTR default_outfit) { m_default_outfit = default_outfit; }

void CUIOutfitDragDropList::SetItem(CUICellItem* itm)
{
    if (itm)
        inherited::SetItem(itm);
    SetOutfit(itm);
}

void CUIOutfitDragDropList::SetItem(CUICellItem* itm, Fvector2 abs_pos)
{
    if (itm)
        inherited::SetItem(itm, abs_pos);
    SetOutfit(itm);
}

void CUIOutfitDragDropList::SetItem(CUICellItem* itm, Ivector2 cell_pos)
{
    if (itm)
        inherited::SetItem(itm, cell_pos);
    SetOutfit(itm);
}

CUICellItem* CUIOutfitDragDropList::RemoveItem(CUICellItem* itm, bool force_root)
{
    VERIFY(!force_root);
    CUICellItem* ci = inherited::RemoveItem(itm, force_root);
    SetOutfit(NULL);
    return ci;
}

void CUIOutfitDragDropList::Draw()
{
    if (outfit_slot_background())
        m_background->Draw();
    else
        inherited::Draw();
}

void CUIOutfitDragDropList::Update()
{
    inherited::Update();

    if (outfit_slot_3d())
    {
        UpdateActorModel();
        UpdateRotation();
    }
}

bool CUIOutfitDragDropList::OnMouse(float x, float y, EUIMessages mouse_action)
{
    // мышь над моделью актора: ПКМ зажать и тянуть - поворот (меню костюма по ПКМ в слоте больше нет), колесо - зум
    CUIModel* model = m_background->GetModel();
    if (model && model->HasVisual())
    {
        switch (mouse_action)
        {
        case WINDOW_RBUTTON_DOWN:
            m_rotating = true;
            m_rotate_prev = GetUICursor()->GetCursorPosition();
            return true;
        case WINDOW_MOUSE_WHEEL_UP:
        case WINDOW_MOUSE_WHEEL_DOWN: {
            const int steps = std::clamp(m_zoom_steps + (mouse_action == WINDOW_MOUSE_WHEEL_UP ? 1 : -1), 0, 7);
            model->UserZoom(static_cast<float>(steps - m_zoom_steps));
            m_zoom_steps = steps;
            return true;
        }
        default: break;
        }
    }
    return inherited::OnMouse(x, y, mouse_action);
}

void CUIOutfitDragDropList::UpdateRotation()
{
    if (!m_rotating)
        return;

    CUIModel* model = m_background->GetModel();
    if (!model || !model->HasVisual() || !pInput->iGetAsyncKeyState(MOUSE_2))
    {
        m_rotating = false; // ПКМ отпустили
        return;
    }

    const Fvector2 cursor = GetUICursor()->GetCursorPosition();
    m_actor_model_yaw += (cursor.x - m_rotate_prev.x) * 0.02f; // радиан на точку UI: полный оборот - около 300 точек
    m_rotate_prev = cursor;
    model->SetHPB(Fvector{PI + m_actor_model_yaw, 0.f, 0.f});
}

void CUIOutfitDragDropList::UpdateActorModel()
{
    CActor* actor = Actor();
    if (!actor || !actor->Visual())
    {
        // актора ещё нет (окно создаётся раньше него): старая иконка
        if (m_background->GetModel())
        {
            m_background->RemoveModel();
            m_background->ResetOriginalRect(); // рамка осталась от тайла модели в атласе
            m_actor_model_key.clear();
            m_rotating = false;
            SetOutfit(ItemsCount() ? GetItemIdx(0) : nullptr);
        }
        return;
    }

    // что видно на модели: визуал (меняется с костюмом), оружие в руках с аддонами и анимация ui_outfit_anim; модель пересобирается,
    // только когда это меняется
    CWeapon* wpn = smart_cast<CWeapon*>(actor->inventory().ActiveItem());
    xr_string key = actor->cNameVisual().c_str();
    if (wpn)
    {
        key += "|";
        key += wpn->cNameSect().c_str();
        key += wpn->IsScopeAttached() ? "s" : "-";
        key += wpn->IsSilencerAttached() ? "m" : "-";
        key += wpn->IsGrenadeLauncherAttached() ? "g" : "-";
    }
    if (m_preview_anim.size())
    {
        key += "#";
        key += m_preview_anim.c_str();
        key += m_preview_free ? "f" : "-";
    }
    if (key == m_actor_model_key)
        return;
    m_actor_model_key = key;

    // [outfit_slot_3d] (необязательная секция в конфигах): подбор вида без пересборки движка
    constexpr LPCSTR sect = "outfit_slot_3d";

    CUIModel& model = m_background->Model();
    const Frect area = ModelArea(); // модель - на площади шире списка
    m_background->Init(area.left, area.top, area.width(), area.height());
    model.SetVisual(actor->cNameVisual().c_str(), false);
    model.SetProjection(false, READ_IF_EXISTS(pSettings, r_float, sect, "fov", 20.f)); // SetVisual сбрасывает проекцию, масштаб и зум
    model.SetScale(READ_IF_EXISTS(pSettings, r_float, sect, "scale", 1.f)); // 1 - модель вписана в слот
    model.SetZoomRange(1.f, 2.f);
    model.UserZoom(static_cast<float>(m_zoom_steps));
    model.SetHeadingFrame(true); // поворот мышью не двигает и не масштабирует модель
    model.SetHPB(Fvector{PI + m_actor_model_yaw, 0.f, 0.f}); // лицом к камере + поворот мышью

    // оружие в руках: его модель с аддонами на костях рук, как у сталкеров (position / orientation оружия)
    if (wpn)
        model.AddWeaponAttach(wpn->cNameSect().c_str(), false, wpn->IsScopeAttached() ? wpn->GetScopeName().c_str() : "", wpn->IsSilencerAttached(),
                              wpn->IsGrenadeLauncherAttached());

    // анимация сталкеров по кругу: ui_outfit_anim, иначе по слоту анимаций оружия N в руках (0 - без оружия) - anim_<N> из [outfit_slot_3d] или
    // подобранная по умолчанию; нет такой у модели - как без оружия
    const auto slot_anim = [&](u32 n, string128& name) {
        string32 line;
        xr_sprintf(line, "anim_%u", n);
        if (pSettings->line_exist(sect, line))
            xr_strcpy(name, pSettings->r_string(sect, line));
        else if (n == 0)
            xr_strcpy(name, "idle_0_idle_3"); // отряхивает ладони
        else if (n == 1)
            xr_strcpy(name, "idle_1_idle_0");
        else if (n == 2)
            xr_strcpy(name, "idle_2_idle_4");
        else
            xr_sprintf(name, "idle_%u_idle_0", n);
        return model.HasAnimation(name);
    };
    string128 anim;
    bool hold = !m_preview_free;
    if (m_preview_anim.size())
        xr_strcpy(anim, m_preview_anim.c_str());
    else
    {
        if (!slot_anim(wpn ? wpn->animation_slot() : 0, anim))
            slot_anim(0, anim);
        hold = !!READ_IF_EXISTS(pSettings, r_bool, sect, "hold_body", true);
    }

    model.SetIdleAnimation(anim);
    if (!model.PlayAnimation(anim, true, 0.f, 1.f))
    {
        // в визуале нет такой анимации: стойка актора
        model.PlayCycle("norm_idle_1");
        model.PlayCycle("norm_torso_0_aim_0");
    }
    else if (hold)
    {
        // таз, спина и ноги - в позе начала анимации, двигаются только руки и голова: анимации сталкеров переносят вес и раскачивают
        // корпус, модель в слоте от этого "штормит"
        model.HoldPoseExcept({"bip01_l_clavicle", "bip01_r_clavicle", "bip01_neck"});
    }
    if (m_preview_anim.size())
        Msg("~ [ui_outfit_anim] %s%s", anim, hold ? "" : " (free)");

    // dump_anims = true: все анимации визуала в лог
    if (READ_IF_EXISTS(pSettings, r_bool, sect, "dump_anims", false))
        for (u32 i = 0; i < model.GetAnimationCount(); ++i)
            Msg("* [%s] [%s] anim: %s", __FUNCTION__, actor->cNameVisual().c_str(), model.GetAnimationName(i));
}

Frect CUIOutfitDragDropList::ModelArea()
{
    // площадь модели актора: шире списка, чтобы руки и оружие при зуме не резались по его краям; по центру списка, ширина - area_aspect
    // от высоты ([outfit_slot_3d], по умолчанию 0.85)
    const float aspect = READ_IF_EXISTS(pSettings, r_float, "outfit_slot_3d", "area_aspect", 0.85f);
    const float w = std::max(GetWidth(), GetHeight() * aspect);
    const float x = (GetWidth() - w) * 0.5f;
    return Frect().set(x, 0.f, x + w, GetHeight());
}

void CUIOutfitDragDropList::PreviewAnim(LPCSTR name, bool free)
{
    if (!g_outfit_slot)
        return;
    g_outfit_slot->m_preview_anim = name ? name : "";
    g_outfit_slot->m_preview_free = free;
}

void CUIOutfitDragDropList::FillAnimTips(xr_vector<shared_str>& tips)
{
    const CUIModel* model = g_outfit_slot ? g_outfit_slot->m_background->GetModel() : nullptr;
    if (!model || !model->HasVisual())
        return;
    for (u32 i = 0; i < model->GetAnimationCount(); ++i)
        tips.push_back(model->GetAnimationName(i));
}
