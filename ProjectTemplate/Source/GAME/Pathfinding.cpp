#include "Pathfinding.h"
#include "GameComponents.h"
#include "../CCL.h"
#include "../UTIL/Utilities.h"
#include <queue>
#include <random>

using namespace GW::MATH;

namespace GAME
{
	//Checks if neighbor's coordinates are valid (within the grid)
	bool ValidateNeighbor(int neighborRow, int neighborCol, int rows, int cols)
	{
		return (neighborRow >= 0 && neighborRow < rows && neighborCol >= 0 && neighborCol < cols);
	}

	//Returns the NodeVector component holding the vector of PathNodes
	NodeVector* GetNodeVector(entt::registry& registry)
	{
		auto nodeVectorView = registry.view<NodeVector>();
		for (auto entity : nodeVectorView)
		{
			return &registry.get<NodeVector>(entity);
		}
		return nullptr;
	}

	//Converts a node's grid coordinates to a world position
	GVECTORF CoordinatesToWorldPosition(entt::registry& registry, int row, int column)
	{
		GVECTORF worldPos = { 0, 0, 0, 1 };

		NodeVector* nodeVector = GetNodeVector(registry);

		if (nodeVector->pathNodes.empty())
			return worldPos;

		int rows = nodeVector->pathNodes.size();
		int cols = nodeVector->pathNodes[0].size();
		float spacing = nodeVector->tileSpacing;


		float startX = -((cols - 1) / 2.0f) * spacing;
		float startY = ((rows - 2) / 2.0f) * spacing;

		worldPos.x = startX + column * spacing;
		worldPos.z = startY - row * spacing;

		return worldPos;
	}

	//Converts a world position to the nearest grid coordinate
	Coordinates WorldPosToCoordinates(entt::registry& registry, GVECTORF worldPos)
	{
		Coordinates gridCoords = { 0, 0 };

		NodeVector* layoutComp = GetNodeVector(registry);
		float spacing = layoutComp->tileSpacing;



		if (layoutComp->pathNodes.empty())
			return gridCoords;

		int rows = layoutComp->pathNodes.size();
		int cols = layoutComp->pathNodes[0].size();

		float startX = -((cols - 1) / 2.0f) * spacing;
		float startY = ((rows - 2) / 2.0f) * spacing;

		// Calculate column (x) and row (y) based on spacing
		int x = std::round((worldPos.x - startX) / spacing);
		int y = std::round((startY - worldPos.z) / spacing);

		// Validate bounds
		if (x >= 0 && x < cols && y >= 0 && y < rows)
		{
			gridCoords.column = x;
			gridCoords.row = y;
		}

		return gridCoords;
	}

	//Returns the closest node to the player
	PathNode* GetPlayerNode(entt::registry& registry)
	{
		Transform playerTrans;
		auto playerView = registry.view<Player, Transform>();
		for (auto player : playerView)
			playerTrans = registry.get<Transform>(player);

		GVECTORF playerPos = playerTrans.objectTransform.row4;
		Coordinates playerCoords = WorldPosToCoordinates(registry, playerPos);

		return CoordinatesToPathNode(registry, playerCoords);
	}

	//Returns the PathNode at the given coordinates
	PathNode* CoordinatesToPathNode(entt::registry& registry, Coordinates coords)
	{
		NodeVector* vec = GetNodeVector(registry);

		return vec->pathNodes[coords.row][coords.column];
	}

	//Plots a path to the given node
	std::vector<PathNode*>GetPathToNode(entt::registry& registry, PathNode* destination, entt::entity enemy)
	{
		Transform enemyTrans = registry.get<Transform>(enemy);

		Coordinates enemyCoords = WorldPosToCoordinates(registry, enemyTrans.objectTransform.row4);
		PathNode* enemyNode = CoordinatesToPathNode(registry, enemyCoords);

		std::queue<PathNode*> frontier;						//queue of nodes to check for walkable neighbors
		std::unordered_map<PathNode*, PathNode*> cameFrom;  //tracks accumulated path
		std::unordered_set<PathNode*> visited;				//tracks nodes already visited

		//Starts at enemy's current node
		frontier.push(enemyNode);
		visited.insert(enemyNode);

		while (!frontier.empty())
		{
			//Gets first node in queue
			PathNode* current = frontier.front();
			frontier.pop();

			//Checks if node is the destination node, if so we have arrived and exits loop
			if (current == destination)
				break;


			for (PathNode* neighbor : current->neighbors)
			{
				//If we have not arrived, checks each neighbor, if we have already visited or neighbor is not walkable, skips. 
				if (!neighbor->isWalkable || visited.find(neighbor) != visited.end())
					continue;

				//otherwise adds neighbor to queue, marks as visited and records node that led to that neighbor
				frontier.push(neighbor);
				visited.insert(neighbor);
				cameFrom[neighbor] = current;
			}
		}

		std::vector<PathNode*> path;

		//If the destination is not in the cameFrom map, there is no path to the destination. Returns an empty path vector.
		if (cameFrom.find(destination) == cameFrom.end()) {
			return path;
		}

		PathNode* current = destination;

		//Starts at destination node and backtracks through the cameFrom map, adding nodes to the path vector until 
		// the enemy's starting node is reached.
		while (current != enemyNode)
		{
			path.push_back(current);
			current = cameFrom[current];
		}

		//reverses the order of the nodes in the vector so it starts at the enemy's node and returns the path
		std::reverse(path.begin(), path.end());

		return path;

	}

