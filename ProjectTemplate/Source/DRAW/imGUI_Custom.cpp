#include "imGUI_Custom.h"
#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>
#include <backends/imgui_impl_win32.h>
#include "../GAME/GameManager.h"
#include "../UTIL/GameConfig.h"
#include "../UTIL/Utilities.h"
#include "../DRAW/DrawComponents.h"
#include <iomanip>
#include <sstream>
#include <mmsystem.h>
#include <windows.h>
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
        //Get Score from game manager
        int finalScore = 0;
        auto managerView = registry.view<Score,GameManager>();
        for (auto manager : managerView)
        {
            Score score = registry.get<Score>(manager);
            finalScore = score.value;
        }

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
            Reset(registry);
            
            auto managerView = registry.view<GAME::Level>();
            GAME::Level& level = managerView.get<GAME::Level>(*managerView.begin());
            level.currentLevel = 1;

            SetGameState(registry, State::PLAYING);
            GAME::SetupGameLevels(registry, level.currentLevel);
        }


        ImGui::Spacing();
        if (ImGui::Button("Quit Game"))
            exit(0);
        

        ImGui::Spacing();
        if (ImGui::Button("High Scores", ImVec2(200, 40))) 
        {
            SetGameState(registry, State::HIGHSCORES);
        }

        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    void RenderPauseScreen(entt::registry& registry)
    {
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

            SetGameState(registry, State::PLAYING);
           
        }
        ImGui::Spacing();
        if (ImGui::Button("Quit Game"))
            exit(0);

        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    void RenderWinScreen(entt::registry& registry)
    {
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
           

            // Remove GameOver tag
            for (auto e : registry.view<GAME::GameOver>())
                registry.remove<GAME::GameOver>(e);

            Reset(registry);

            //Get the level component and reset back to 1
            auto levelView = registry.view<GAME::Level>();
            GAME::Level& level = levelView.get<GAME::Level>(*levelView.begin());
            level.currentLevel = 1;
            GAME::SetupGameLevels(registry, level.currentLevel);

            SetGameState(registry, State::PLAYING);
            
        }

        ImGui::Spacing();
        if (ImGui::Button("High Scores", ImVec2(200, 40))) 
        {
            SetGameState(registry, State::HIGHSCORES);
        }

        ImGui::Spacing();
        if (ImGui::Button("Quit Game"))
        {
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
            SetGameState(registry, State::TITLE);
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

    void RenderTitleMenu(entt::registry& registry, entt::entity& vulkanRenderer)
    {
        auto titleScene = registry.create();
        GAME::InitializeGameEntity(registry, titleScene, "Title");
        registry.emplace<GAME::TitleScene>(titleScene);

            ImGuiIO& io = ImGui::GetIO();
            ImVec2 windowSize = io.DisplaySize;
            ImVec2 titleWindowSize(300, 220); // Estimate, tweak as needed
            ImVec2 titleWindowPos(
                (windowSize.x - titleWindowSize.x) * 0.5f,
                (windowSize.y - titleWindowSize.y) * 0.5f
            );
            ImGui::SetNextWindowPos(titleWindowPos, ImGuiCond_Always);
            ImGui::Begin("TitleScreen", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);

            ImGui::SetWindowFontScale(2.5f);
            ImGui::TextColored(ImVec4(1, 1, 0.5, 1), "Moon Dug");
            ImGui::SetWindowFontScale(1.0f);
            ImGui::Spacing();

            if (ImGui::Button("Start Game", ImVec2(200, 40))) 
            {
                auto managerView = registry.view<GameManager, Level>();
                Level level = registry.get<Level>(*managerView.begin());

                GAME::SetupGameLevels(registry, level.currentLevel);

                auto titleView = registry.view<GAME::TitleScene>();
                for (auto scene : titleView)
                    registry.emplace_or_replace<GAME::ToDestroy>(scene);

                DRAW::PositionCamera(registry, 0, vulkanRenderer);

                SetGameState(registry, GAME::State::PLAYING);

                GAME::State state = GAME::GetGameState(registry);
            }
            ImGui::Spacing();
            if (ImGui::Button("Quit", ImVec2(200, 40))) 
            {
                exit(0);
            }

            ImGui::Spacing();
            if (ImGui::Button("High Scores", ImVec2(200, 40))) 
            {
                SetGameState(registry, GAME::State::HIGHSCORES);
            }

            ImGui::End();
    }


