
#ifndef GAME_COMPONENTS_H_
#define GAME_COMPONENTS_H_
#include "../../gateware-main/Gateware.h"

namespace GAME
{
	///*** Tags ***///
	struct Bullet {};
	struct Collidable {};
	struct Tile {};
	struct Obstacle {};
	struct ToDestroy {};
	struct GameOver {};
	struct GameManager {};
	struct FollowPlayer{};
	struct HoseEnd {};
	struct HoseAttached {};

	struct Cheese {}; // Add this tag for Cheese entities

	///*** Components ***///
	struct Player { int score; float attackCooldown; float speed; };
	struct Enemy { int enemyType = 0; int killPoints = 0; };
	struct Transform { GW::MATH::GMATRIXF	objectTransform;};
	struct Firing { float cooldown;};
	struct Deflate { float cooldown; };
	struct HoseWeapon
	{
		int maxLength = 0;
		int currentLength = 0;
		std::vector<entt::entity> hoseSegs;
		float extendInterval = 0;
		entt::entity attachedEnemy = entt::null;
	};
	struct HoseExtRet { bool isExtending;  float segmentCooldown; };

	struct Score { int value; }; // Add this to track score

	struct Invul { float cooldown; };
	struct Velocity { GW::MATH::GVECTORF velocity;};
	struct Health { int hp;};
	struct Shatters 
	{ 
		int initialShatterCount; 
		int shatterAmount; 
		float shatterScale;
	};
	struct Inflation
	{
		int inflationLevel = 0;
		int maxInflation = 0;
		int deflationCooldown = 0;
	};

	struct Coordinates
	{
		float x;
		float y;
	};
	
	void InitializeGameEntity(entt::registry& registry, entt::entity& entity, std::string entityName);
	void InitializeGameEntity(entt::registry& registry, entt::entity& entity, std::string entityName, Transform transform);
	void InitializeEntityVelocity(entt::registry& registry, entt::entity& entity, std::string entityName);
	void InitializeEnemy(entt::registry& registry, entt::entity& enemy);

	// If you moved cheese spawn to a helper, declare it here so GameManager.cpp can use it:
	void SpawnCheeseIfReady(entt::registry& registry, int enemiesKilled, bool& cheeseSpawned);

	std::vector<std::vector<bool>> LoadLevelLayout(const std::string& filepath);
	void InitializeFromLayout(entt::registry& registry, const std::vector<std::vector<bool>>& layout);

}// namespace GAME
#endif // !GAME_COMPONENTS_H_