#include "GameComponents.h"
#include "GameManager.h"
#include "../CCL.h"
#include "../DRAW/DrawComponents.h"
#include "../UTIL/Utilities.h"
#include <cmath>

namespace GAME
{
	using namespace GW::MATH;

	namespace
	{
		int enemiesKilled = 0;
		bool cheeseSpawned = false;
	}

	void Update_GameManager(entt::registry& registry, entt::entity entity)
	{
		auto& deltaTime = registry.ctx().get<UTIL::DeltaTime>().dtSec;
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

		//Check game state
		auto checkPlayerView = registry.view<Player>();

		for (auto player : checkPlayerView)
		{
			Health playerHealth = registry.get<Health>(player);
			if (playerHealth.hp <= 0)
			{
				std::cout << "You Lose. Game over, dork";
				registry.emplace_or_replace<GameOver>(entity);
			}
		}

		auto checkEnemyView = registry.view<Enemy>();
		if (checkEnemyView.size() == 0)
		{
			std::cout << "Game Over. You win this time.";
			registry.emplace_or_replace<GameOver>(entity);
		}

		////Handle enemy shattering
		auto shatterView = registry.view<Enemy, Health>();

		for (auto ent : shatterView)
		{
			Health entHealth = registry.get<Health>(ent);

			if (entHealth.hp <= 0)
			{
				if (auto entShat = registry.try_get<Shatters>(ent))
				{
					Transform parentTrans = registry.get<Transform>(ent);
					GMatrix::ScaleLocalF(parentTrans.objectTransform, GVECTORF{ 0.7,0.7,0.7,1 }, parentTrans.objectTransform);
					entShat->initialShatterCount--;

					for (int i = 0; i < entShat->shatterAmount; i++)
					{
						auto newEnemy = registry.create();
						registry.emplace<GAME::Enemy>(newEnemy);
						GAME::InitializeGameEntity(registry, newEnemy, "Enemy1", parentTrans);
						InitializeEnemy(registry, newEnemy);

						if (entShat->initialShatterCount > 0)
						{
							registry.emplace<Shatters>(newEnemy, *entShat);
						}
					}
				}
				registry.emplace_or_replace<ToDestroy>(ent);
			}
		}

		//UpdateEnemyAI(registry);  // This ensures enemies chase the player

		// After incrementing enemiesKilled, call:
		//SpawnCheeseIfReady(registry, enemiesKilled, cheeseSpawned);

		//Update moving non-player entitites
		auto velocityEntityView = registry.view<GAME::Transform, GAME::Velocity>();

		for (auto velocityEntity : velocityEntityView)
		{
			if (auto infl = registry.try_get<Inflation>(velocityEntity))
			{
				if (infl->inflationLevel > 0)
					continue;
			}

			Transform& trans = velocityEntityView.get<GAME::Transform>(velocityEntity);
			Velocity& vel = velocityEntityView.get<GAME::Velocity>(velocityEntity);

			trans.objectTransform.row4.x += vel.velocity.x * deltaTime;
			trans.objectTransform.row4.z += vel.velocity.z * deltaTime;
		}

		//Update player entity
		auto playerView = registry.view<GAME::Player>();
		for (auto playerEntity : playerView)
		{
			registry.patch<GAME::Player>(playerEntity);
		}

		//Update inflated enemies
		auto inflatedView = registry.view<GAME::Deflate>();
		for (auto infEnemy : inflatedView)
		{
			Deflate& def = registry.get<Deflate>(infEnemy);
			Inflation& inf = registry.get<Inflation>(infEnemy);

			def.cooldown -= deltaTime;

			if (def.cooldown <= 0.0f)
			{
				inf.inflationLevel -= 1;
				ChangeEnemyInflationModel(registry, infEnemy);
			}
		}

		//Update transform entities
		auto transformMeshView = registry.view<GAME::Transform, DRAW::MeshCollection>();

		for (auto viewEntity : transformMeshView)
		{
			Transform trans = transformMeshView.get<GAME::Transform>(viewEntity);
			DRAW::MeshCollection collection = transformMeshView.get<DRAW::MeshCollection>(viewEntity);

			for (auto meshEntity : collection.entityList)
			{
				DRAW::GPUInstance& gpuInstance = registry.get<DRAW::GPUInstance>(meshEntity);
				gpuInstance.transform = trans.objectTransform;
			}
		}

		//Update collisions

		auto collisionView = registry.view<Transform, DRAW::MeshCollection, Collidable>();

		std::unordered_map<entt::entity, TransformedCollider> transformedColliders;

		for (auto entity : collisionView) {
			auto& mesh = registry.get<DRAW::MeshCollection>(entity);
			auto& trans = registry.get<Transform>(entity).objectTransform;

			GVECTORF scaleVec;
			GMatrix::GetScaleF(trans, scaleVec);

			auto collider = mesh.collider;
			collider.extent.x *= scaleVec.x;
			collider.extent.y *= scaleVec.y;
			collider.extent.z *= scaleVec.z;

			GMatrix::VectorXMatrixF(trans, collider.center, collider.center);

			GQUATERNIONF q;
			GQuaternion::SetByMatrixF(trans, q);
			GQuaternion::MultiplyQuaternionF(collider.rotation, q, collider.rotation);

			transformedColliders[entity] = { collider, trans };
		}

		auto tiles = registry.view<Tile, Collidable>();
		auto enemies = registry.view<Enemy, Collidable>();
		auto players = registry.view<Player, Collidable>();
		auto obstacles = registry.view<Obstacle, Collidable>();
		auto cheeses = registry.view<Cheese, Collidable>();
		auto hoseEnds = registry.view<HoseEnd, Collidable>();

		//Enemy vs Tile
		for (auto enemy : enemies) {
			for (auto tile : tiles) {

				auto& colA = transformedColliders[enemy].collider;
				auto& colB = transformedColliders[tile].collider;

				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(colA, colB, result);

				if (result == GCollision::GCollisionCheck::COLLISION) {
					auto& transEnemy = registry.get<Transform>(enemy).objectTransform;
					auto& transObstacle = registry.get<Transform>(tile).objectTransform;
					auto& vel = registry.get<Velocity>(enemy).velocity;

					GOBBF fullObstacle;
					fullObstacle.extent = colB.extent;
					fullObstacle.center = colB.center;
					fullObstacle.rotation = colB.rotation;

					BounceEnemy(transEnemy.row4, vel, fullObstacle);
				}
			}
		}

		//Enemy vs Obstacle
		for (auto enemy : enemies) {
			for (auto obstacle : obstacles) {

				auto& colA = transformedColliders[enemy].collider;
				auto& colB = transformedColliders[obstacle].collider;

				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(colA, colB, result);

				if (result == GCollision::GCollisionCheck::COLLISION) {
					auto& transEnemy = registry.get<Transform>(enemy).objectTransform;
					auto& transObstacle = registry.get<Transform>(obstacle).objectTransform;
					auto& vel = registry.get<Velocity>(enemy).velocity;

					GOBBF fullObstacle;
					fullObstacle.extent = colB.extent;
					fullObstacle.center = colB.center;
					fullObstacle.rotation = colB.rotation;


					BounceEnemy(transEnemy.row4, vel, fullObstacle);
				}
			}
		}

		//Enemy vs Player
		for (auto enemy : enemies) {
			for (auto player : players) {
				auto& colA = transformedColliders[enemy].collider;
				auto& colB = transformedColliders[player].collider;

				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(colA, colB, result);

				if (result == GCollision::GCollisionCheck::COLLISION) {
					if (!registry.try_get<Invul>(player)) {
						auto& playerHealth = registry.get<Health>(player);
						playerHealth.hp--;

						GAME::Invul invul;
						invul.cooldown = (*config).at("Player").at("invulnPeriod").as<float>();
						registry.emplace<GAME::Invul>(player, invul);
					}
				}
			}
		}

		//Player vs Tile
		for (auto player : players) {
			for (auto tile : tiles) {
				auto& colA = transformedColliders[player].collider;
				auto& colB = transformedColliders[tile].collider;

				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(colA, colB, result);

				if (result == GCollision::GCollisionCheck::COLLISION) {
					registry.emplace_or_replace<ToDestroy>(tile);
				}
			}
		}

		//Player vs Cheese
		for (auto player : players) {
			for (auto cheese : cheeses) {
				auto& colA = transformedColliders[player].collider;
				auto& colB = transformedColliders[cheese].collider;

				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(colA, colB, result);

				if (result == GCollision::GCollisionCheck::COLLISION) {
					if (auto* playerScore = registry.try_get<Score>(player)) {
						if (auto* cheeseScore = registry.try_get<Score>(cheese)) {
							playerScore->value += cheeseScore->value;
						}
					}
					registry.emplace_or_replace<ToDestroy>(cheese);
					std::cout << "Cheese collected!" << std::endl;
				}
			}
		}

		//HoseEnd vs Enemy
		for (auto hose : hoseEnds) {
			for (auto enemy : enemies) {
				auto& colA = transformedColliders[hose].collider;
				auto& colB = transformedColliders[enemy].collider;

				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(colA, colB, result);

				if (result == GCollision::GCollisionCheck::COLLISION) {
					CollisionCheck_HoseEndvsEnemy(registry, hose, enemy);
				}
			}
		}

		//Destroy objects with ToDestroy tag
		auto destroyView = registry.view<ToDestroy>();
		for (auto ent : destroyView)
			registry.destroy(ent);

	}

	void BounceEnemy(GVECTORF enemyPos, GVECTORF& enemyVel, GOBBF& obstacleBox)
	{
		//Get closest point on wall to enemy
		GVECTORF normal;
		GCollision::ClosestPointToOBBF(obstacleBox, enemyPos, normal);

		//Get vector from wall to enemy
		GVector::SubtractVectorF(enemyPos, normal, normal);
		normal.y, normal.w = 0;
		GVector::NormalizeF(normal, normal);

		//Get dot product of the enemy velocity and the normal vector
		float dotProd;
		GVector::DotF(enemyVel, normal, dotProd);

		//Scale vector and subtract from current velocity.
		dotProd *= 2.0f;
		GVector::ScaleF(normal, dotProd, normal);
		GVector::SubtractVectorF(enemyVel, normal, enemyVel);

	}

	void UpdateEnemyAI(entt::registry& registry)
	{
		auto playerView = registry.view<GAME::Player, GAME::Transform>();
		auto enemyView = registry.view<GAME::Enemy, GAME::Transform, GAME::Velocity>();

		if (playerView.begin() == playerView.end())
			return; // No player found

		auto playerEntity = *playerView.begin();
		const auto& playerTransform = registry.get<GAME::Transform>(playerEntity);

		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;
		float enemySpeed = config->at("Enemy1").at("speed").as<float>();

		for (auto enemy : enemyView)
		{
			auto& enemyTransform = registry.get<GAME::Transform>(enemy);
			auto& enemyVelocity = registry.get<GAME::Velocity>(enemy);

			// Calculate direction to player
			GW::MATH::GVECTORF toPlayer;
			GW::MATH::GVector::SubtractVectorF(playerTransform.objectTransform.row4, enemyTransform.objectTransform.row4, toPlayer);
			toPlayer.y = 0.0f; toPlayer.w = 0.0f;

			// Normalize direction
			GW::MATH::GVECTORF normalized;
			GW::MATH::GVector::NormalizeF(toPlayer, normalized);

			// Apply velocity to chase player
			enemyVelocity.velocity = {
				normalized.x * enemySpeed,
				0.0f,
				normalized.z * enemySpeed,
				0.0f
			};
		}
	}

	void CollisionCheck_HoseEndvsEnemy(entt::registry& registry, entt::entity a, entt::entity b)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

		//If enemy collides with HoseEnd
		if (registry.all_of<Enemy>(a) && registry.all_of<HoseEnd>(b) && !registry.all_of<HoseAttached>(a))
		{
			//Gets player
			auto playerView = registry.view<Player, HoseWeapon, HoseExtRet>();
			for (auto player : playerView)
			{
				//Gets player hose weapon
				auto& hose = registry.get<HoseWeapon>(player);

				//If hose is already attached to an enemy, exit function
				if (hose.attachedEnemy != entt::null)
					return;

				//Start attack cooldown if not already in progress
				if (!registry.all_of<Firing>(player))
				{
					Player playerComp = registry.get<Player>(player);

					Firing newFiringState;
					newFiringState.cooldown = playerComp.attackCooldown;
					registry.emplace<Firing>(player, newFiringState);
				}

				//Get enemy's Inflation component and add +1 level
				auto& inf = registry.get<Inflation>(a);
				inf.inflationLevel += 1;

				//If inflation level is greater than max, destroy enemy. Otherwise attach hose and change enemy model.
				if (inf.inflationLevel > inf.maxInflation)
					KillEnemy(registry, a);

				else
				{
					//if hose is currently extending/retracting, stop
					if (registry.all_of<HoseExtRet>(player))
						registry.remove<HoseExtRet>(player);

					//Set attachedEnemy variable to entity "a" and add HoseAttached component to them
					hose.attachedEnemy = a;
					registry.emplace_or_replace<HoseAttached>(a);

					ChangeEnemyInflationModel(registry, a);
				}

			}
		}//Same as above
		if (registry.all_of<HoseEnd>(a) && registry.all_of<Enemy>(b) && !registry.all_of<HoseAttached>(b))
		{

			auto playerView = registry.view<Player, HoseWeapon, HoseExtRet>();
			for (auto player : playerView)
			{
				auto& hose = registry.get<HoseWeapon>(player);

				if (hose.attachedEnemy != entt::null)
					return;

				if (!registry.all_of<Firing>(player))
				{
					Player playerComp = registry.get<Player>(player);

					Firing newFiringState;
					newFiringState.cooldown = playerComp.attackCooldown;
					registry.emplace<Firing>(player, newFiringState);
				}

				auto& inf = registry.get<Inflation>(b);
				inf.inflationLevel += 1;

				if (inf.inflationLevel > inf.maxInflation)
					KillEnemy(registry, b);

				else
				{
					if (registry.all_of<HoseExtRet>(player))
						registry.remove<HoseExtRet>(player);

					hose.attachedEnemy = b;
					registry.emplace_or_replace<HoseAttached>(b);

					ChangeEnemyInflationModel(registry, b);
				}

			}
		}
	}

	void AddScoreAndPrint(entt::registry& registry, int points)
	{
		auto playerView = registry.view<Score>();
		for (auto player : playerView)
		{
			Player& playerComp = registry.get<Player>(player);
			playerComp.score += points;

			std::cout << "Score: " << playerComp.score << std::endl;
		}

	}

	void KillEnemy(entt::registry& registry, entt::entity& enemy)
	{
		enemiesKilled++;

		registry.emplace_or_replace<ToDestroy>(enemy);

		Enemy enemyComp = registry.get<Enemy>(enemy);

		AddScoreAndPrint(registry, enemyComp.killPoints);
	}


	//Destroys enemy and replaces with another with updated model (used for inflation and deflation)
	void ChangeEnemyInflationModel(entt::registry& registry, entt::entity entity)
	{
		//Gets Inflation component
		Inflation& origInfl = registry.get<Inflation>(entity);

		//Get's enemy's transform and Enemy component
		Transform& trans = registry.get<Transform>(entity);
		Enemy enemy = registry.get<Enemy>(entity);

		std::string name = "";

		//Concatenate's correct ini entry using enemy type and inflation level
		if (origInfl.inflationLevel > 0)
			name = "Enemy" + std::to_string(enemy.enemyType) + "_" + std::to_string(origInfl.inflationLevel);
		else
			name = "Enemy" + std::to_string(enemy.enemyType);

		//Creates new enemy, initializes with original enemy's transform, enemy type and inflation level. 
		auto newEnemy = registry.create();
		registry.emplace<GAME::Enemy>(newEnemy, enemy);
		InitializeGameEntity(registry, newEnemy, name, trans);
		InitializeEnemy(registry, newEnemy);
		Inflation& newInfl = registry.get<Inflation>(newEnemy);
		newInfl.inflationLevel = origInfl.inflationLevel;

		//If hose was attached to original enemy, attaches to new enemy
		if (registry.all_of<HoseAttached>(entity))
		{
			registry.emplace<HoseAttached>(newEnemy);

			auto hoseView = registry.view<HoseWeapon>();
			for (auto player : hoseView)
			{
				//Sets hose's attachedEnemy to new enemy
				HoseWeapon& hose = registry.get<HoseWeapon>(player);
				hose.attachedEnemy = newEnemy;
			}
		}

		//If enemy's inflation is greater than 0 starts Deflation cooldown
		if (newInfl.inflationLevel > 0)
		{
			Deflate def;
			def.cooldown = newInfl.deflationCooldown;
			registry.emplace_or_replace<Deflate>(newEnemy, def);
		}

		//Destroys original enemy
		registry.emplace_or_replace<ToDestroy>(entity);
	}

	void InitializeGameEntity(entt::registry& registry, entt::entity& entity, std::string entityName)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;
		DRAW::ModelManager manager = registry.ctx().get<DRAW::ModelManager>();

		std::string entityModel = (*config).at(entityName).at("model").as<std::string>();
		DRAW::MeshCollection entityCollection = manager.modelData[entityModel];

		DRAW::MeshCollection newCollection;
		newCollection.collider = entityCollection.collider;

		for (int i = 0; i < entityCollection.entityList.size(); i++)
		{
			entt::entity entityMesh = registry.create();

			DRAW::GPUInstance entityGPUInst = registry.get<DRAW::GPUInstance>(entityCollection.entityList[i]);
			DRAW::GeometryData entityGeoData = registry.get<DRAW::GeometryData>(entityCollection.entityList[i]);


			registry.emplace<DRAW::GPUInstance>(entityMesh, entityGPUInst);
			registry.emplace<DRAW::GeometryData>(entityMesh, entityGeoData);

			if (i == 0)
			{
				GAME::Transform entityTransform;
				entityTransform.objectTransform = entityGPUInst.transform;
				registry.emplace<GAME::Transform>(entity, entityTransform);
			}

			newCollection.entityList.push_back(entityMesh);
		}

		registry.emplace<DRAW::MeshCollection>(entity, newCollection);
		registry.emplace<GAME::Collidable>(entity);
	}

	void InitializeGameEntity(entt::registry& registry, entt::entity& entity, std::string entityName, GAME::Transform playerPos)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;
		DRAW::ModelManager manager = registry.ctx().get<DRAW::ModelManager>();

		std::string entityModel = (*config).at(entityName).at("model").as<std::string>();
		DRAW::MeshCollection entityCollection = manager.modelData[entityModel];

		DRAW::MeshCollection newCollection;
		newCollection.collider = entityCollection.collider;

		for (int i = 0; i < entityCollection.entityList.size(); i++)
		{
			entt::entity entityMesh = registry.create();

			DRAW::GPUInstance entityGPUInst = registry.get<DRAW::GPUInstance>(entityCollection.entityList[i]);
			DRAW::GeometryData entityGeoData = registry.get<DRAW::GeometryData>(entityCollection.entityList[i]);

			entityGPUInst.transform = playerPos.objectTransform;

			registry.emplace<DRAW::GPUInstance>(entityMesh, entityGPUInst);
			registry.emplace<DRAW::GeometryData>(entityMesh, entityGeoData);

			if (i == 0)
			{
				GAME::Transform entityTransform;
				entityTransform.objectTransform = playerPos.objectTransform;
				registry.emplace<GAME::Transform>(entity, entityTransform);
			}

			newCollection.entityList.push_back(entityMesh);
		}

		registry.emplace<DRAW::MeshCollection>(entity, newCollection);
		registry.emplace<GAME::Collidable>(entity);
	}

	void InitializeEnemy(entt::registry& registry, entt::entity& enemy)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

		//Velocity
		GAME::Velocity enemyVelocity;
		float enemySpeed = (*config).at("Enemy1").at("speed").as<float>();
		GW::MATH::GVECTORF direction = UTIL::GetRandomVelocityVector();
		enemyVelocity = { direction.x * enemySpeed, direction.y * enemySpeed, direction.z * enemySpeed, 1 };
		registry.emplace<GAME::Velocity>(enemy, enemyVelocity);

		//Health
		GAME::Health enemyHealth;
		enemyHealth.hp = (*config).at("Enemy1").at("hitpoints").as<int>();
		registry.emplace<GAME::Health>(enemy, enemyHealth);

		//Inflation
		GAME::Inflation infl;
		infl.deflationCooldown = (*config).at("EnemyInflation").at("deflateCooldown").as<int>();
		infl.maxInflation = (*config).at("EnemyInflation").at("maxInflationLevel").as<int>();
		registry.emplace<GAME::Inflation>(enemy, infl);
	}

	void InitializeEntityVelocity(entt::registry& registry, entt::entity& entity, std::string entityName)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

		GAME::Velocity newVelocity;
		float speed = (*config).at(entityName).at("speed").as<float>();
		newVelocity.velocity = { 1 * speed, 0, 1 * speed };

		registry.emplace<GAME::Velocity>(entity, newVelocity);
	}

	std::vector<std::vector<entt::entity>> LoadLevelLayout(const std::string& filepath, entt::registry& registry)
	{
		//Opens level txt file from passed filepath
		std::fstream file(filepath);
		std::vector<std::vector<entt::entity>> layout;

		//Checks that file was successfully accessed
		if (!file.is_open())
		{
			std::cout << "Failed to open layout file: " << filepath << std::endl;
			return layout;
		}

		std::string line;

		//Reads file one line at a time
		while (std::getline(file, line))
		{
			//Creates new row vector
			std::vector<entt::entity> row;

			//Parses each character in the current line
			for (char entry : line)
			{
				//Creates a new entity and a pathNode component
				auto node = registry.create();
				PathNode pathNode;

				//If current char is X, square contains a dirt tile and is unwalkable
				if (entry == 'X')
					pathNode.isWalkable = false;

				//If current char is 0, square has no dirt tile and is walkable
				else if (entry == '0')
					pathNode.isWalkable = true;

				//Either way emplaces the updated PathNode component and pushes to the current row vector
				registry.emplace<PathNode>(node, pathNode);
				row.push_back(node);
			}

			//Pushes the completed row to the layout vector
			if (!row.empty())
				layout.push_back(row);
		}

		file.close();

		return layout;

	}

	void InitializeFromLayout(entt::registry& registry, const std::vector<std::vector<entt::entity>>& layout)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

		int rows = layout.size();
		int cols = layout[0].size();

		float spacing = 5.0f;

		float startX = -((cols - 1) / 2.0f) * spacing;
		float startY = ((rows - 2) / 2.0f) * spacing;

		float x = startX;
		float y = startY;

		for (int i = 0; i < rows; i++)
		{
			for (int j = 0; j < cols; j++)
			{
				PathNode node = registry.get<PathNode>(layout[i][j]);

				if (!node.isWalkable)
				{
					auto tile = registry.create();
					GAME::InitializeGameEntity(registry, tile, "Tile");
					registry.emplace<GAME::Tile>(tile);

					GAME::Health dirtGridHealth;
					dirtGridHealth.hp = (*config).at("Tile").at("hitpoints").as<int>();
					registry.emplace<GAME::Health>(tile, dirtGridHealth);

					GAME::Coordinates coords;
					coords.x = x;
					coords.y = y;
					GAME::Transform& trans = registry.get<GAME::Transform>(tile);
					trans.objectTransform.row4.x = coords.x;
					trans.objectTransform.row4.z = coords.y;
				}
				x += spacing;
			}
			y -= spacing;
			x = startX;
		}

		//Gets the NodeVector component from the GameManager and sets its nodeVector variable to the current layout vector
		auto managerView = registry.view<NodeVector>();
		for (auto& manager : managerView)
		{
			NodeVector& vec = registry.get<NodeVector>(manager);
			vec.pathNodes = layout;
		}
	}

	void SpawnCheeseIfReady(entt::registry& registry, int enemiesKilled, bool& cheeseSpawned)
	{
		if (!cheeseSpawned && enemiesKilled >= 1) {
			auto cheese = registry.create();
			GAME::InitializeGameEntity(registry, cheese, "Collectible");

			// Find player position
			auto playerView = registry.view<GAME::Player, GAME::Transform>();
			GW::MATH::GVECTORF playerPos = { 0.f, 0.f, 0.f, 1.f };
			auto playerIt = playerView.begin();
			if (playerIt != playerView.end()) {
				auto playerEntity = *playerIt;
				const auto& playerTransform = registry.get<GAME::Transform>(playerEntity);
				playerPos = playerTransform.objectTransform.row4;
			}

			// Place cheese near player
			if (auto* t = registry.try_get<GAME::Transform>(cheese)) {
				t->objectTransform.row4.x = playerPos.x + 2.0f;
				t->objectTransform.row4.y = playerPos.y;
				t->objectTransform.row4.z = playerPos.z;
			}

			registry.emplace<GAME::Cheese>(cheese);
			registry.emplace<GAME::Score>(cheese, GAME::Score{ 300 }); // 300 points!
			cheeseSpawned = true;
		}
	}

	CONNECT_COMPONENT_LOGIC() {

		registry.on_update<GAME::GameManager>().connect<Update_GameManager>();

	}
}

// Check Collisions ** Deprecated **
		//for (auto a = collisionView.begin(); a != collisionView.end(); a++)
		//{

		//	using namespace GW::MATH;

		//	auto colliderA = registry.get<DRAW::MeshCollection>(*a).collider;
		//	auto& transA = registry.get<Transform>(*a).objectTransform;

		//	GVECTORF scaleVecA;
		//	GMatrix::GetScaleF(transA, scaleVecA);
		//	colliderA.extent.x *= scaleVecA.x;
		//	colliderA.extent.y *= scaleVecA.y;
		//	colliderA.extent.z *= scaleVecA.z;

		//	GMatrix::VectorXMatrixF(transA, colliderA.center, colliderA.center);

		//	GQUATERNIONF qA;
		//	GQuaternion::SetByMatrixF(transA, qA);
		//	GQuaternion::MultiplyQuaternionF(colliderA.rotation, qA, colliderA.rotation);



		//	auto b = a;
		//	for (b++; b != collisionView.end(); b++)
		//	{
		//		auto colliderB = registry.get<DRAW::MeshCollection>(*b).collider;
		//		auto& transB = registry.get<Transform>(*b).objectTransform;

		//		GVECTORF scaleVecB;
		//		GMatrix::GetScaleF(transB, scaleVecB);
		//		colliderB.extent.x *= scaleVecB.x;
		//		colliderB.extent.y *= scaleVecB.y;
		//		colliderB.extent.z *= scaleVecB.z;

		//		GMatrix::VectorXMatrixF(transB, colliderB.center, colliderB.center);

		//		GQUATERNIONF qB;
		//		GQuaternion::SetByMatrixF(transB, qB);
		//		GQuaternion::MultiplyQuaternionF(colliderB.rotation, qB, colliderB.rotation);

		//		GCollision::GCollisionCheck result;
		//		GCollision::TestOBBToOBBF(colliderA, colliderB, result);

		//		if (result == GCollision::GCollisionCheck::COLLISION)
		//		{
		//			//collision has occurred

		//			//Bullet vs Wall
		//			if (registry.all_of<Bullet>(*a) && registry.all_of<Obstacle>(*b))
		//			{
		//				registry.emplace_or_replace<ToDestroy>(*a);
		//			}
		//			if (registry.all_of<Obstacle>(*a) && registry.all_of<Bullet>(*b))
		//			{
		//				registry.emplace_or_replace<ToDestroy>(*b);
		//			}

		//			//Enemy vs wall
		//			if (registry.all_of<Enemy>(*a) && registry.all_of<Obstacle>(*b))
		//			{
		//				Velocity& currVel = registry.get<Velocity>(*a);
		//				BounceEnemy(transA.row4, currVel.velocity, colliderB);

		//			}
		//			if (registry.all_of<Obstacle>(*a) && registry.all_of<Enemy>(*b))
		//			{
		//				Velocity& currVel = registry.get<Velocity>(*b);
		//				BounceEnemy(transB.row4, currVel.velocity, colliderA);
		//			}

		//			//Bullet vs Tile
		//			if (registry.all_of<Bullet>(*a) && registry.all_of<Tile>(*b))
		//			{
		//				registry.emplace_or_replace<ToDestroy>(*a);
		//				Health& tileHealth = registry.get<Health>(*b);
		//				tileHealth.hp--;
		//				if (tileHealth.hp <= 0)
		//				{
		//					registry.emplace_or_replace<ToDestroy>(*b);
		//				}
		//			}
		//			if (registry.all_of<Tile>(*a) && registry.all_of<Bullet>(*b))
		//			{
		//				registry.emplace_or_replace<ToDestroy>(*b);
		//				Health& tileHealth = registry.get<Health>(*a);
		//				tileHealth.hp--;
		//				if (tileHealth.hp <= 0)
		//				{
		//					registry.emplace_or_replace<ToDestroy>(*a);
		//				}
		//			}

		//			CollisionCheck_HoseEndvsEnemy(registry, *a, *b);


		//			//Enemy vs Player
		//			if (registry.all_of<Player>(*a) && registry.all_of<Enemy>(*b))
		//			{
		//				if (!registry.try_get<Invul>(*a))
		//				{
		//					Health& playerHealth = registry.get<Health>(*a);
		//					playerHealth.hp--;

		//					GAME::Invul playerInvul;
		//					playerInvul.cooldown = (*config).at("Player").at("invulnPeriod").as<float>();
		//					registry.emplace<GAME::Invul>((*a), playerInvul);

		//				}
		//			}
		//			if (registry.all_of<Enemy>(*a) && registry.all_of<Player>(*b))
		//			{
		//				if (!registry.try_get<Invul>(*b))
		//				{
		//					Health& playerHealth = registry.get<Health>(*b);
		//					playerHealth.hp--;

		//					GAME::Invul playerInvul;
		//					playerInvul.cooldown = (*config).at("Player").at("invulnPeriod").as<float>();
		//					registry.emplace<GAME::Invul>((*b), playerInvul);
		//				}
		//			}

		//			//Cheese vs Player
		//			if (registry.all_of<Player>(*a) && registry.all_of<Cheese>(*b))
		//			{
		//				// Add to player's score, if both have Score components
		//				if (auto* playerScore = registry.try_get<Score>(*a)) {
		//					if (auto* cheeseScore = registry.try_get<Score>(*b)) {
		//						playerScore->value += cheeseScore->value;
		//					}
		//				}
		//				registry.emplace_or_replace<ToDestroy>(*b);
		//				std::cout << "Cheese collected!" << std::endl;

		//			}
		//			if (registry.all_of<Cheese>(*a) && registry.all_of<Player>(*b))
		//			{
		//				if (auto* playerScore = registry.try_get<Score>(*b)) {
		//					if (auto* cheeseScore = registry.try_get<Score>(*a)) {
		//						playerScore->value += cheeseScore->value;
		//					}
		//				}
		//				registry.emplace_or_replace<ToDestroy>(*a);
		//				std::cout << "Cheese collected!" << std::endl;
		//			}
		//		}
		//	}

		//}