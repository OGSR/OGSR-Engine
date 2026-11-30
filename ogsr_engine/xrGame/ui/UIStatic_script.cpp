#include "stdafx.h"
#include "UIStatic.h"
#include "UIAnimatedStatic.h"
#include "UIModel.h"
#include "UI3dStatic.h"
#include "../ai_space.h"
#include "script_engine.h"

// ui3d_tile_stats(): the counters of the 3D models in UI atlas (IRender_interface::ui_model_get_stats), for tests and profiling
luabind::object ui3d_tile_stats()
{
    ui_model_stats s;
    ::Render->ui_model_get_stats(s);
    luabind::object r = luabind::newtable(ai().script_engine().lua());
    r["renders"] = s.renders;
    r["shared_hits"] = s.shared_hits;
    r["shared_misses"] = s.shared_misses;
    r["cache_evicted"] = s.cache_evicted;
    r["tiles"] = s.tiles;
    r["cached"] = s.cached;
    r["pages"] = s.pages;
    return r;
}

using namespace luabind;

void CUIStatic::script_register(lua_State* L)
{
    module(L)[class_<CUILines>("CUILines")
                  .def("SetFont", &CUILines::SetFont)
                  .def("SetText", &CUILines::SetText)
                  .def("SetTextST", &CUILines::SetTextST)
                  .def("GetText", &CUILines::GetText)
                  .def("SetElipsis", &CUILines::SetEllipsis)
                  .def("SetTextColor", &CUILines::SetTextColor),

              class_<CUIStatic, CUIWindow>("CUIStatic")
                  .def(constructor<>())

                  .def("TextControl", &CUIStatic::TextItemControl)

                  .def("SetText", &CUIStatic::SetText)
                  .def("SetTextST", &CUIStatic::SetTextST)

                  .def("GetText", &CUIStatic::GetText)

                  .def("SetTextOffset", &CUIStatic::SetTextOffset)
                  .def("SetTextX", [](CUIStatic* self, float x) { self->TextItemControl()->m_TextOffset.x = x; })
                  .def("SetTextY", [](CUIStatic* self, float y) { self->TextItemControl()->m_TextOffset.y = y; })
                  .def("GetTextX", [](CUIStatic* self) { return self->TextItemControl()->m_TextOffset.x; })
                  .def("GetTextY", [](CUIStatic* self) { return self->TextItemControl()->m_TextOffset.y; })

                  .def("SetColor", &CUIStatic::SetTextureColor)
                  .def("GetColor", &CUIStatic::GetTextureColor)

                  .def("SetFont", &CUIStatic::SetFont)
                  .def("GetFont", &CUIStatic::GetFont)

                  .def("SetTextColor", [](CUIStatic* self, int a, int r, int g, int b) { self->SetTextColor(color_argb(a, r, g, b)); })
                  .def("GetTextColor", &CUIStatic::GetTextColor)
                  .def("SetTextComplexMode", &CUIStatic::SetTextComplexMode)
                  .def("SetTextAlignment", &CUIStatic::SetTextAlignment)
                  .def("SetVTextAlignment", &CUIStatic::SetVTextAlignment)

                  .def("AdjustHeightToText", &CUIStatic::AdjustHeightToText)
                  .def("AdjustWidthToText", &CUIStatic::AdjustWidthToText)

                  .def("SetTextScale", &CUIStatic::SetTextScale)
                  .def("GetTextScale", &CUIStatic::GetTextScale)

                  .def("Init", [](CUIStatic* self, float x, float y, float width, float height) { self->SetWndRect({x, y, width, height}); })
                  .def("Init",
                       [](CUIStatic* self, const char* texture, float x, float y, float width, float height) {
                           self->SetWndRect({x, y, width, height});
                           self->InitTexture(texture);
                       })

                  .def("InitTexture", &CUIStatic::InitTexture)
                  .def("InitTexture", [](CUIStatic* self, pcstr texture) { self->InitTexture(texture); })
                  .def("InitTextureEx", &CUIStatic::InitTextureEx)
                  .def("InitTextureEx", [](CUIStatic* self, pcstr texture, pcstr shader) { self->InitTextureEx(texture, shader); })

                  .def("SetTextureColor", &CUIStatic::SetTextureColor)
                  .def("GetTextureColor", &CUIStatic::GetTextureColor)

                  .def("SetTextureOffset", &CUIStatic::SetTextureOffset)

                  .def("SetTextureRect", &CUIStatic::SetTextureRect_script)
                  .def("SetHint", &CUIStatic::SetHint)
                  .def("SetNoShaderCache", &CUIStatic::SetNoShaderCache)
                  .def("GetTextureRect", &CUIStatic::GetTextureRect_script)
                  .def("Heading", &CUIStatic::Heading)
                  .def("EnableHeading", &CUIStatic::EnableHeading)

                  .def("SetOriginalRect", &CUIStatic::SetTextureRect_script)
                  .def("GetOriginalRect", &CUIStatic::GetTextureRect_script)
                  .def("ResetOriginalRect", &CUIStatic::ResetOriginalRect)

                  .def("SetStretchTexture", &CUIStatic::SetStretchTexture)
                  .def("GetStretchTexture", &CUIStatic::GetStretchTexture)

                  .def("SetTextAlign",
                       [](CUIStatic* self, u32 align) {
                           self->TextItemControl()->SetTextAlignment(static_cast<ETextAlignment>(align));
                           self->TextItemControl()->GetFont()->SetAligment(static_cast<CGameFont::EAligment>(align));
                       })
                  .def("GetTextAlign", [](CUIStatic* self) -> u32 { return self->TextItemControl()->GetTextAlignment(); })

                  .def("SetHeading", &CUIStatic::SetHeading)
                  .def("GetHeading", &CUIStatic::GetHeading)

                  .def("ClipperOn", &CUIStatic::ClipperOn)
                  .def("ClipperOff", (void(CUIStatic::*)(void))&CUIStatic::ClipperOff)

                  .def("GetClipperState", &CUIStatic::GetClipperState)

                  // 3D model as the static's texture (UIModel.h); the model belongs to the static
                  .def("SetModelSection", &CUIStatic::SetModelSection)
                  .def("GetModel", &CUIStatic::GetModel)
                  .def("Model", &CUIStatic::Model)
                  .def("RemoveModel", &CUIStatic::RemoveModel),

            def("ui3d_tile_stats", &ui3d_tile_stats),

            class_<CUIModel>("CUIModel")
                  .def("SetFromSection", (void(CUIModel::*)(LPCSTR)) & CUIModel::SetFromSection)
                  .def("SetFromSection", (void(CUIModel::*)(LPCSTR, LPCSTR)) & CUIModel::SetFromSection)
                  .def("SetVisual", (void(CUIModel::*)(LPCSTR, bool)) & CUIModel::SetVisual)
                  .def("HasVisual", &CUIModel::HasVisual)
                  .def("IsBoneVisible", &CUIModel::IsBoneVisible)
                  .def("SetAnimation", &CUIModel::SetAnimation)
                  .def("SetAnimated", &CUIModel::SetAnimated)
                  .def("IsAnimated", &CUIModel::IsAnimated)
                  .def("AddAttach", &CUIModel::AddAttach)
                  .def("AddWeaponAttach", (void(CUIModel::*)(LPCSTR, bool)) & CUIModel::AddWeaponAttach)
                  .def("AddWeaponAttach", (void(CUIModel::*)(LPCSTR, bool, LPCSTR, bool, bool)) & CUIModel::AddWeaponAttach)
                  .def("SetWeapon", &CUIModel::SetWeapon)
                  .def("SetWeaponItem", &CUIModel::SetWeaponItem)
                  .def("SetAnomaly", (void(CUIModel::*)(LPCSTR)) & CUIModel::SetAnomaly)
                  .def("SetAnomaly", (void(CUIModel::*)(LPCSTR, float)) & CUIModel::SetAnomaly)
                  .def("OrientToCell", (void(CUIModel::*)(float, float, float)) & CUIModel::OrientToCell)
                  .def("OrientToCell", (void(CUIModel::*)(float, float, float, int)) & CUIModel::OrientToCell)
                  .def("OrientIcon", (void(CUIModel::*)(float, float, float)) & CUIModel::OrientIcon)
                  .def("OrientIcon", (void(CUIModel::*)(float, float, float, bool)) & CUIModel::OrientIcon)
                  .def("GetPosition", &CUIModel::GetPosition)
                  .def("SetPosition", &CUIModel::SetPosition)
                  .def("ResetPosition", &CUIModel::ResetPosition)
                  .def("TurnIcon", &CUIModel::TurnIcon)
                  .def("GetIconTurn", &CUIModel::GetIconTurn)
                  .def("SetIconTurn", &CUIModel::SetIconTurn)
                  .def("ResetIconTurn", &CUIModel::ResetIconTurn)
                  .def("SetOutline", (void(CUIModel::*)(u32, float)) & CUIModel::SetOutline)
                  .def("SetOutline", (void(CUIModel::*)(u32, float, float)) & CUIModel::SetOutline)
                  .def("HasOutline", &CUIModel::HasOutline)
                  .def("GetOutlineColor", &CUIModel::GetOutlineColor)
                  .def("GetOutlineWidth", &CUIModel::GetOutlineWidth)
                  .def("GetOutlineSoftness", &CUIModel::GetOutlineSoftness)
                  .def("PlayAnimation", &CUIModel::PlayAnimation)
                  .def("SetIdleAnimation", &CUIModel::SetIdleAnimation)
                  .def("HasAnimation", &CUIModel::HasAnimation)
                  .def("GetAnimationCount", &CUIModel::GetAnimationCount)
                  .def("GetAnimationName", &CUIModel::GetAnimationName)
                  .def("GetCurrentAnimation", &CUIModel::GetCurrentAnimation)
                  .def("IsAnimationPlaying", &CUIModel::IsAnimationPlaying)
                  .def("SetXYZ", &CUIModel::SetXYZ)
                  .def("GetXYZ", &CUIModel::GetXYZ)
                  .def("SetHPB", &CUIModel::SetHPB)
                  .def("GetHPB", &CUIModel::GetHPB)
                  .def("SetScale", &CUIModel::SetScale)
                  .def("GetScale", &CUIModel::GetScale)
                  .def("SetRotationPerFrame", &CUIModel::SetRotationPerFrame)
                  .def("GetRotationPerFrame", &CUIModel::GetRotationPerFrame)
                  .def("SetProjection", &CUIModel::SetProjection)
                  .def("IsOrtho", &CUIModel::IsOrtho)
                  .def("Invalidate", &CUIModel::Invalidate)
                  .def("SetParticleWarmup", &CUIModel::SetParticleWarmup)
                  .def("SetParticleReplay", &CUIModel::SetParticleReplay)
                  .def("SetZoomRange", &CUIModel::SetZoomRange),

            class_<CUI3dStatic, CUIStatic>("CUI3dStatic")
                  .def(constructor<>())
                  .def("SetFromSection", (void(CUI3dStatic::*)(LPCSTR)) & CUI3dStatic::SetFromSection)
                  .def("SetFromSection", (void(CUI3dStatic::*)(LPCSTR, LPCSTR)) & CUI3dStatic::SetFromSection)
                  .def("SetVisual", &CUI3dStatic::SetVisual)
                  .def("SetAnimation", &CUI3dStatic::SetAnimation)
                  .def("AddAttach", &CUI3dStatic::AddAttach)
                  .def("AddWeaponAttach", &CUI3dStatic::AddWeaponAttach)
                  .def("AllowMouseControl", &CUI3dStatic::AllowMouseControl)
                  .def("GetXYZ", &CUI3dStatic::GetXYZ)
                  .def("SetXYZ", &CUI3dStatic::SetXYZ)
                  .def("GetHPB", &CUI3dStatic::GetHPB)
                  .def("SetHPB", &CUI3dStatic::SetHPB)
                  .def("SetScale", &CUI3dStatic::SetScale)
                  .def("GetScale", &CUI3dStatic::GetScale)
                  .def("SetRotationPerFrame", &CUI3dStatic::SetRotationPerFrame)
                  .def("GetRotationPerFrame", &CUI3dStatic::GetRotationPerFrame)
                  .def("SetAnimated", &CUI3dStatic::SetAnimated)
                  .def("IsAnimated", &CUI3dStatic::IsAnimated)
                  .def("SetProjection", &CUI3dStatic::SetProjection)
                  .def("IsOrtho", &CUI3dStatic::IsOrtho)
                  .def("Invalidate", &CUI3dStatic::Invalidate)
                  .def("SetParticleWarmup", &CUI3dStatic::SetParticleWarmup)
                  .def("SetParticleReplay", &CUI3dStatic::SetParticleReplay)
                  .def("SetZoomRange", &CUI3dStatic::SetZoomRange),

              class_<CUITextWnd, CUIWindow>("CUITextWnd")
                  .def(constructor<>())
                  .def("AdjustHeightToText", &CUITextWnd::AdjustHeightToText)
                  .def("AdjustWidthToText", &CUITextWnd::AdjustWidthToText)
                  .def("SetText", &CUITextWnd::SetText)
                  .def("SetTextST", &CUITextWnd::SetTextST)
                  .def("GetText", &CUITextWnd::GetText)
                  .def("SetFont", &CUITextWnd::SetFont)
                  .def("GetFont", &CUITextWnd::GetFont)
                  .def("SetTextColor", &CUITextWnd::SetTextColor)
                  .def("GetTextColor", &CUITextWnd::GetTextColor)
                  .def("SetTextComplexMode", &CUITextWnd::SetTextComplexMode)
                  .def("GetTextComplexMode", &CUITextWnd::GetTextComplexMode)
                  .def("SetTextAlignment", &CUITextWnd::SetTextAlignment)
                  .def("SetVTextAlignment", &CUITextWnd::SetVTextAlignment)
                  .def("SetEllipsis", &CUITextWnd::SetEllipsis)
                  .def("SetTextOffset", &CUITextWnd::SetTextOffset),
              //		.def("",					&CUITextWnd::)

              class_<CUISleepStatic, CUIStatic>("CUISleepStatic").def(constructor<>())];
}