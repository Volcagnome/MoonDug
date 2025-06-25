#pragma once
#include "Pathfinding.h"

namespace GAME
{
	using namespace GW::MATH;

	void ChangeEnemyInflationModel(entt::registry& registry, entt::entity entity);
	void ChangeEnemyGhostModel(entt::registry& registry, entt::entity entity);
	
	void BounceEnemy(GVECTORF enemyPos, GVECTORF& enemyVel, GOBBF& obstacleBox);
	void UpdateEnemyAI(entt::registry& registry, entt::entity enemy);
	void UpdateEnemyFiring(entt::registry& registry, std::vector<entt::entity> activeEnemies);
	void HandleEnemyFiring(entt::registry& registry, entt::entity enemy, entt::entity player);
	void InitializeGameEntity(entt::registry& registry, entt::entity& entity, std::string entityName);
	void InitializeGameEntity(entt::registry& registry, entt::entity& entity, std::string entityName, Transform transform);
	void InitializeEntityVelocity(entt::registry& registry, entt::entity& entity, std::string entityName);
	void InitializeEnemy(entt::registry& registry, entt::entity& enemy);
	void CollisionCheck_HoseEndvsEnemy(entt::registry& registry, entt::entity a, entt::entity b);
	void AddScore(entt::registry& registry, int points);
	void KillEnemy(entt::registry& registry, entt::entity& enemy);
	void SpawnCheeseIfReady(entt::registry&);
	void UpdateLifetimeSystem(entt::registry& registry, float deltaTime);
	void RecordHighScore(entt::registry& registry);
	void Reset(entt::registry& registry);
	void CancelHose(entt::registry& registry);
	

	//Level initialization
	std::vector<std::vector<PathNode*>> LoadLevelLayout(const std::string& filepath, entt::registry& registry);
	void InitializeFromLayout(entt::registry& registry, const std::vector<std::vector<PathNode*>>& layout, float spacing);
	void InitializeNodes(entt::registry& registry, std::vector<std::vector<PathNode*>>& layout, float spacing);
	void InitializeDropRocks(entt::registry& registry);
	void RockWiggle(entt::registry& registry, entt::entity& rock, double deltaTime);
	void RockFall(entt::registry& registry, entt::entity& rock);

	//Sound Effects
	void InitDigSounds();
	void CleanupDigSounds();
	void PlayDigSound();
}
	

