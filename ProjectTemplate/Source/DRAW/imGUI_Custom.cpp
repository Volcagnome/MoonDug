#include "imGUI_Custom.h"
#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>
#include <backends/imgui_impl_win32.h>
#include "../GAME/GameComponents.h"
#include "../GAME/GameManager.h"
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

    void RenderPlayerLives(entt::registry& registry)
    {
        int lives = 0;
        auto view = registry.view<GAME::Player, GAME::Health>();
        for (auto entity : view) {
            lives = view.get<GAME::Health>(entity).hp;
            break;
        }

        ImGui::SetNextWindowPos(ImVec2(20, 60), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));

        ImGui::Begin("PlayerLivesWindow", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs);

        ImGui::SetWindowFontScale(2.0f);

        for (int i = 0; i < lives; ++i)
        {
            if (i > 0) ImGui::SameLine();
            //ImGui::TextColored(ImVec4(1, 0, 0, 1), "X"); // red X
            ImGui::TextColored(ImVec4(1, 0, 0, 1), u8"\u2665"); // Red heart
        }

        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }

    void RenderLoseScreen(entt::registry& registry) {
        auto view = registry.view<Player, Health, Score>();

        bool playerIsDead = false;
        Score finalScore{}; // Just in case

        for (auto entity : view)
        {
            const Health& health = view.get<Health>(entity);
            if (health.hp <= 0)
            {
                playerIsDead = true;
                finalScore = view.get<Score>(entity);
                break; // Found a dead player, no need to keep checking
            }
        }

        if (!playerIsDead)
            return;

        // Render the lose screen
        ImGuiIO& io = ImGui::GetIO();
        ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);

        ImVec2 textSize = ImGui::CalcTextSize("GAME OVER");
        ImGui::SetNextWindowPos(ImVec2(center.x - textSize.x, center.y - textSize.y), ImGuiCond_Always);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0.75f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

        ImGui::Begin("LoseScreen", nullptr,
            ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoFocusOnAppearing |
            ImGuiWindowFlags_NoNav |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoInputs);

        ImGui::SetWindowFontScale(3.0f);
        ImGui::Text("GAME OVER");

        ImGui::SetWindowFontScale(1.8f);
        std::stringstream ss;
        ss << "Score: " << std::setfill('0') << std::setw(5) << finalScore.value;
        ImGui::Text("%s", ss.str().c_str());

        ImGui::SetWindowFontScale(1.2f);
        if (ImGui::Button("Restart"))
        {
        //    // --- RESET LOGIC ---
        //// Destroy all Tiles and Enemies
        //    auto cleanupView = registry.view<Tile>();
        //    for (auto entity : cleanupView)
        //        registry.destroy(entity);

        //    auto enemyView = registry.view<Enemy>();
        //    for (auto entity : enemyView)
        //        registry.destroy(entity);

        //    auto nodeView = registry.view<PathNode>();
        //    for (auto entity : enemyView)
        //        registry.destroy(entity);
        //   

        //    // Reload level (order matters)
        //    float tileSpacing = 5.0f;
        //    std::vector<std::vector<GAME::PathNode*>> Level2Layout = GAME::LoadLevelLayout("../Levels/Level2.txt", registry);
        //    GAME::InitializeFromLayout(registry, Level2Layout, tileSpacing);
        //    GAME::InitializeNodes(registry, Level2Layout, tileSpacing);

        }


        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();


    }