	void Update_EnemyPaths(entt::registry& registry, double deltaTime, entt::entity enemy)
	{
		Inflation infl = registry.get<Inflation>(enemy);
		Enemy enemyComp = registry.get<Enemy>(enemy);

		//If enemy is currentlly inflated or squished, skips pathfinding
		if (infl.inflationLevel > 0 || enemyComp.isSquished)
			return;

		Path& pathComp = registry.get<Path>(enemy);

		//Attempts to find a path to the player
		std::vector<PathNode*> toPlayer = GetPathToNode(registry, GetPlayerNode(registry), enemy);

		//If not empty, sets current destination to the world position of the first node of the path vector
		if (!toPlayer.empty())
		{
			pathComp.path = toPlayer;
			pathComp.currentDest = pathComp.path[0]->position;

			return;
		}

		auto& transform = registry.get<Transform>(enemy);
		PathNode* enemyNode = CoordinatesToPathNode(registry, WorldPosToCoordinates(registry, transform.objectTransform.row4));

		if (!registry.any_of<Patrol>(enemy))
		{
			std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

			Patrol patrolComp;
			float coolMin = (*config).at("CommonEnemyStats").at("patrolCooldownMin").as<float>();
			float coolMax = (*config).at("CommonEnemyStats").at("patrolCooldownMax").as<float>();

			std::random_device rd;
			std::mt19937 gen(rd());
			std::uniform_real_distribution<float> distrib(coolMin, coolMax);

			patrolComp.currentCooldown = distrib(gen);

			GetPatrolDirection(registry, enemyNode, patrolComp);
			GetPatrolDestination(registry, enemyNode, patrolComp);

			if (patrolComp.patrolDestination != nullptr)
			{
				registry.emplace<Patrol>(enemy, patrolComp);
				auto patrolPath = GetPathToNode(registry, patrolComp.patrolDestination, enemy);
				pathComp.path = patrolPath;
				if(!patrolPath.empty())
					pathComp.currentDest = patrolPath[0]->position;
			}
		}
		else
		{
			auto& patrolComp = registry.get<Patrol>(enemy);

			if (patrolComp.currentCooldown > 0)
			{
				patrolComp.currentCooldown -= deltaTime;

				if (pathComp.path.empty())
				{
					//Arrived at patrol destination
					patrolComp.patrolDirection = static_cast<Patrol::Direction>(-1 * patrolComp.patrolDirection);

					GetPatrolDestination(registry, enemyNode, patrolComp);
					auto patrolPath = GetPathToNode(registry, patrolComp.patrolDestination, enemy);

					if (!patrolPath.empty())
					{
						pathComp.path = patrolPath;

						if (!patrolPath.empty())
							pathComp.currentDest = patrolPath[0]->position;
					}
				}
			}
			else
			{
				registry.emplace_or_replace<Ghost>(enemy);
			}

		}
	}

	void GetPatrolDirection(entt::registry& registry, PathNode* currentNode, Patrol& patrolComp)
	{
		NodeVector* vec = GetNodeVector(registry);

		if (vec->pathNodes.empty())
			return;

		int rows = vec->pathNodes.size();
		int cols = vec->pathNodes[0].size();

		//Check which direction is walkable

		//Top neighbor
		if (CheckNeighborWalkable(vec, currentNode, -1, 0))
			patrolComp.patrolDirection = patrolComp.Up;

		//Right neighbor
		else if (CheckNeighborWalkable(vec, currentNode, 0, 1))
			patrolComp.patrolDirection = patrolComp.Right;

		//Bottom neighbor
		else if (CheckNeighborWalkable(vec, currentNode, 1, 0))
			patrolComp.patrolDirection = patrolComp.Down;

		//Left neighbor
		else if (CheckNeighborWalkable(vec, currentNode, 0, -1))
			patrolComp.patrolDirection = patrolComp.Left;
	}

