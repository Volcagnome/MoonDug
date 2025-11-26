// main entry point for the application
// enables components to define their behaviors locally in an .hpp file
#include "CCL.h"
#include "UTIL/Utilities.h"
// include all components, tags, and systems used by this program
#include "DRAW/DrawComponents.h"
#include "GAME/GameManager.h"
#include "APP/Window.hpp"
#include <mmsystem.h>
#include <windows.h>
#include "imgui.h"
#include "backends/imgui_impl_win32.h"
#include "backends/imgui_impl_vulkan.h"

#pragma comment(lib, "winmm.lib")

#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

// Local routines for specific application behavior
void GraphicsBehavior(entt::registry& registry);
void GameplayBehavior(entt::registry& registry);
void MainLoopBehavior(entt::registry& registry);

// Architecture is based on components/entities pushing updates to other components/entities (via "patch" function)
int main()
{
	// All components, tags, and systems are stored in a single registry
	entt::registry registry;	

	// initialize the ECS Component Logic
	CCL::InitializeComponentLogic(registry);

	// Seed the rand
	unsigned int time = std::chrono::steady_clock::now().time_since_epoch().count();
	srand(time);

	registry.ctx().emplace<UTIL::Config>();

	GraphicsBehavior(registry); // create windows, surfaces, and renderers

	GameplayBehavior(registry); // create entities and components for gameplay

	MainLoopBehavior(registry); // update windows and input

	// clear all entities and components from the registry
	// invokes on_destroy() for all components that have it
	// registry will still be intact while this is happening
	registry.clear(); 

	GAME::CleanupDigSounds();

	return 0; // now destructors will be called for all components
}

// This function will be called by the main loop to update the graphics
// It will be responsible for loading the Level, creating the VulkanRenderer, and all VulkanInstances
void GraphicsBehavior(entt::registry& registry)
{
	std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

	// Add an entity to handle all the graphics data
	auto display = registry.create();

	// TODO: Emplace CPULevel. Placing here to reduce occurrence of a json race condition crash

	std::string levelFile = (*config).at("Level1").at("levelFile").as<std::string>();
	std::string modelFolder= (*config).at("Level1").at("modelPath").as<std::string>();

	registry.emplace<DRAW::CPULevel>(display, DRAW::CPULevel{ levelFile, modelFolder });

	// Emplace and initialize Window component
	int windowWidth = (*config).at("Window").at("width").as<int>();
	int windowHeight = (*config).at("Window").at("height").as<int>();
	int startX = (*config).at("Window").at("xstart").as<int>();
	int startY = (*config).at("Window").at("ystart").as<int>();
	registry.emplace<APP::Window>(display,
		APP::Window{ startX, startY, windowWidth, windowHeight, GW::SYSTEM::GWindowStyle::WINDOWEDBORDERED, "Moon Dug"});

	// Create the input
	auto& input =  registry.ctx().emplace<UTIL::Input>();
	auto& window = registry.get<GW::SYSTEM::GWindow>(display);
	input.bufferedInput.Create(window);
	input.immediateInput.Create(window);
	input.gamePads.Create();
	auto& pressEvents = registry.ctx().emplace<GW::CORE::GEventCache>();
	pressEvents.Create(32);
	input.bufferedInput.Register(pressEvents);
	input.gamePads.Register(pressEvents);

	//Initialize imGUI
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	ImGui::StyleColorsClassic();

	GW::SYSTEM::UNIVERSAL_WINDOW_HANDLE windowHandle;
	if (window.GetWindowHandle(windowHandle) == GW::GReturn::SUCCESS)
	{

		ImGui_ImplWin32_Init((HWND)windowHandle.window);
		DRAW::imGUI imGUIcomp;
		imGUIcomp.windowHandle = windowHandle;
		registry.emplace<DRAW::imGUI>(display, imGUIcomp);

	}

	// Create a transient component to initialize the Renderer
	std::string vertShader = (*config).at("Shaders").at("vertex").as<std::string>();
	std::string pixelShader = (*config).at("Shaders").at("pixel").as<std::string>();
	registry.emplace<DRAW::VulkanRendererInitialization>(display,
		DRAW::VulkanRendererInitialization{ 
			vertShader, pixelShader,
			{ {0.2f, 0.2f, 0.25f, 1} } , { 1.0f, 0u }, 75.f, 0.1f, 100.0f });
	registry.emplace<DRAW::VulkanRenderer>(display);
	
	// TODO : Emplace GPULevel
	registry.emplace<DRAW::GPULevel>(display);

	// Register for Vulkan clean up
	GW::CORE::GEventResponder shutdown;
	shutdown.Create([&](const GW::GEvent& e) {
		GW::GRAPHICS::GVulkanSurface::Events event;
		GW::GRAPHICS::GVulkanSurface::EVENT_DATA data;
		if (+e.Read(event, data) && event == GW::GRAPHICS::GVulkanSurface::Events::RELEASE_RESOURCES) {
			registry.clear<DRAW::VulkanRenderer>();
		}
		});
	registry.get<DRAW::VulkanRenderer>(display).vlkSurface.Register(shutdown);
	registry.emplace<GW::CORE::GEventResponder>(display, shutdown.Relinquish());

	// Create a camera and emplace it
	DRAW::PositionCamera(registry, 120, display);
}

