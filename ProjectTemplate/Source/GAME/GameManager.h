#pragma once

#include "../../gateware-main/Gateware.h"
#include "../../entt-3.13.1/single_include/entt/entt.hpp"


namespace GAME
{
	using namespace GW::MATH;

	void ChangeEnemyInflationModel(entt::registry& registry, entt::entity entity);
	
	void BounceEnemy(GVECTORF enemyPos, GVECTORF& enemyVel, GOBBF& obstacleBox);
	void UpdateEnemyAI(entt::registry& registry, entt::entity enemy);
	void UpdateEnemyFiring(entt::registry& registry);
	void HandleEnemyFiring(entt::registry& registry, entt::entity enemy, entt::entity player);
	void InitializeGameEntity(entt::registry& registry, entt::entity& entity, std::string entityName);
	void InitializeGameEntity(entt::registry& registry, entt::entity& entity, std::string entityName, Transform transform);
	void InitializeEntityVelocity(entt::registry& registry, entt::entity& entity, std::string entityName);
	void InitializeEnemy(entt::registry& registry, entt::entity& enemy);
	void CollisionCheck_HoseEndvsEnemy(entt::registry& registry, entt::entity a, entt::entity b);
	void AddScoreAndPrint(entt::registry& registry, int points);
	void KillEnemy(entt::registry& registry, entt::entity& enemy);
	void SpawnCheeseIfReady(entt::registry& registry, int enemiesKilled, bool& cheeseSpawned);
	void UpdateLifetimeSystem(entt::registry& registry, float deltaTime);
	
	//Level initialization
	std::vector<std::vector<PathNode*>> LoadLevelLayout(const std::string& filepath, entt::registry& registry);
	void InitializeFromLayout(entt::registry& registry, const std::vector<std::vector<PathNode*>>& layout, float spacing);
	void InitializeNodes(entt::registry& registry, std::vector<std::vector<PathNode*>>& layout, float spacing);

	//Pathfinding
	bool ValidateNeighbor(int neighborRow, int neighborCol, int rows, int cols);
	PathNode* CoordinatesToPathNode(entt::registry& registry, Coordinates coords);
	GVECTORF CoordinatesToWorldPosition(entt::registry& registry, int row, int col);
	Coordinates WorldPosToCoordinates(entt::registry& registry, GVECTORF worldPos);
	PathNode* GetPlayerNode(entt::registry& registry);
	NodeVector* GetNodeVector(entt::registry& registry);
	std::vector<PathNode*>GetPathToNode(entt::registry& registry, PathNode* destination, entt::entity enemy);
	void Update_EnemyPaths(entt::registry& registry, double deltaTime, entt::entity enemy);
	void Update_EnemyVelocity(entt::registry& registry, entt::entity enemy);
	void UpdateNodeWalkable(entt::registry& registry, Coordinates coords);
	void GetPatrolDestination(entt::registry& registry, PathNode* currentNode, Patrol& patrolComp);
	void GetPatrolDirection(entt::registry& registry, PathNode* currentNode, Patrol& patrolComp);
	bool CheckNeighborWalkable(NodeVector* nodeVector, PathNode* currentNode, int rowOffset, int colOffset);
	void ClearNodeVector(entt::registry& registry);

	//Sound Effects
	void InitDigSounds();
	void CleanupDigSounds();
	void PlayDigSound();
}
	

