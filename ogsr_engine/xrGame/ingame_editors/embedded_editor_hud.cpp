////////////////////////////////////////////////////////////////////////////
//	Module 		: embedded_editor_hud.cpp
//	Created 	: 05.05.2021
//  Modified 	: 07.07.2025
//	Author		: Dance Maniac (M.F.S. Team)
//	Description : ImGui Hud Editor
////////////////////////////////////////////////////////////////////////////

#include "stdAfx.h"
#include "embedded_editor_hud.h"
#include "embedded_editor_helper.h"
#include "../../XR_3DA/device.h"
#include "../player_hud.h"
#include "../Weapon.h"
#include "../Inventory.h"
#include "../Actor.h"

static void Save3DSSScopeParams(CWeapon* weapon, const char* scope_section)
{
    string_path file_name;
    FS.update_path(file_name, "$app_data_root$", "editors\\hud_editor\\3dss_scopes.ltx");
    VerifyPath(file_name);

    const auto& m_3dss_params = weapon->get_3dss_params();

    CInifile config(file_name, FALSE, TRUE, FALSE);

    config.w_float(scope_section, "3d_lense_hud_fov", m_3dss_params.m_f3dssHudFov);

    config.w_float(scope_section, "3d_reticle_size", m_3dss_params.reticle_size);
    config.w_float(scope_section, "3d_eye_relief", m_3dss_params.eye_relief);
    config.w_float(scope_section, "3d_exit_pupil", m_3dss_params.exit_pupil);
    config.w_float(scope_section, "3d_ffp", m_3dss_params.ffp);
    config.w_float(scope_section, "3d_min_zoom", m_3dss_params.min_zoom);
    config.w_float(scope_section, "3d_zoom_factor", m_3dss_params.zoom_factor);
    config.w_float(scope_section, "3d_reflection_hue", m_3dss_params.reflection_hue);
    config.w_float(scope_section, "3d_image_type", m_3dss_params.image_type);
    config.w_float(scope_section, "3d_reticle_type", m_3dss_params.reticle_type);
    config.w_float(scope_section, "3d_dirt_intensity", m_3dss_params.dirt_intensity);
    config.w_float(scope_section, "3d_chroma_power", m_3dss_params.chroma_power);
    config.w_float(scope_section, "mark_number", m_3dss_params.mark_number);
    config.w_fvector3(scope_section, "3d_lens_color", m_3dss_params.lens_color);
    config.w_bool(scope_section, "3d_nvg_blur", m_3dss_params.NVG_BLUR);
    config.w_bool(scope_section, "3d_parallax_shadow", m_3dss_params.PARALLAX_SHADOW);
    config.w_bool(scope_section, "3d_see_through", m_3dss_params.SEE_THROUGH);
    config.w_bool(scope_section, "3d_thermal_pixelation", m_3dss_params.THERMAL_PIXELATION);
    config.w_bool(scope_section, "3d_chromatism", m_3dss_params.CHROMATISM);

    config.save_as(file_name);
}

static void Edit3DSSScopeParams(CWeapon* weapon)
{
    //if (!weapon->IsScopeAttached()) //SIMP: Прицел ведь может быть и привареный, у того же гаусса, например.
    //    return;

    const char* scope_section = weapon->saved_3dss_section;
    if (!scope_section)
        return;

    auto& params = weapon->get_3dss_params();
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.5f, 0.8f, 1.0f, 1.0f), "3DSS scope: [%s]", scope_section);

    bool changed{};

    changed |= ImGui::DragFloat("3d_lense_hud_fov", &params.m_f3dssHudFov, 0.001f, 0.f, 1.f);

    //Именно так потому что наличие 3dss прицела определяем по не равному нулю 3d_lense_hud_fov
    if (!fis_zero(params.m_f3dssHudFov))
    {
        changed |= ImGui::DragFloat("3d_reticle_size", &params.reticle_size, 0.01f, 0.f, 20.f);
        changed |= ImGui::DragFloat("3d_eye_relief", &params.eye_relief, 0.01f, 0.f, 20.f);
        changed |= ImGui::DragFloat("3d_exit_pupil", &params.exit_pupil, 0.001f, 0.f, 20.f);

        changed |= ImGui::DragFloat("3d_ffp", &params.ffp, 1.f, 0.f, 1.f);

        changed |= ImGui::DragFloat("3d_min_zoom", &params.min_zoom, 1.f, 0.f, 1.f);
        changed |= ImGui::DragFloat("3d_zoom_factor", &params.zoom_factor, 0.01f, 0.f, 20.f);
        changed |= ImGui::DragFloat("3d_reflection_hue", &params.reflection_hue, 0.01f, -10.f, 10.f);

        changed |= ImGui::DragFloat("3d_image_type", &params.image_type, 1.f, 0.f, 8.f);
        changed |= ImGui::DragFloat("3d_reticle_type", &params.reticle_type, 1.f, 0.f, 8.f);

        changed |= ImGui::DragFloat("3d_dirt_intensity", &params.dirt_intensity, 0.001f, 0.f, 10.f);
        changed |= ImGui::DragFloat("3d_chroma_power", &params.chroma_power, 0.0001f, 0.f, 1.f, "%.4f");
        changed |= ImGui::ColorEdit3("3d_lens_color", &params.lens_color.x);
        changed |= ImGui::DragFloat("3d_mark_number", &params.mark_number, 1.f, 0.f, 10.f);

        changed |= ImGui::Checkbox("3d_nvg_blur", &params.NVG_BLUR);
        changed |= ImGui::Checkbox("3d_parallax_shadow", &params.PARALLAX_SHADOW);
        changed |= ImGui::Checkbox("3d_see_through", &params.SEE_THROUGH);
        changed |= ImGui::Checkbox("3d_thermal_pixelation", &params.THERMAL_PIXELATION);
        changed |= ImGui::Checkbox("3d_chromatism", &params.CHROMATISM);
    }

    if (changed)
        weapon->Apply3dssParams();

    if (ImGui::Button("Save 3DSS scope config"))
        Save3DSSScopeParams(weapon, scope_section);

    ImGui::SameLine();
    ImGui::TextDisabled("app_data\\editors\\hud_editor\\3dss_scopes.ltx");
}

void CImGuiHudEditorWnd::Render()
{
    if (!g_player_hud)
        return;

    if (!RenderBegin())
    {
        RenderEnd();
        return;
    }

    bool showSeparator = true;
    auto item = g_player_hud->attached_item(0);

    static float drag_intensity = 0.0001f;

    ImGui::DragFloat("Drag Intensity", &drag_intensity, 0.000001f, 0.000001f, 1.0f, "%.6f");

    if (item)
    {
        if (showSeparator)
            ImGui::Separator();

        ImGui::Text("Item 0");
        ImGui::DragFloat3("hands_position 0", (float*)&item->m_measures.m_hands_attach[0], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("hands_orientation 0", (float*)&item->m_measures.m_hands_attach[1], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("item_position 0", (float*)&item->m_measures.m_item_attach[0], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("item_orientation 0", (float*)&item->m_measures.m_item_attach[1], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("aim_hud_offset_pos 0", (float*)&item->m_measures.m_hands_offset[0][1], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("aim_hud_offset_rot 0", (float*)&item->m_measures.m_hands_offset[1][1], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("gl_hud_offset_pos 0", (float*)&item->m_measures.m_hands_offset[0][2], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("gl_hud_offset_rot 0", (float*)&item->m_measures.m_hands_offset[1][2], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("fire_point 0", (float*)&item->m_measures.m_fire_point_offset[0], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("fire_point2 0", (float*)&item->m_measures.m_fire_point2_offset[0], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("shell_point 0", (float*)&item->m_measures.m_shell_point_offset[0], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("shoot_point 0", (float*)&item->m_measures.m_shoot_point_offset[0], drag_intensity, NULL, NULL, "%.6f");
    }

    if (auto Wpn = smart_cast<CWeapon*>(Actor()->inventory().ActiveItem()))
    {
#pragma todo("Адаптировать под наш вариант")
        /*
        for (int i = 0; i < Wpn->m_weapon_attaches.size(); i++)
        {
            ImGui::Separator();
            auto mesh = Wpn->m_weapon_attaches[i];

            string256 pos_name, orient_name, hud_scale_name, world_scale_name;
            strconcat(sizeof(pos_name), pos_name, mesh->m_section.c_str(), "_position");
            strconcat(sizeof(orient_name), orient_name, mesh->m_section.c_str(), "_orientation");
            strconcat(sizeof(hud_scale_name), hud_scale_name, mesh->m_section.c_str(), "_hud_attach_scale");
            strconcat(sizeof(world_scale_name), world_scale_name, mesh->m_section.c_str(), "_world_attach_scale");

            ImGui::DragFloat3(pos_name, (float*)&mesh->hud_attach_pos[0], drag_intensity, NULL, NULL, "%.6f");
            ImGui::DragFloat3(orient_name, (float*)&mesh->hud_attach_pos[1], drag_intensity, NULL, NULL, "%.6f");
            ImGui::DragFloat(hud_scale_name, (float*)&mesh->hud_attach_scale, drag_intensity, NULL, NULL, "%.6f");
            ImGui::DragFloat(world_scale_name, (float*)&mesh->world_attach_scale, drag_intensity, NULL, NULL, "%.6f");
        }
        */
        Edit3DSSScopeParams(Wpn);
    }

    item = g_player_hud->attached_item(1);
    if (item)
    {
        if (showSeparator)
            ImGui::Separator();

        ImGui::Text("Item 1");
        ImGui::DragFloat3("hands_position 1", (float*)&item->m_measures.m_hands_attach[0][0], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("hands_orientation 1", (float*)&item->m_measures.m_hands_attach[1][0], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("item_position 1", (float*)&item->m_measures.m_item_attach[0], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("item_orientation 1", (float*)&item->m_measures.m_item_attach[1], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("fire_point 1", (float*)&item->m_measures.m_fire_point_offset[0], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("fire_point2 1", (float*)&item->m_measures.m_fire_point2_offset[0], drag_intensity, NULL, NULL, "%.6f");
        ImGui::DragFloat3("shell_point 1", (float*)&item->m_measures.m_shell_point_offset[0], drag_intensity, NULL, NULL, "%.6f");
    }

    if (ImGui::Button("Save"))
    {
        g_player_hud->SaveCfg(0);
        g_player_hud->SaveCfg(1);
    }

    RenderEnd();
}