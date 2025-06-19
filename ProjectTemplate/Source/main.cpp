// main entry point for the application
// enables components to define their behaviors locally in an .hpp file
#include "CCL.h"
#include "UTIL/Utilities.h"
// include all components, tags, and systems used by this program
#include "DRAW/DrawComponents.h"
#include "GAME/GameComponents.h"
#include "GAME/GameManager.h"
#include "APP/Window.hpp"
#include <mmsystem.h>
#include <windows.h>
#include "imgui.h"
#include "backends/imgui_impl_win32.h"
#include "backends/imgui_impl_vulkan.h"

#pragma comment(lib, "winmm.lib")

// Local routines for specific application behavior
void GraphicsBehavior(entt::registry& registry);
void GameplayBehavior(entt::registry& registry);
void MainLoopBehavior(entt::registry& registry);
ImGuiKey MapVirtualKeyToImGuiKey(unsigned int vk);
void SetupGameLevels(entt::registry& registry, int currentlevel, float tileSpacing);
//LRESULT CALLBACK CustomWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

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
	GW::MATH::GMATRIXF initialCamera;
	GW::MATH::GVECTORF translate = { 0.0f,  47.0f, -0.01f };//45.0f, -5.0f };
	GW::MATH::GVECTORF lookat = { 0.0f, 0.0f, 0.0f };
	GW::MATH::GVECTORF up = { 0.0f, 1.0f, 0.0f };
	GW::MATH::GMatrix::TranslateGlobalF(initialCamera, translate, initialCamera);
	GW::MATH::GMatrix::LookAtLHF(translate, lookat, up, initialCamera);
	// Inverse to turn it into a camera matrix, not a view matrix. This will let us do
	// camera manipulation in the component easier
	GW::MATH::GMatrix::InverseF(initialCamera, initialCamera);
	registry.emplace<DRAW::Camera>(display,
		DRAW::Camera{ initialCamera });



}



