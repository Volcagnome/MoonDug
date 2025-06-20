#pragma once
#include "../../gateware-main/Gateware.h"
#include "../../entt-3.13.1/single_include/entt/entt.hpp"
#include "GameComponents.h"

using namespace GW::MATH;

namespace GAME
{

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
}