	void GetPatrolDestination(entt::registry& registry, PathNode* currentNode, Patrol& patrolComp)
	{
		//Find furthest walkable node in that direction

		bool hitWall = false;

		PathNode* walkableNeighbor = currentNode;

		NodeVector* vec = GetNodeVector(registry);

		while (!hitWall)
		{
			switch (patrolComp.patrolDirection)
			{
			case(patrolComp.Up):
			{
				if (CheckNeighborWalkable(vec, walkableNeighbor, -1, 0))
					walkableNeighbor = vec->pathNodes[walkableNeighbor->row - 1][walkableNeighbor->column];
				else
					hitWall = true;
				break;
			}
			case(patrolComp.Right):
			{
				if (CheckNeighborWalkable(vec, walkableNeighbor, 0, 1))
					walkableNeighbor = vec->pathNodes[walkableNeighbor->row][walkableNeighbor->column + 1];
				else
					hitWall = true;
				break;
			}
			case(patrolComp.Down):
			{
				if (CheckNeighborWalkable(vec, walkableNeighbor, 1, 0))
					walkableNeighbor = vec->pathNodes[walkableNeighbor->row + 1][walkableNeighbor->column];
				else
					hitWall = true;
				break;
			}
			case(patrolComp.Left):
			{
				if (CheckNeighborWalkable(vec, walkableNeighbor, 0, -1))
					walkableNeighbor = vec->pathNodes[walkableNeighbor->row][walkableNeighbor->column - 1];
				else
					hitWall = true;
				break;
			}
			default:
				hitWall = true;
			}
		}

		patrolComp.patrolDestination = walkableNeighbor;
	}

	bool CheckNeighborWalkable(NodeVector* nodeVector, PathNode* currentNode, int rowOffset, int colOffset)
	{
		int rows = nodeVector->pathNodes.size();
		int cols = nodeVector->pathNodes[0].size();

		bool result = false;

		if (ValidateNeighbor(currentNode->row + rowOffset, currentNode->column + colOffset, rows, cols))
		{
			if (nodeVector->pathNodes[currentNode->row + rowOffset][currentNode->column + colOffset]->isWalkable)
			{
				result = true;
			}
		}

		return result;
	}

	void Update_EnemyVelocity(entt::registry& registry, entt::entity enemy)
	{
		auto& trans = registry.get<Transform>(enemy);
		auto& vel = registry.get<Velocity>(enemy);
		auto& pathComp = registry.get<Path>(enemy);
		Enemy enemyComp = registry.get<Enemy>(enemy);

		GVECTORF enemyPos = trans.objectTransform.row4;

		//If enemy has been squished, skips updating the velocity (its velocity should now be matchiing the rock's)
		if (enemyComp.isSquished)
			return;

		//If no path, enemy stays put
		if (pathComp.path.empty())
		{
			vel.velocity = { 0, 0, 0, 0 };
			return;
		}
		else
		{
			//Gets direction from the enemy's position to the current destination
			GVECTORF pathDir;
			pathDir.x = pathComp.currentDest.x - enemyPos.x;
			pathDir.z = pathComp.currentDest.z - enemyPos.z;
			pathDir.y = pathDir.w = 0;

			//Gets distance to destination
			float magnitude = std::sqrt(pathDir.x * pathDir.x + pathDir.z * pathDir.z);

			//If the distance is greater than the configured arrival threshold, sets enemy's velocity in that direction
			if (magnitude > pathComp.arrivalThreshold)
			{
				pathDir.x /= magnitude;
				pathDir.z /= magnitude;

				vel.velocity.x = pathDir.x * vel.speed;
				vel.velocity.z = pathDir.z * vel.speed;
			}//otherwise, we have arrived
			else if (!pathComp.path.empty())
			{
				//removes first node in the path vector
				pathComp.path.erase(pathComp.path.begin());

				//If there are more nodes on the list, sets the current destination to the next node
				if (!pathComp.path.empty())
					pathComp.currentDest = pathComp.path[0]->position;
			}
		}

	}

	//Updates the isWalkable bool of a node after destroying a dirt tile
	void UpdateNodeWalkable(entt::registry& registry, Coordinates coords)
	{

		NodeVector* vec = GetNodeVector(registry);

		vec->pathNodes[coords.row][coords.column]->isWalkable = true;

	}

	void ClearNodeVector(entt::registry& registry)
	{
		auto& nodeVecView = registry.view<GAME::NodeVector>();
		for (auto nodeVec : nodeVecView)
		{
			GAME::NodeVector& vec = registry.get<GAME::NodeVector>(nodeVec);

			for (auto& nodeVector : vec.pathNodes)
			{
				for (auto& node : nodeVector)
					delete node;

				nodeVector.clear();
			}
			vec.pathNodes.clear();
		}
	}
}