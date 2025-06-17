#include "imGUI_Custom.h"
#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>
#include <backends/imgui_impl_win32.h>
#include "../GAME/GameComponents.h"
#include <iomanip>
#include <sstream>

using namespace GAME;

    void RenderScore(entt::registry& registry)
    {
        auto view = registry.view<Score, Player>();
        for (auto entity : view)
        {
            //Gets the player's Score component
            const Score& score = view.get<Score>(entity);

            //Sets the PlayerScore size
            ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_Always);

            //Makes the window background and border transparent
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));

            //Sets flags for the window
            ImGui::Begin("PlayerScoreWindow", nullptr,
                ImGuiWindowFlags_NoDecoration |         //no title bar, no border, no resize grips
                ImGuiWindowFlags_AlwaysAutoResize |     //window resizes to fit its content.
                ImGuiWindowFlags_NoFocusOnAppearing |   //Window will not receive input
                ImGuiWindowFlags_NoNav |                //disables keyboard/gamepad navigation for this window.
                ImGuiWindowFlags_NoMove |               //prevents window from being draggable
                ImGuiWindowFlags_NoInputs);             //prevents window from being clickable

            //Increases font size
            ImGui::SetWindowFontScale(2.5f);

            //Adds leading zeros to score 
            std::stringstream ss;
            ss << std::setfill('0') << std::setw(5) << score.value;
            ImGui::Text("%s", ss.str().c_str());

            //closes window context (all done editing this particular window)
            ImGui::End();

            //reverts the global window style settings to default so they dont affect future windows
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
        }
    }
