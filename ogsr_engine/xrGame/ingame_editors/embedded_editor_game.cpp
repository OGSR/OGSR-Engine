#include "StdAfx.h"
#include "embedded_editor_game.h"
#include "imgui.h"
#include "ui_base.h"

//-- main rt game rt
void CImGuiGameWnd::Render()
{
    ImGui::Begin(m_Name.c_str(), nullptr, ImGuiWindowFlags_NoMove);

    //-- center the main wp
    ImVec2 avail = ImGui::GetContentRegionAvail();
    const float texAspect = (float)Device.dwWidth / (float)Device.dwHeight;
    const float availAspect = avail.x / avail.y;
    ImVec2 imgSize = avail;
    if (availAspect > texAspect)
    {
        imgSize.x = avail.y * texAspect;
        imgSize.y = avail.y;
    }
    else
    {
        imgSize.x = avail.x;
        imgSize.y = avail.x / texAspect;
    }

    const ImVec2 imgPos = ImGui::GetCursorScreenPos();
    ::Render->DrawMainRTTexture(imgSize.x, imgSize.y);

    //-- UI Editor window rects go over the game image, not over the whole ImGui viewport
    UI().Debugger().DrawRects(imgPos, ImVec2{imgPos.x + imgSize.x, imgPos.y + imgSize.y});

    ImGui::End();
}