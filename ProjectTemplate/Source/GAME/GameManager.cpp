#include "GameComponents.h"
#include "GameManager.h"
#include "../CCL.h"
#include "../DRAW/DrawComponents.h"
#include "../UTIL/Utilities.h"
#include <cmath>
#include <mmsystem.h>
#include <windows.h>
#include <vector>
#include <cstdlib>
#include "../GAME/GameStates.h"

#pragma comment(lib, "winmm.lib")

namespace GAME
{
	using namespace GW::MATH;
	
	
	//Sound Effects
	void InitDigSounds() {
		mciSendString(L"open \"../Audio/Dig1.wav\" type waveaudio alias dig1", NULL, 0, NULL);
		mciSendString(L"open \"../Audio/Dig2.wav\" type waveaudio alias dig2", NULL, 0, NULL);
		mciSendString(L"open \"../Audio/Dig3.wav\" type waveaudio alias dig3", NULL, 0, NULL);
	}

	void CleanupDigSounds() {
		mciSendString(L"close dig1", NULL, 0, NULL);
		mciSendString(L"close dig2", NULL, 0, NULL);
		mciSendString(L"close dig3", NULL, 0, NULL);
	}

	void PlayDigSound() {
		int idx = rand() % 3;
		std::wstring cmd = L"play dig" + std::to_wstring(idx + 1) + L" from 0";
		mciSendString(cmd.c_str(), NULL, 0, NULL);
	}


	namespace
	{
		int enemiesKilled = 0;
		bool cheeseSpawned = false;
	}