// This function will be called by the main loop to update the gameplay
// It will be responsible for updating the VulkanInstances and any other gameplay components
void GameplayBehavior(entt::registry& registry)
{
	std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;
	DRAW::ModelManager manager = registry.ctx().get<DRAW::ModelManager>();
	
	//Initialize Game Manager
	auto gameManager = registry.create();
	registry.emplace<GAME::GameManager>(gameManager);
	GAME::NodeVector nodeVec;
	nodeVec.tileSpacing = 5.0f;
	registry.emplace<GAME::NodeVector>(gameManager, nodeVec);
	registry.emplace<GAME::HighScore>(gameManager);
	registry.emplace<GAME::Score>(gameManager);
	GAME::GameState state;
	state.currentState = GAME::State::TITLE;
	registry.emplace<GAME::GameState>(gameManager, state);

	GAME::Level level;
	level.currentLevel = 1;
	
	int levelCount = 0;

	for (const auto& entry : fs::directory_iterator("../Levels"))
	{
		if (fs::is_regular_file(entry.status()))
			++levelCount;
	}

	level.finalLevel = levelCount - 1;
	registry.emplace<GAME::Level>(gameManager, level);

	waveOutSetVolume(NULL, 0x10001000);
	PlaySound(TEXT("../Audio/Journey_in_Space.wav"), NULL, SND_ASYNC | SND_FILENAME | SND_LOOP);

	GAME::InitDigSounds();
}


// This function will be called by the main loop to update the main loop
// It will be responsible for updating any created windows and handling any input
void MainLoopBehavior(entt::registry& registry)
{	
	// main loop
	int closedCount; // count of closed windows
	auto winView = registry.view<APP::Window>(); // for updating all windows
	auto& deltaTime = registry.ctx().emplace<UTIL::DeltaTime>().dtSec;
		
	// for updating all windows
	do {
		// Set the delta time
		static auto start = std::chrono::steady_clock::now();
		double elapsed = std::chrono::duration<double>(
			std::chrono::steady_clock::now() - start).count();
		start = std::chrono::steady_clock::now();
		// Cap delta time to min 30 fps. This will prevent too much time from simulating when dragging the window
		if(elapsed > 1.0 / 30.0)
		{
			elapsed = 1.0 / 30.0;
		}
		deltaTime = elapsed;


		MSG msg;
		while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE))
		{
			if (msg.message == WM_QUIT) {
				// Mark all windows as closed, or set a flag to exit your loop
				for (auto entity : winView)
					registry.emplace_or_replace<APP::WindowClosed>(entity);
				break; // exit message pump early
			}
			TranslateMessage(&msg);
			DispatchMessage(&msg);
		}

		// TODO : Update Game

		auto gameManagerView = registry.view<GAME::GameManager>();
		for (auto entity : gameManagerView)
		{
			if (!registry.all_of<GAME::GameOver>(entity) && GAME::GetGameState(registry) == GAME::State::PLAYING)
			{
				registry.patch<GAME::GameManager>(entity);
			}
		}

		closedCount = 0;
		// find all Windows that are not closed and call "patch" to update them
		for (auto entity : winView) {

			if (registry.any_of<APP::WindowClosed>(entity))
				++closedCount;
			else
				registry.patch<APP::Window>(entity); // calls on_update()
				
		}
	} while (winView.size() != closedCount); // exit when all windows are closed


	GAME::ClearNodeVector(registry);
}