// This function will be called by the main loop to update the gameplay
// It will be responsible for updating the VulkanInstances and any other gameplay components
void GameplayBehavior(entt::registry& registry)
{
	std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;
	DRAW::ModelManager manager = registry.ctx().get<DRAW::ModelManager>();
	auto stateEntity = registry.create();
	registry.emplace<GAME::GameState>(stateEntity);


	//Initialize Player
	auto player = registry.create();
	GAME::InitializeGameEntity(registry, player, "Player");
	GAME::Player playerComp;
	playerComp.attackCooldown = (*config).at("Player").at("firerate").as<float>();
	playerComp.speed = (*config).at("Player").at("speed").as<float>();
	registry.emplace<GAME::Player>(player, playerComp);
	GAME::Health playerHealth;
	playerHealth.hp = (*config).at("Player").at("hitpoints").as<int>();
	registry.emplace<GAME::Health>(player, playerHealth);
	GAME::HoseWeapon playerHose;
	playerHose.maxLength = (*config).at("HoseSeg").at("maxLength").as<int>();
	playerHose.extendInterval = (*config).at("HoseSeg").at("extendInterval").as<float>();
	registry.emplace<GAME::HoseWeapon>(player, playerHose);
	registry.emplace<GAME::Score>(player);

	////Initialize Enemy
	//auto enemy = registry.create();
	//GAME::InitializeGameEntity(registry, enemy, "Enemy1");
	//GAME::Enemy enemyComp;
	//enemyComp.enemyType = 1;
	//enemyComp.killPoints = (*config).at("Enemy1").at("killPoints").as<int>();
	//registry.emplace<GAME::Enemy>(enemy, enemyComp);

	//GAME::InitializeEnemy(registry, enemy);
	//GAME::Shatters enemyShatter;
	//enemyShatter.initialShatterCount = (*config).at("Enemy1").at("initialShatterCount").as<int>();
	//enemyShatter.shatterAmount = (*config).at("Enemy1").at("shatterAmount").as<int>();
	//enemyShatter.shatterScale = (*config).at("Enemy1").at("shatterScale").as<float>();
	//registry.emplace<GAME::Shatters>(enemy, enemyShatter);

	////Initialize Enemy2
	//auto enemy2 = registry.create();
	//GAME::InitializeGameEntity(registry, enemy2, "Enemy2");
	//GAME::Enemy enemyComp2;
	//enemyComp2.enemyType = 2;
	//enemyComp2.killPoints = (*config).at("Enemy2").at("killPoints").as<int>();
	//registry.emplace<GAME::Enemy>(enemy2, enemyComp2);

	//GAME::InitializeEnemy(registry, enemy2);
	//GAME::Shatters enemyShatter2;
	//enemyShatter2.initialShatterCount = (*config).at("Enemy2").at("initialShatterCount").as<int>();
	//enemyShatter2.shatterAmount = (*config).at("Enemy2").at("shatterAmount").as<int>();
	//enemyShatter2.shatterScale = (*config).at("Enemy2").at("shatterScale").as<float>();
	//registry.emplace<GAME::Shatters>(enemy2, enemyShatter2);


	//Initialize Game Manager
	float tileSpacing = 5.0f;
	auto gameManager = registry.create();
	registry.emplace<GAME::GameManager>(gameManager);
	GAME::NodeVector nodeVec;
	nodeVec.tileSpacing = tileSpacing;
	registry.emplace<GAME::NodeVector>(gameManager, nodeVec);

	//Loading the Level temp setup for proper testing.
	/*std::vector<std::vector<GAME::PathNode*>> Level2Layout = GAME::LoadLevelLayout("../Levels/Level2.txt", registry);
	GAME::InitializeFromLayout(registry, Level2Layout, tileSpacing);
	GAME::InitializeNodes(registry, Level2Layout, tileSpacing);
	GAME::Transform& Enemy1trans = registry.get<GAME::Transform>(enemy);
	Enemy1trans.objectTransform.row4.x = -25;
	Enemy1trans.objectTransform.row4.z = 15;
	GAME::Transform& Enemy2trans = registry.get<GAME::Transform>(enemy2);
	Enemy2trans.objectTransform.row4.x = -30;
	Enemy2trans.objectTransform.row4.z = -22;*/

	GAME::Level level;
	level.currentLevel = 3;
	SetupGameLevels(registry, level.currentLevel, tileSpacing);

	//Prints initial score to console
	GAME::AddScoreAndPrint(registry, 0);

	waveOutSetVolume(NULL, 0x33333333);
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
			if (!registry.all_of<GAME::GameOver>(entity))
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

ImGuiKey MapVirtualKeyToImGuiKey(unsigned int vk)
{
	switch (vk)
	{
	case 'W': return ImGuiKey_W;
	case 'A': return ImGuiKey_A;
	case 'S': return ImGuiKey_S;
	case 'D': return ImGuiKey_D;
	case VK_RETURN: return ImGuiKey_Enter;
	case VK_ESCAPE: return ImGuiKey_Escape;
	case VK_UP: return ImGuiKey_UpArrow;
	case VK_DOWN: return ImGuiKey_DownArrow;
	case VK_LEFT: return ImGuiKey_LeftArrow;
	case VK_RIGHT: return ImGuiKey_RightArrow;
		// Add any other keys you want to support here
	default: return ImGuiKey_None;
	}
}

void SetupGameLevels(entt::registry& registry, int currentlevel, float tileSpacing)
{
	std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;
	DRAW::ModelManager manager = registry.ctx().get<DRAW::ModelManager>();
	std::vector<std::vector<GAME::PathNode*>> levelLayout;


	switch (currentlevel)
	{
	case 1: //loads level 1
	{
		levelLayout = GAME::LoadLevelLayout("../Levels/Level1.txt", registry);
		GAME::InitializeFromLayout(registry, levelLayout, tileSpacing);
		GAME::InitializeNodes(registry, levelLayout, tileSpacing);

		//Initialize Enemy
		auto enemy = registry.create();
		GAME::InitializeGameEntity(registry, enemy, "Enemy1");
		GAME::Enemy enemyComp;
		enemyComp.enemyType = 1;
		enemyComp.killPoints = (*config).at("Enemy1").at("killPoints").as<int>();
		registry.emplace<GAME::Enemy>(enemy, enemyComp);
		GAME::InitializeEnemy(registry, enemy);

		//Initialize Enemy2
		auto enemy2 = registry.create();
		GAME::InitializeGameEntity(registry, enemy2, "Enemy2");
		GAME::Enemy enemyComp2;
		enemyComp2.enemyType = 2;
		enemyComp2.killPoints = (*config).at("Enemy2").at("killPoints").as<int>();
		registry.emplace<GAME::Enemy>(enemy2, enemyComp2);
		GAME::InitializeEnemy(registry, enemy2);

		GAME::Transform& Enemy1trans = registry.get<GAME::Transform>(enemy);
		Enemy1trans.objectTransform.row4.x = 30;
		Enemy1trans.objectTransform.row4.z = 15;
		GAME::Transform& Enemy2trans = registry.get<GAME::Transform>(enemy2);
		Enemy2trans.objectTransform.row4.x = -30;
		Enemy2trans.objectTransform.row4.z = -22;
		break;
	}
	case 2: //loads level 2
	{
		levelLayout = GAME::LoadLevelLayout("../Levels/Level2.txt", registry);
		GAME::InitializeFromLayout(registry, levelLayout, tileSpacing);
		GAME::InitializeNodes(registry, levelLayout, tileSpacing);

		//Initialize Enemy
		auto enemy = registry.create();
		GAME::InitializeGameEntity(registry, enemy, "Enemy1");
		GAME::Enemy enemyComp;
		enemyComp.enemyType = 1;
		enemyComp.killPoints = (*config).at("Enemy1").at("killPoints").as<int>();
		registry.emplace<GAME::Enemy>(enemy, enemyComp);
		GAME::InitializeEnemy(registry, enemy);

		//Initialize Enemy2
		auto enemy2 = registry.create();
		GAME::InitializeGameEntity(registry, enemy2, "Enemy2");
		GAME::Enemy enemyComp2;
		enemyComp2.enemyType = 2;
		enemyComp2.killPoints = (*config).at("Enemy2").at("killPoints").as<int>();
		registry.emplace<GAME::Enemy>(enemy2, enemyComp2);
		GAME::InitializeEnemy(registry, enemy2);

		//Initialize Enemy3
		auto enemy3 = registry.create();
		GAME::InitializeGameEntity(registry, enemy3, "Enemy2");
		GAME::Enemy enemyComp3;
		enemyComp3.enemyType = 2;
		enemyComp3.killPoints = (*config).at("Enemy2").at("killPoints").as<int>();
		registry.emplace<GAME::Enemy>(enemy3, enemyComp3);
		GAME::InitializeEnemy(registry, enemy3);

		GAME::Transform& Enemy1trans = registry.get<GAME::Transform>(enemy);
		Enemy1trans.objectTransform.row4.x = -25;
		Enemy1trans.objectTransform.row4.z = 15;
		GAME::Transform& Enemy2trans = registry.get<GAME::Transform>(enemy2);
		Enemy2trans.objectTransform.row4.x = -30;
		Enemy2trans.objectTransform.row4.z = -22;
		GAME::Transform& Enemy3trans = registry.get<GAME::Transform>(enemy3);
		Enemy3trans.objectTransform.row4.x = 38;
		Enemy3trans.objectTransform.row4.z = 15;
		break;
	}
	case 3:
	{
		levelLayout = GAME::LoadLevelLayout("../Levels/Level3.txt", registry);
		GAME::InitializeFromLayout(registry, levelLayout, tileSpacing);
		GAME::InitializeNodes(registry, levelLayout, tileSpacing);

		//Initialize Enemy
		auto enemy = registry.create();
		GAME::InitializeGameEntity(registry, enemy, "Enemy1");
		GAME::Enemy enemyComp;
		enemyComp.enemyType = 1;
		enemyComp.killPoints = (*config).at("Enemy1").at("killPoints").as<int>();
		registry.emplace<GAME::Enemy>(enemy, enemyComp);
		GAME::InitializeEnemy(registry, enemy);

		//Initialize Enemy2
		auto enemy2 = registry.create();
		GAME::InitializeGameEntity(registry, enemy2, "Enemy2");
		GAME::Enemy enemyComp2;
		enemyComp2.enemyType = 2;
		enemyComp2.killPoints = (*config).at("Enemy2").at("killPoints").as<int>();
		registry.emplace<GAME::Enemy>(enemy2, enemyComp2);
		GAME::InitializeEnemy(registry, enemy2);

		//Initialize Enemy3
		auto enemy3 = registry.create();
		GAME::InitializeGameEntity(registry, enemy3, "Enemy2");
		GAME::Enemy enemyComp3;
		enemyComp3.enemyType = 2;
		enemyComp3.killPoints = (*config).at("Enemy2").at("killPoints").as<int>();
		registry.emplace<GAME::Enemy>(enemy3, enemyComp3);
		GAME::InitializeEnemy(registry, enemy3);

		//Initialize Enemy4
		auto enemy4 = registry.create();
		GAME::InitializeGameEntity(registry, enemy4, "Enemy1");
		GAME::Enemy enemyComp4;
		enemyComp4.enemyType = 1;
		enemyComp4.killPoints = (*config).at("Enemy1").at("killPoints").as<int>();
		registry.emplace<GAME::Enemy>(enemy4, enemyComp4);
		GAME::InitializeEnemy(registry, enemy4);

		GAME::Transform& Enemy1trans = registry.get<GAME::Transform>(enemy3);
		Enemy1trans.objectTransform.row4.x = -35;
		Enemy1trans.objectTransform.row4.z = 20;
		GAME::Transform& Enemy2trans = registry.get<GAME::Transform>(enemy2);
		Enemy2trans.objectTransform.row4.x = 30;
		Enemy2trans.objectTransform.row4.z = -22;
		GAME::Transform& Enemy3trans = registry.get<GAME::Transform>(enemy);
		Enemy3trans.objectTransform.row4.x = 35;
		Enemy3trans.objectTransform.row4.z = 15;
		GAME::Transform& Enemy4trans = registry.get<GAME::Transform>(enemy4);
		Enemy4trans.objectTransform.row4.x = -35;
		Enemy4trans.objectTransform.row4.z = -22;

		break;
	}
	default:
		break;
	}

}


//LRESULT CALLBACK CustomWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
//{
//	extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
//
//	if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
//		return true;
//
//	return DefWindowProc(hWnd, msg, wParam, lParam);
//}