	void Update_GameManager(entt::registry& registry, entt::entity entity)
	{
		if (GameStates::currentState != GameState::PLAYING)
			return;

		auto& deltaTime = registry.ctx().get<UTIL::DeltaTime>().dtSec;
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;
		bool digSoundPlayed = false;

		//Check game state
		auto checkPlayerView = registry.view<Player>();

		for (auto player : checkPlayerView)
		{
			Health playerHealth = registry.get<Health>(player);
			if (playerHealth.hp <= 0)
			{
				std::cout << "You Lose. Game over, dork";
				registry.emplace_or_replace<GameOver>(entity);
				auto stateView = registry.view<GAME::StateCheck>();
				if (!stateView.empty()) {
					auto stateEntity = *stateView.begin();
					registry.get<GAME::StateCheck>(stateEntity).showLoseScreen = true;
				}
			}
		}

		auto checkEnemyView = registry.view<Enemy>();
		if (checkEnemyView.size() == 0)
		{
			
			auto levelView = registry.view<Level>();
			GAME::Level& level = levelView.get<GAME::Level>(*levelView.begin());
			if (level.currentLevel < 3) 
			{
				for (auto e : registry.view<GAME::Tile>()) registry.destroy(e);
				for (auto e : registry.view<GAME::Enemy>()) registry.destroy(e);
				for (auto e : registry.view<GAME::Player>()) registry.destroy(e);

				GAME::ClearNodeVector(registry);

				level.currentLevel++;
				level.cheeseSpawnedThresholds.clear();
				GAME::SetupGameLevels(registry, level.currentLevel, 5.0f);
			}
			else if (level.currentLevel = 3)
			{
				std::cout << "Game Over. You win this time.";
				registry.emplace_or_replace<GameOver>(entity);
				auto stateView = registry.view<GAME::StateCheck>();
				if (!stateView.empty()) {
					auto stateEntity = *stateView.begin();
					registry.get<GAME::StateCheck>(stateEntity).showLoseScreen = true;
				}
				if (checkEnemyView.size() == 0) 
				{
					auto levelView = registry.view<GAME::Level>();
					if (!levelView.empty()) {
						auto levelEntity = *levelView.begin();
						auto& level = levelView.get<GAME::Level>(levelEntity);
						level.isWon = true;
					}
				}
			}
		}

		auto& input = registry.ctx().get<UTIL::Input>();
		float P_KeyState = 0;
		input.immediateInput.GetState(G_KEY_P, P_KeyState);
		if (P_KeyState == 1) {
			std::cout << "Pause triggered by 'P' key\n";
			registry.emplace_or_replace<GameOver>(entity);

			auto stateView = registry.view<GAME::StateCheck>();
			if (!stateView.empty()) {
				auto stateEntity = *stateView.begin();
				registry.get<GAME::StateCheck>(stateEntity).isPaused = true;
			}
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

		// After incrementing enemiesKilled, call:
		SpawnCheeseIfReady(registry);

		auto enemyView = registry.view<Enemy>();
		for (auto enemy : enemyView)
		{
			if (registry.all_of<Ghost>(enemy))
			{
				Transform trans = registry.get<Transform>(enemy);
				PathNode* enemyNode = CoordinatesToPathNode(registry, WorldPosToCoordinates(registry, trans.objectTransform.row4));
				Enemy enemyComp = registry.get<Enemy>(enemy);
				
				if (enemyNode->isWalkable && !GetPathToNode(registry, GetPlayerNode(registry), enemy).empty() && !enemyComp.isColliding)
				{
					registry.remove<Ghost>(enemy);
	
				}
					UpdateEnemyAI(registry, enemy);  // This ensures enemies chase the player
			}
			else
			{
			//Update Enemy Pathfinding
				Update_EnemyPaths(registry, deltaTime, enemy);

				//Update Enemy Velocity
				Update_EnemyVelocity(registry, enemy);
			}
		}
		UpdateEnemyFiring(registry);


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
		auto bullets = registry.view<Bullet, Collidable>();


		//Enemy vs Tile
		for (auto enemy : enemies) {
			for (auto tile : tiles) {

				auto& colA = transformedColliders[enemy].collider;
				auto& colB = transformedColliders[tile].collider;

				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(colA, colB, result);

				Enemy& enemyComp = registry.get<Enemy>(enemy);

				if (result == GCollision::GCollisionCheck::COLLISION) {
					auto& transEnemy = registry.get<Transform>(enemy).objectTransform;
					auto& transObstacle = registry.get<Transform>(tile).objectTransform;
					auto& vel = registry.get<Velocity>(enemy).velocity;

					GOBBF fullObstacle;
					fullObstacle.extent = colB.extent;
					fullObstacle.center = colB.center;
					fullObstacle.rotation = colB.rotation;

					enemyComp.isColliding = true;
						

					//BounceEnemy(transEnemy.row4, vel, fullObstacle);
				}
				else
					enemyComp.isColliding = false;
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
					
					//Collision occurred, do stuff here
					
					auto& transEnemy = registry.get<Transform>(enemy).objectTransform;
					auto& transObstacle = registry.get<Transform>(obstacle).objectTransform;
					auto& vel = registry.get<Velocity>(enemy).velocity;

					GOBBF fullObstacle;
					fullObstacle.extent = colB.extent;
					fullObstacle.center = colB.center;
					fullObstacle.rotation = colB.rotation;



					//BounceEnemy(transEnemy.row4, vel, fullObstacle);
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

					//Collision occurred, do stuff here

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

		for (auto bullet : bullets) {
			for (auto player : players) {
				auto& colA = transformedColliders[bullet].collider;
				auto& colB = transformedColliders[player].collider;

				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(colA, colB, result);

				if (result == GCollision::GCollisionCheck::COLLISION) {

					//  Damage the player if not invulnerable
					if (!registry.try_get<GAME::Invul>(player)) {
						auto& playerHealth = registry.get<GAME::Health>(player);
						playerHealth.hp--;

						GAME::Invul invul;
						invul.cooldown = config->at("Player").at("invulnPeriod").as<float>();
						registry.emplace<GAME::Invul>(player, invul);

						std::cout << "Bullet hit! Player HP: " << playerHealth.hp << std::endl;
					}

					//Clean up the bullet
					registry.emplace_or_replace<GAME::ToDestroy>(bullet);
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

					Tile tileComp = registry.get<Tile>(tile);
					AddScoreAndPrint(registry, tileComp.points);
					Coordinates tileCoords = registry.get<Coordinates>(tile);
					UpdateNodeWalkable(registry, tileCoords);
					if (!digSoundPlayed) {
						PlayDigSound(); // Call your MCI-based SFX here
						digSoundPlayed = true;
					}

				}
			}
		}


		// Bullet vs Tile
		for (auto bullet : bullets) {
			for (auto tile : tiles) {
				auto& colA = transformedColliders[bullet].collider;
				auto& colB = transformedColliders[tile].collider;

				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(colA, colB, result);

				if (result == GCollision::GCollisionCheck::COLLISION) {
					// Destroy the tile
					registry.emplace_or_replace<GAME::ToDestroy>(tile);

					//Destroy the bullet as well
					registry.emplace_or_replace<GAME::ToDestroy>(bullet);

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

					//Collision occurred, do stuff here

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

					//Collision occurred, do stuff here

					CollisionCheck_HoseEndvsEnemy(registry, hose, enemy);
				}
			}
		}

		//this should despawn everything that has a Lifetime component automatically when their lifetime hits 0
		UpdateLifetimeSystem(registry, deltaTime); 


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

	void UpdateEnemyFiring(entt::registry& registry)
	{
		auto view = registry.view<GAME::Enemy, GAME::Transform>();

		// Get the player entity
		auto playerView = registry.view<GAME::Player, GAME::Transform>();
		if (playerView.begin() == playerView.end()) return;
		auto player = *playerView.begin();

		for (auto enemy : view)
		{
			HandleEnemyFiring(registry, enemy, player);
		}
	}


		void UpdateEnemyAI(entt::registry& registry, entt::entity enemy)
		{
			auto playerView = registry.view<GAME::Player, GAME::Transform>();
			auto enemyView = registry.view<GAME::Enemy, GAME::Transform, GAME::Velocity>();
			auto& enemyComp = registry.get<GAME::Enemy>(enemy); // Get Enemy component

			if (playerView.begin() == playerView.end())
				return; // No player found

			auto playerEntity = *playerView.begin();
			const auto& playerTransform = registry.get<GAME::Transform>(playerEntity);

			std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;
			float enemySpeed = config->at("Enemy1").at("speed").as<float>();

			/*for (auto enemy : enemyView)
			{*/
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

				// **Call the new firing method**
				HandleEnemyFiring(registry, enemy, playerEntity);
				/*}*/
				
		}	

		void HandleEnemyFiring(entt::registry& registry, entt::entity enemy, entt::entity player)
		{
			auto& enemyComp = registry.get<GAME::Enemy>(enemy);
			if (enemyComp.enemyType != 1)
				return;

			auto& enemyTransform = registry.get<GAME::Transform>(enemy);
			auto& playerTransform = registry.get<GAME::Transform>(player);
			auto& deltaTime = registry.ctx().get<UTIL::DeltaTime>().dtSec;
			auto isInflated = registry.get<Inflation>(enemy);
				

			std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;
			float bulletSpeed = config->at("Enemy1").at("bulletSpeed").as<float>();
			float firingRange = config->at("Enemy1").at("firingRange").as<float>(); 
			float minFiringRange = config->at("Enemy1").at("minFiringRange").as<float>();

			// Direction to player
			float dx = playerTransform.objectTransform.row4.x - enemyTransform.objectTransform.row4.x;
			float dy = playerTransform.objectTransform.row4.y - enemyTransform.objectTransform.row4.y;
			float dz = playerTransform.objectTransform.row4.z - enemyTransform.objectTransform.row4.z;

			// Compute full 3D distance
			float distance = std::sqrt(dx * dx + dy * dy + dz * dz);

			// Only fire if within range
			if (distance > firingRange || distance < minFiringRange)
				return;

			// Normalize direction
			if (distance > 0.001f)
			{
				dx /= distance;
				dy /= distance;
				dz /= distance;
			}

			bool canFire = true;

			if (registry.try_get<GAME::Firing>(enemy))
			{
				Firing& firingState = registry.get<GAME::Firing>(enemy);
				firingState.cooldown -= deltaTime;

				

				if (firingState.cooldown > 0)
					canFire = false;
				else
					registry.remove<GAME::Firing>(enemy); // Cooldown reset
			}

			if (canFire && isInflated.inflationLevel < 1)
			{
				registry.emplace<GAME::Firing>(enemy, Firing{ 1.5f });

				entt::entity bullet = registry.create();
				InitializeGameEntity(registry, bullet, "Bullet", enemyTransform);
				registry.emplace<GAME::Bullet>(bullet);
				registry.emplace<GAME::Velocity>(bullet, GAME::Velocity{ {dx * bulletSpeed, dy * bulletSpeed, dz * bulletSpeed} });

				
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
			Score& playerComp = registry.get<Score>(player);
			playerComp.value += points;

			std::cout << "Score: " << playerComp.value << std::endl;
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
		Velocity enemyVelocity;
		enemyVelocity.enemySpeed = (*config).at("Enemy1").at("speed").as<float>();
		//GW::MATH::GVECTORF direction = UTIL::GetRandomVelocityVector();
		//enemyVelocity = { direction.x * enemySpeed, direction.y * enemySpeed, direction.z * enemySpeed, 1 };
		registry.emplace<Velocity>(enemy, enemyVelocity);

		//Health
		Health enemyHealth;
		enemyHealth.hp = (*config).at("Enemy1").at("hitpoints").as<int>();
		registry.emplace<Health>(enemy, enemyHealth);

		//Inflation
		Inflation infl;
		infl.deflationCooldown = (*config).at("CommonEnemyStats").at("deflateCooldown").as<float>();
		infl.maxInflation = (*config).at("CommonEnemyStats").at("maxInflationLevel").as<int>();
		registry.emplace<Inflation>(enemy, infl);

		//Pathfinding
		PathfindingCooldown pathCoolComp;
		pathCoolComp.maxCooldown = (*config).at("CommonEnemyStats").at("pathfindingCooldown").as<float>();
		Path pathComp;
		pathComp.arrivalThreshold = (*config).at("CommonEnemyStats").at("arrivalThreshold").as<float>();
		registry.emplace<PathfindingCooldown>(enemy, pathCoolComp);
		registry.emplace<Path>(enemy, pathComp);

	}

	void InitializeEntityVelocity(entt::registry& registry, entt::entity& entity, std::string entityName)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

		Velocity newVelocity;
		float speed = (*config).at(entityName).at("speed").as<float>();
		newVelocity.velocity = { 1 * speed, 0, 1 * speed };

		registry.emplace<GAME::Velocity>(entity, newVelocity);
	}

	std::vector<std::vector<PathNode*>> LoadLevelLayout(const std::string& filepath, entt::registry& registry)
	{
		//Opens level txt file from passed filepath
		std::fstream file(filepath);
		std::vector<std::vector<PathNode*>> layout;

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
			std::vector<PathNode*> row;

			//Parses each character in the current line
			for (char entry : line)
			{
				//Creates a new pathNode struct
				PathNode* pathNode = new PathNode;

				//If current char is X, square contains a dirt tile and is unwalkable
				if (entry == 'X')
					pathNode->isWalkable = false;

				//If current char is 0, square has no dirt tile and is walkable
				else if (entry == '0')
					pathNode->isWalkable = true;

				//Either way pushes to the PathNode the current row vector

				if(entry != ' ')
					row.push_back(pathNode);
			}

			//Pushes the completed row to the layout vector
			if (!row.empty())
				layout.push_back(row);
		}

		file.close();

		return layout;

	}

	//Initializes dirt tiles on screen according to layout read in from level txt file
	void InitializeFromLayout(entt::registry& registry, const std::vector<std::vector<PathNode*>>& layout, float spacing)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

		int rows = layout.size();
		int cols = layout[0].size();

		float startX = -((cols - 1) / 2.0f) * spacing;
		float startY = ((rows - 2) / 2.0f) * spacing;

		float x = startX;
		float y = startY;

		for (int i = 0; i < rows; i++)
		{
			for (int j = 0; j < cols; j++)
			{
				PathNode* node = layout[i][j];

				if (!node->isWalkable)
				{
					auto tile = registry.create();
					GAME::InitializeGameEntity(registry, tile, "Tile");
					Tile tileComp;
					tileComp.points = (*config).at("Tile").at("points").as<int>();
					registry.emplace<GAME::Tile>(tile, tileComp);

					GAME::Health dirtGridHealth;
					dirtGridHealth.hp = (*config).at("Tile").at("hitpoints").as<int>();
					registry.emplace<GAME::Health>(tile, dirtGridHealth);

					GAME::Coordinates coords;
					coords.column = j;
					coords.row = i;
					registry.emplace<Coordinates>(tile, coords);
					GAME::Transform& trans = registry.get<GAME::Transform>(tile);
					trans.objectTransform.row4.x = x;
					trans.objectTransform.row4.z = y;
				}
				x += spacing;
			}
			y -= spacing;
			x = startX;
		}

		//Gets the NodeVector component from the GameManager and sets its nodeVector variable to the current layout vector

		NodeVector* vec = GetNodeVector(registry);
		vec->pathNodes = layout;

	}

	void InitializeNodes(entt::registry& registry, std::vector<std::vector<PathNode*>>& layout, float spacing)
	{
		if (layout.empty())
			return;

		int rows = layout.size();
		int cols = layout[0].size();

		//Initializes grid coordinates and world position for each node
		for (int r = 0; r < rows; r++)
		{
			for (int c = 0; c < cols; c++)
			{
				PathNode* currNode = layout[r][c];

				currNode->column = c;
				currNode->row = r;
				currNode->position = CoordinatesToWorldPosition(registry, r, c);
			}
		}

		//Get node neighbors
		for (int r = 0; r < rows; r++)
		{
			for (int c = 0; c < cols; c++)
			{
				PathNode* currNode = layout[r][c];
				int neighborRow;
				int neighborCol;

				//Top Neighbor
				neighborRow = currNode->row - 1;
				neighborCol = currNode->column;
				if (ValidateNeighbor(neighborCol, neighborRow, cols, rows))
					currNode->neighbors.push_back(layout[neighborRow][neighborCol]);
				//
				//Right neighbor
				neighborRow = currNode->row;
				neighborCol = currNode->column +1;
				if (ValidateNeighbor(neighborCol, neighborRow, cols, rows))
					currNode->neighbors.push_back(layout[neighborRow][neighborCol]);

				//Bottom neighbor
				neighborRow = currNode->row +1;
				neighborCol = currNode->column;
				if (ValidateNeighbor(neighborCol, neighborRow, cols, rows))
					currNode->neighbors.push_back(layout[neighborRow][neighborCol]);

				//Left neighbor
				neighborRow = currNode->row;
				neighborCol = currNode->column - 1;
				if (ValidateNeighbor(neighborCol, neighborRow, cols, rows))
					currNode->neighbors.push_back(layout[neighborRow][neighborCol]);
			}
		}
	}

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

		//If enemy is currentlly inflated, skips pathfinding
		Inflation infl = registry.get<Inflation>(enemy);
		if (infl.inflationLevel > 0)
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
			Enemy enemyComp = registry.get<Enemy>(enemy);

			Patrol patrolComp;
			patrolComp.currentCooldown = (*config).at("CommonEnemyStats").at("patrolCooldown").as<float>();

			GetPatrolDirection(registry, enemyNode, patrolComp);
			GetPatrolDestination(registry, enemyNode, patrolComp);

			if (patrolComp.patrolDestination != nullptr) 
			{
				registry.emplace<Patrol>(enemy, patrolComp);
				auto patrolPath = GetPathToNode(registry, patrolComp.patrolDestination, enemy);
				pathComp.path = patrolPath;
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

						if(!patrolPath.empty())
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

			GVECTORF enemyPos = trans.objectTransform.row4;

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

					vel.velocity.x = pathDir.x * vel.enemySpeed;
					vel.velocity.z = pathDir.z * vel.enemySpeed;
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

	
	//Try to make it spawn based off number of points and spwan instead of number of kills.
	void SpawnCheeseIfReady(entt::registry& registry) {
		static const std::vector<int> thresholds = { 100, 300 };

		auto levelView = registry.view<GAME::Level>();
		if (levelView.empty()) return;
		auto levelEntity = *levelView.begin();
		auto& level = levelView.get<GAME::Level>(levelEntity);

		// Find player's score
		int playerScore = 0;
		auto playerView = registry.view<GAME::Player, GAME::Score>();
		for (auto player : playerView) {
			playerScore = registry.get<GAME::Score>(player).value;
			break;
		}

		for (int threshold : thresholds) {
			if (playerScore >= threshold && level.cheeseSpawnedThresholds.find(threshold) == level.cheeseSpawnedThresholds.end()) {
				// Spawn cheese near player
				auto cheese = registry.create();
				GAME::InitializeGameEntity(registry, cheese, "Collectible");

				GW::MATH::GVECTORF playerPos = { 0.f, 0.f, 0.f, 1.f };
				if (playerView.begin() != playerView.end()) {
					auto playerEntity = *playerView.begin();
					const auto& playerTransform = registry.get<GAME::Transform>(playerEntity);
					playerPos = playerTransform.objectTransform.row4;
				}

				if (auto* t = registry.try_get<GAME::Transform>(cheese)) {
					t->objectTransform.row4.x = playerPos.x + 2.0f;
					t->objectTransform.row4.y = playerPos.y;
					t->objectTransform.row4.z = playerPos.z;
				}

				registry.emplace<GAME::Cheese>(cheese);
				registry.emplace<GAME::Score>(cheese, GAME::Score{ 300 }); // Or whatever cheese is worth
				registry.emplace<GAME::Lifetime>(cheese, GAME::Lifetime{ 3.0f });

				level.cheeseSpawnedThresholds.insert(threshold); // Mark this threshold as triggered
				std::cout << "Cheese spawned at " << threshold << " points on level " << level.currentLevel << "!\n";
			}
		}
	}

	void UpdateLifetimeSystem(entt::registry& registry, float deltaTime)
	{
		auto view = registry.view<Lifetime>();
		for (auto entity : view)
		{
			auto& lifetime = view.get<Lifetime>(entity);
			lifetime.timeLeft -= deltaTime;

			if (lifetime.timeLeft <= 0.0f)
			{
				registry.emplace_or_replace<ToDestroy>(entity);
			}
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