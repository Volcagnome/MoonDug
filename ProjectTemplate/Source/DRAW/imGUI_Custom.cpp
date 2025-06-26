#include "imGUI_Custom.h"
#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>
#include <backends/imgui_impl_win32.h>
#include "../GAME/GameComponents.h"
#include "../GAME/GameManager.h"
#include "../UTIL/GameConfig.h"
#include "../UTIL/Utilities.h"
#include "../GAME/GameStates.h"
#include "../DRAW/DrawComponents.h"
#include <iomanip>
#include <sstream>
#include <mmsystem.h>
#include <windows.h>
#include "../GAME/GameStates.h"
#include <shlobj.h>


#pragma comment(lib, "winmm.lib")

using namespace GAME;

    void RenderScore(entt::registry& registry)
    {
        auto view = registry.view<Score,GameManager>();
        for (auto entity : view)
        {
            //Gets the player's Score component
            const Score& score = view.get<Score>(entity);

            //Sets the PlayerScore size
            ImVec2 displaySize = ImGui::GetIO().DisplaySize;
            float windowX = (displaySize.x * 0.5f);
            float windowY = 10.0f;

            ImGui::SetNextWindowPos(ImVec2(windowX, windowY), ImGuiCond_Always, ImVec2(0.5f, 0.0f));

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

        ImGuiIO& io = ImGui::GetIO();
        float margin = 20.0f;
        ImVec2 livesWindowPos = ImVec2(io.DisplaySize.x - margin, margin);
        ImGui::SetNextWindowPos(livesWindowPos, ImGuiCond_Always, ImVec2(1.0f, 0.0f)); // Top-right corner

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
            ImGui::TextColored(ImVec4(1, 0, 0, 1), u8"\u2665"); // Red heart
        }

        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }

    void RenderLoseScreen(entt::registry& registry)
    {
        // Access GameState component
        auto stateView = registry.view<GAME::StateCheck>();
        if (stateView.empty()) return;

        auto stateEntity = *stateView.begin();
        GAME::StateCheck& state = stateView.get<GAME::StateCheck>(stateEntity);

        if (!state.showLoseScreen)
            return;

        // Find the dead player
        auto view = registry.view<GAME::Player, GAME::Health>();
        bool playerIsDead = false;

        //Get Score from game manager
        int finalScore = 0;
        auto managerView = registry.view<Score,GameManager>();
        for (auto manager : managerView)
        {
            Score score = registry.get<Score>(manager);
            finalScore = score.value;
        }

        for (auto entity : view)
        {
            const GAME::Health& health = view.get<GAME::Health>(entity);
            if (health.hp <= 0)
            {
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
        ss << "Score: " << std::setfill('0') << std::setw(5) << finalScore;
        ImGui::Text("%s", ss.str().c_str());

        ImGui::SetWindowFontScale(1.2f);
        if (ImGui::Button("Restart"))
        {
            state.showLoseScreen = false;
            GAME::CancelHose(registry);
            for (auto e : registry.view<GAME::GameOver>()) registry.remove<GAME::GameOver>(e);
            for (auto e : registry.view<GAME::Tile>()) registry.destroy(e);
            for (auto e : registry.view<GAME::Enemy>()) registry.destroy(e);
            for (auto e : registry.view<GAME::Player>()) registry.destroy(e);
            for (auto e : registry.view<GAME::DropRock>()) registry.destroy(e);
            for (auto e : registry.view<GAME::LevelCounter>()) registry.destroy(e);
   
            GAME::ClearNodeVector(registry);

            auto scoreView = registry.view<Score, GameManager>();
            auto scoreEntity = *scoreView.begin();
            Score& score = scoreView.get<Score>(scoreEntity);
            score.value = 0;

            auto levelView = registry.view<GAME::Level>();
            GAME::Level& level = levelView.get<GAME::Level>(*levelView.begin());
            level.currentLevel = 1;
            GAME::SetupGameLevels(registry, level.currentLevel, 5.0f);
        }


        ImGui::Spacing();
        if (ImGui::Button("Quit Game"))
        {
            GameStates::currentState = GameState::PAUSED;
            exit(0);
        }

        ImGui::Spacing();
        if (ImGui::Button("High Scores", ImVec2(200, 40))) {
            GameStates::currentState = GameState::HIGHSCORES;

            auto scoreView = registry.view<Score, GameManager>();
            auto scoreEntity = *scoreView.begin();
            Score& score = scoreView.get<Score>(scoreEntity);
            score.value = 0;
        }

        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    void RenderPauseScreen(entt::registry& registry)
    {
        auto stateView = registry.view<GAME::StateCheck>();

        if (stateView.empty()) return;

        auto stateEntity = *stateView.begin();
        GAME::StateCheck& state = stateView.get<GAME::StateCheck>(stateEntity);

        if (!state.isPaused)
            return;

        // ImGui overlay setup
        ImGuiIO& io = ImGui::GetIO();
        ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
        ImVec2 textSize = ImGui::CalcTextSize("PAUSED");
        ImGui::SetNextWindowPos(ImVec2(center.x - textSize.x, center.y - textSize.y), ImGuiCond_Always);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0.75f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

        ImGui::Begin("PauseScreen", nullptr,
            ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoNav |
            ImGuiWindowFlags_NoMove);

        ImGui::SetWindowFontScale(2.8f);
        ImGui::Text("PAUSED");

        ImGui::SetWindowFontScale(1.5f);

        if (ImGui::Button("Resume"))
        {
            
            for (auto e : registry.view<GAME::GameOver>())
            registry.remove<GAME::GameOver>(e);
            state.isPaused = false;
            std::cout << "Game resumed\n";
           
        }
        ImGui::Spacing();
        if (ImGui::Button("Quit Game"))
        {
            GameStates::currentState = GameState::PAUSED;
            exit(0);
        }

        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    void RenderWinScreen(entt::registry& registry)
    {
        auto stateView = registry.view<GAME::Level>();
        if (stateView.empty())
            return;

        auto stateEntity = *stateView.begin();
        GAME::Level& state = stateView.get<GAME::Level>(stateEntity);

        if (!state.isWon)
            return;
   
        // ImGui overlay setup
        ImGuiIO& io = ImGui::GetIO();
        ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
        ImVec2 textSize = ImGui::CalcTextSize("YOU WIN!");
        ImGui::SetNextWindowPos(ImVec2(center.x - textSize.x, center.y - textSize.y), ImGuiCond_Always);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0.8f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

        ImGui::Begin("WinScreen", nullptr,
            ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoNav |
            ImGuiWindowFlags_NoMove);

        ImGui::SetWindowFontScale(2.5f);
        ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.4f, 1.0f), "YOU WIN!");

        ImGui::SetWindowFontScale(1.2f);
        ImGui::Spacing();

        if (ImGui::Button("Play Again"))
        {
            state.isWon = false;

            // Remove GameOver tag
            for (auto e : registry.view<GAME::GameOver>())
                registry.remove<GAME::GameOver>(e);
            GAME::CancelHose(registry);
            // Clear enemies, tiles, and player
            for (auto e : registry.view<GAME::Tile>()) registry.destroy(e);
            for (auto e : registry.view<GAME::Enemy>()) registry.destroy(e);
            for (auto e : registry.view<GAME::Player>()) registry.destroy(e);
            for (auto e : registry.view<GAME::DropRock>()) registry.destroy(e);
            for (auto e : registry.view<GAME::LevelCounter>()) registry.destroy(e);
			
            GAME::ClearNodeVector(registry);

            auto scoreView = registry.view<Score, GameManager>();
            auto scoreEntity = *scoreView.begin();
            Score& score = scoreView.get<Score>(scoreEntity);
            score.value = 0;

            //Get the level component and reset back to 1
            auto levelView = registry.view<GAME::Level>();
            GAME::Level& level = levelView.get<GAME::Level>(*levelView.begin());
            level.currentLevel = 1;
            GAME::SetupGameLevels(registry, level.currentLevel, 5.0f);
            
        }

        ImGui::Spacing();
        if (ImGui::Button("High Scores", ImVec2(200, 40))) {
            GameStates::currentState = GameState::HIGHSCORES;
        }

        ImGui::Spacing();
        if (ImGui::Button("Quit Game"))
        {
            GameStates::currentState = GameState::PAUSED;
            exit(0);
        }


        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    void RenderHighScores(entt::registry& registry)
    {
        //Destroys tile screen model if already rendered
        auto titleView = registry.view<TitleScene>();

        for (auto title : titleView)
            registry.emplace_or_replace<ToDestroy>(title);

        //Gets the filepath to the highscores.txt and reads the scores into a vector
        char documentsPath[MAX_PATH];
        std::vector<int> scores;

        if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_PERSONAL, NULL, SHGFP_TYPE_CURRENT, documentsPath)))
        {
            std::filesystem::path highScorePath = std::filesystem::path(documentsPath) / "MoonDug" / "highscores.txt";
            std::ifstream inFile(highScorePath);
            int score;
            while (inFile >> score) {
                scores.push_back(score);
            }
            inFile.close();
        }
        else
        {
            std::cout << "Failed to locate Documents folder for reading high scores.\n";

        }

        //Sort scores in descending order
        std::sort(scores.begin(), scores.end(), std::greater<int>());

        //Start ImGui window
        ImGuiIO& io = ImGui::GetIO();
        ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
        ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.75f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

        ImGui::Begin("HighScoreWindow", nullptr,
            ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoNav |
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoCollapse);

        ImGui::SetWindowFontScale(3.0f);
        ImVec2 titleSize = ImGui::CalcTextSize("HIGH SCORES");
        float windowWidth = ImGui::GetWindowSize().x;
        ImGui::SetCursorPosX((windowWidth - titleSize.x) * 0.5f);
        ImGui::Text("HIGH SCORES");

        ImGui::SetWindowFontScale(1.5f);
        ImGui::NewLine();

        //Prints all scores
        for (auto& s : scores)
        {
            std::string scoreStr = std::to_string(s);
            ImVec2 textSize = ImGui::CalcTextSize(scoreStr.c_str());
            ImGui::SetCursorPosX((windowWidth - textSize.x) * 0.5f);
            ImGui::Text("%s", scoreStr.c_str());
        }

        ImGui::NewLine();

        ImGui::SetWindowFontScale(1.2f);
        ImVec2 buttonSize(200, 40);
        ImVec2 buttonPos((windowWidth - buttonSize.x) * 0.5f, ImGui::GetCursorPosY());
        ImGui::SetCursorPos(buttonPos);

        if (ImGui::Button("Title Menu", buttonSize))
        {
            GameStates::currentState = GameState::TITLE;
            Reset(registry);

            auto titleScene = registry.create();
            GAME::InitializeGameEntity(registry, titleScene, "Title");
            registry.emplace<GAME::TitleScene>(titleScene);

            auto displayView = registry.view<DRAW::Camera>();

            for (auto display : displayView)
            {
                DRAW::PositionCamera(registry, 120, display);
            }
        }

        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }


