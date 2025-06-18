#include "imGUI_Custom.h"
#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>
#include <backends/imgui_impl_win32.h>
#include "../GAME/GameComponents.h"
#include "../GAME/GameManager.h"
#include "../UTIL/GameConfig.h"
#include "../UTIL/Utilities.h"
#include "../DRAW/DrawComponents.h"
#include <iomanip>
#include <sstream>
#include <mmsystem.h>
#include <windows.h>


#pragma comment(lib, "winmm.lib")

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

    void RenderLoseScreen(entt::registry& registry)
    {
        // Access GameState component
        auto stateView = registry.view<GAME::GameState>();
        if (stateView.empty()) return;

        auto stateEntity = *stateView.begin();
        GAME::GameState& state = stateView.get<GAME::GameState>(stateEntity);

        if (!state.showLoseScreen)
            return;

        // Find the dead player's score
        auto view = registry.view<GAME::Player, GAME::Health, GAME::Score>();
        GAME::Score finalScore{};
        bool playerIsDead = false;

        for (auto entity : view)
        {
            const GAME::Health& health = view.get<GAME::Health>(entity);
            if (health.hp <= 0)
            {
                finalScore = view.get<GAME::Score>(entity);
                playerIsDead = true;
                break;
            }
        }

        if (!playerIsDead)
            return;

        // Render the lose screen UI
        ImGuiIO& io = ImGui::GetIO();
        ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
        ImVec2 textSize = ImGui::CalcTextSize("GAME OVER");
        ImGui::SetNextWindowPos(ImVec2(center.x - textSize.x, center.y - textSize.y), ImGuiCond_Always);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0.75f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

        ImGui::Begin("LoseScreen", nullptr,
            ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoNav |
            ImGuiWindowFlags_NoMove);

        ImGui::SetWindowFontScale(3.0f);
        ImGui::Text("GAME OVER");

        ImGui::SetWindowFontScale(1.8f);
        std::stringstream ss;
        ss << "Score: " << std::setfill('0') << std::setw(5) << finalScore.value;
        ImGui::Text("%s", ss.str().c_str());

        ImGui::SetWindowFontScale(1.2f);
        if (ImGui::Button("Restart"))
        {
            state.showLoseScreen = false;

            // Remove GameOver tag
            for (auto e : registry.view<GAME::GameOver>())
                registry.remove<GAME::GameOver>(e);

            // Clear enemies, tiles, and player
            for (auto e : registry.view<GAME::Tile>()) registry.destroy(e);
            for (auto e : registry.view<GAME::Enemy>()) registry.destroy(e);
            for (auto e : registry.view<GAME::Player>()) registry.destroy(e);

            GAME::ClearNodeVector(registry);

            // Reload config and reinitialize entities
            auto config = registry.ctx().get<UTIL::Config>().gameConfig;
            DRAW::ModelManager manager = registry.ctx().get<DRAW::ModelManager>();

            auto player = registry.create();
            GAME::InitializeGameEntity(registry, player, "Player");
            GAME::Player playerComp;
            playerComp.attackCooldown = (*config)["Player"]["firerate"].as<float>();
            playerComp.speed = (*config)["Player"]["speed"].as<float>();
            registry.emplace<GAME::Player>(player, playerComp);
            GAME::Health health{ (*config)["Player"]["hitpoints"].as<int>() };
            registry.emplace<GAME::Health>(player, health);
            GAME::HoseWeapon hose;
            hose.maxLength = (*config)["HoseSeg"]["maxLength"].as<int>();
            hose.extendInterval = (*config)["HoseSeg"]["extendInterval"].as<float>();
            registry.emplace<GAME::HoseWeapon>(player, hose);
            registry.emplace<GAME::Score>(player);

            // Enemy 1
            auto enemy1 = registry.create();
            GAME::InitializeGameEntity(registry, enemy1, "Enemy1");
            registry.emplace<GAME::Enemy>(enemy1, GAME::Enemy{ 1, (*config)["Enemy1"]["killPoints"].as<int>() });
            GAME::InitializeEnemy(registry, enemy1);
            registry.emplace<GAME::Shatters>(enemy1, GAME::Shatters{
                (*config)["Enemy1"]["initialShatterCount"].as<int>(),
                (*config)["Enemy1"]["shatterAmount"].as<int>(),
                (*config)["Enemy1"]["shatterScale"].as<float>()
                });

            // Enemy 2
            auto enemy2 = registry.create();
            GAME::InitializeGameEntity(registry, enemy2, "Enemy2");
            registry.emplace<GAME::Enemy>(enemy2, GAME::Enemy{ 2, (*config)["Enemy2"]["killPoints"].as<int>() });
            GAME::InitializeEnemy(registry, enemy2);
            registry.emplace<GAME::Shatters>(enemy2, GAME::Shatters{
                (*config)["Enemy2"]["initialShatterCount"].as<int>(),
                (*config)["Enemy2"]["shatterAmount"].as<int>(),
                (*config)["Enemy2"]["shatterScale"].as<float>()
                });

            // Reload level
            float spacing = 5.0f;
            auto layout = GAME::LoadLevelLayout("../Levels/Level2.txt", registry);
            GAME::InitializeFromLayout(registry, layout, spacing);
            GAME::InitializeNodes(registry, layout, spacing);

            auto& t1 = registry.get<GAME::Transform>(enemy1);
            t1.objectTransform.row4.x = -25; t1.objectTransform.row4.z = 15;

            auto& t2 = registry.get<GAME::Transform>(enemy2);
            t2.objectTransform.row4.x = -30; t2.objectTransform.row4.z = -22;
        }

        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }


