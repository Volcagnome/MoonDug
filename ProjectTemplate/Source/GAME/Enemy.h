#pragma once

namespace GAME
{

	//Enemy
	void UpdateEnemyGhostState(entt::registry& registry, double deltaTime);
	void ChangeEnemyInflationModel(entt::registry& registry, entt::entity entity);
	void ChangeEnemyGhostModel(entt::registry& registry, entt::entity entity);
	void UpdateEnemyAI(entt::registry& registry, entt::entity enemy);
	void UpdateEnemyFiring(entt::registry& registry);
	void HandleEnemyFiring(entt::registry& registry, entt::entity enemy, entt::entity player);
	void UpdateInflatedEnemies(entt::registry& registry, double deltaTime);

}