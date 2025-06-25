
#ifndef GAME_COMPONENTS_H_
#define GAME_COMPONENTS_H_
#include "../../gateware-main/Gateware.h"

namespace GAME
{
	///*** Tags ***///
	struct Bullet {};
	struct Collidable {};
	struct Tile { int points; };
	struct Obstacle {};
	struct ToDestroy {};
	struct GameOver {};
	struct GameManager {};
	struct FollowPlayer{};
	struct HoseEnd {};
	struct HoseAttached {};
	struct Cheese {}; // Add this tag for Cheese entities
	struct LevelCounter {};
	struct TitleScene {};

	///*** Components ***///
	struct Player {float attackCooldown; float speed; };
	struct Enemy { int enemyType = 0; int killPoints = 0; bool isColliding; bool isSquished = false; bool isGhosting = false;};
	struct Transform { GW::MATH::GMATRIXF	objectTransform;};
	struct Firing { float cooldown;};
	struct Score { int value = 0; }; // Add this to track score
	struct HighScore { int maxHighScores = 10; };
	struct Invul { float cooldown; };
	struct Velocity { GW::MATH::GVECTORF velocity = { 0,0,0,0}; float speed; };
	struct Health { int hp;};
	struct TransformedCollider {
		GW::MATH::GOBBF collider;
		GW::MATH::GMATRIXF worldTransform; 
	};
	struct Ghost { bool hasGhostModel = false; };

	
	//entity LifeTime used for despawning after a set time
	struct Lifetime
	{
		float timeLeft; //this will be in seconds
	};

	//Inflation/Deflation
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
	struct Inflation
	{
		int inflationLevel = 0;
		int maxInflation = 0;
		int deflationCooldown = 0;
	};

	//Pathfinding
	struct Coordinates
	{
		int column = 0;
		int row =0;
	};
	struct PathNode
	{
		float column = 0, row = 0;
		std::vector<PathNode*> neighbors;
		bool isWalkable = false;
		bool hasRock = false;
		GW::MATH::GVECTORF position = { 0,0,0,1.0 };
	};

	struct DropRock 
	{
		PathNode* tileBelow = nullptr; 
		float fallSpeed = 8.0f; 
		bool inDirtTile = true; 
		bool hitBottom = false; 
		std::vector<entt::entity> squishedEnemies;
		float pointMult = 0;
	};
	struct Wiggle 
	{
		float currWiggleTimer = 0;
		float currentOffset = 0.0f;
		float maxOffset = 3.0f;
		float wiggleSpeed = 45.0f;
		float wiggleDir = 1.0f;
		Transform origRotation = {};
	};

	struct Falling {};
	
	struct Path 
	{ 
		std::vector<PathNode*> path; 
		GW::MATH::GVECTORF currentDest; 
		float arrivalThreshold; 
	};
	struct PathfindingCooldown { float currentCooldown; float maxCooldown; };
	struct NodeVector
	{
		std::vector <std::vector<PathNode*>> pathNodes;
		float tileSpacing;
	};
	struct Patrol 
	{ 
		PathNode* patrolDestination = nullptr; 
		enum Direction { Up = 1, Down = -1, Left = -2, Right = 2 };
		Direction patrolDirection; 
		float currentCooldown=0; 
	};

	struct StateCheck 
	{
		bool showLoseScreen = false;
		bool showWinScreen = false;
		bool isPaused = false;
	};

	//Levels
	struct Level
	{
		int currentLevel;
		bool isWon = false;
		std::set<int> cheeseSpawnedThresholds;
		int startingScore = 0;
	};
	//***Deprecated***
	struct Shatters
	{
		int initialShatterCount;
		int shatterAmount;
		float shatterScale;
	};

	//testing declaration
	void SetupGameLevels(entt::registry& registry, int currentlevel, float tileSpacing);
}// namespace GAME
#endif // !GAME_COMPONENTS_H_