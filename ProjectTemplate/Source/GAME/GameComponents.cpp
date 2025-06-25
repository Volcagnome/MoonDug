#include "GameComponents.h"
#include "GameManager.h"
#include "../CCL.h"
#include "../DRAW/DrawComponents.h"
#include "../UTIL/Utilities.h"


void SpawnLevelCounters(entt::registry& registry, int level);

void GAME::SetupGameLevels(entt::registry& registry, int currentlevel, float tileSpacing)
{
	std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;
	DRAW::ModelManager manager = registry.ctx().get<DRAW::ModelManager>();
	std::vector<std::vector<GAME::PathNode*>> levelLayout;

	//Initialize Player same spawn location no matter the level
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

	switch (currentlevel)
	{
	case 1: //loads level 1
	{
		levelLayout = GAME::LoadLevelLayout("../Levels/Level1.txt", registry);
		GAME::InitializeFromLayout(registry, levelLayout, tileSpacing);
		GAME::InitializeNodes(registry, levelLayout, tileSpacing);
		GAME::InitializeDropRocks(registry);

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
		GAME::InitializeDropRocks(registry);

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
	case 3: //loads level 3
	{
		levelLayout = GAME::LoadLevelLayout("../Levels/Level3.txt", registry);
		GAME::InitializeFromLayout(registry, levelLayout, tileSpacing);
		GAME::InitializeNodes(registry, levelLayout, tileSpacing);
		GAME::InitializeDropRocks(registry);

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
		Level level;
		level.isWon = true;
		break;
	}
	default:
		break;
	}

	SpawnLevelCounters(registry, currentlevel);

}

void SpawnLevelCounters(entt::registry& registry, int level)
{
	float xValue = -43.0;

	for (int i = 0; i < level; i++)
	{
		auto levelCounter = registry.create();
		GAME::Transform counterTrans;
		GMatrix::IdentityF(counterTrans.objectTransform);
		counterTrans.objectTransform.row4 = { xValue,0,32.5f,1 };
		InitializeGameEntity(registry, levelCounter, "SpacePlant", counterTrans);
		registry.emplace<GAME::LevelCounter>(levelCounter);

		xValue += 4.0;
	}
	
}
