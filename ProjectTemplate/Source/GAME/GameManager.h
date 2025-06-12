#pragma once

#include "../../gateware-main/Gateware.h"
#include "../../entt-3.13.1/single_include/entt/entt.hpp"

namespace GAME
{
		using namespace GW::MATH;

		void ChangeEnemyInflationModel(entt::registry& registry, entt::entity entity);
		void BounceEnemy(GVECTORF enemyPos, GVECTORF& enemyVel, GOBBF& obstacleBox);
		void UpdateEnemyAI(entt::registry& registry);
		void InitializeGameEntity(entt::registry& registry, entt::entity& entity, std::string entityName);
		void InitializeGameEntity(entt::registry& registry, entt::entity& entity, std::string entityName, Transform transform);
		void InitializeEntityVelocity(entt::registry& registry, entt::entity& entity, std::string entityName);
		void InitializeEnemy(entt::registry& registry, entt::entity& enemy);
		void CollisionCheck_HoseEndvsEnemy(entt::registry& registry, entt::entity a, entt::entity b);
		void AddScoreAndPrint(entt::registry& registry, int points);
		void KillEnemy(entt::registry& registry, entt::entity& enemy);
		void SpawnCheeseIfReady(entt::registry& registry, int enemiesKilled, bool& cheeseSpawned);
}
	

