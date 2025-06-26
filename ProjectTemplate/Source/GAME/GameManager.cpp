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
#include "GameStates.h"
#include <shlobj.h>
#include <filesystem>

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

				RecordHighScore(registry);
			}
		}

		auto checkEnemyView = registry.view<Enemy>();
		if (checkEnemyView.size() == 0)
		{
			auto levelView = registry.view<Level>();
			GAME::Level& level = levelView.get<GAME::Level>(*levelView.begin());
			if (level.currentLevel < 3)
			{
				CancelHose(registry);

				for (auto e : registry.view<GAME::Tile>()) registry.destroy(e);
				for (auto e : registry.view<GAME::Enemy>()) registry.destroy(e);
				for (auto e : registry.view<GAME::Player>()) registry.destroy(e);
				for (auto e : registry.view<GAME::DropRock>()) registry.destroy(e);
				for (auto e : registry.view<GAME::LevelCounter>()) registry.destroy(e);

				GAME::ClearNodeVector(registry);

				level.currentLevel++;
				level.cheeseSpawnedThresholds.clear();

				auto scoreView = registry.view<GAME::Score, GAME::GameManager>();
				if (scoreView.begin() != scoreView.end()) {
					auto manager = *scoreView.begin();
					int currentScore = registry.get<GAME::Score>(manager).value;
					level.startingScore = currentScore;
				}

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

				RecordHighScore(registry);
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
				Ghost& ghostComp = registry.get<Ghost>(enemy);

				//enemy now has path to player
				if (enemyNode->isWalkable && !GetPathToNode(registry, GetPlayerNode(registry), enemy).empty())
				{
					if (ghostComp.hasGhostModel)
					{
						ghostComp.hasGhostModel = false;
						enemyComp.isGhosting = false;
						ChangeEnemyGhostModel(registry, enemy);
						
					}
					else
						registry.remove<Ghost>(enemy);

				}
				//enemy is currently ghosting through tile
				else if (!enemyNode->isWalkable && GetPathToNode(registry, GetPlayerNode(registry), enemy).empty() && !ghostComp.hasGhostModel)
				{
					ghostComp.hasGhostModel = true;
					enemyComp.isGhosting = true;
					ChangeEnemyGhostModel(registry, enemy);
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
	
		// Checking for which enemies are ghosting
		std::vector<entt::entity> activeEnemies;
		for (auto enemy : registry.view<Enemy>())
		{
			//If enemy is ghosting skip
			if (auto* ghost = registry.try_get<Ghost>(enemy))
			{
				if (ghost->hasGhostModel) continue;
			}
			//Else add it to active enemies
			activeEnemies.push_back(enemy);
		}

		UpdateEnemyFiring(registry, activeEnemies);
		

		//Update DropRocks
		auto dropRockView = registry.view<DropRock, Transform>();

		for (auto rock : dropRockView)
		{
			DropRock& rockComp = registry.get<DropRock>(rock);
			Transform& rockTrans = registry.get<Transform>(rock);

			//Checks if tile below has been destroyed
			if (rockComp.tileBelow->isWalkable)
			{
				//If its not already wigglin or fallin, starts wigglin. 
				if (!registry.any_of<Wiggle, Falling>(rock) && !rockComp.hitBottom)
				{
					//If its currenlty embedded in its starting tile will wiggle for full number of configured seconds
					if (rockComp.inDirtTile == true)
					{

						//Sets the wiggle timer and saves the rock's original rotation
						Wiggle wig;
						wig.currWiggleTimer = (*config).at("Rock").at("wiggleTime").as<float>();
						wig.origRotation = rockTrans;
						registry.emplace<Wiggle>(rock, wig);
					}
					//If it's already been freed from its starting tile will only wiggle for 1/2 the number of configured seconds
					else
					{
						Wiggle wig;
						wig.currWiggleTimer = (*config).at("Rock").at("wiggleTime").as<float>() / 2;
						wig.origRotation = rockTrans;
						registry.emplace<Wiggle>(rock, wig);
					}
					
				}//If its already wigglin, keeps on wigglin until its wiggle timer is expired
				else if (registry.any_of<Wiggle>(rock))
					RockWiggle(registry, rock, deltaTime);

				else if (registry.any_of<Falling>(rock))
				{
					//If it just started falling, emplaces a Velocity component
					if (!registry.any_of<Velocity>(rock))
					{
						Velocity vel;
						vel.speed = rockComp.fallSpeed;
						vel.velocity.z = -vel.speed;
						registry.emplace<Velocity>(rock, vel);
					}
					//otherwise just keeps falling
					else
						RockFall(registry, rock);

				}
			}
		}
		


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
		auto dropRocks = registry.view<DropRock, Collidable>();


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

				Inflation inf = registry.get<Inflation>(enemy);


				if (result == GCollision::GCollisionCheck::COLLISION && inf.inflationLevel <= 0) {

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

				NodeVector* vec = GetNodeVector(registry);
				Coordinates tileCoords = registry.get<Coordinates>(tile);
				
				if (vec->pathNodes[tileCoords.row][tileCoords.column]->hasRock)
					continue;

				if (result == GCollision::GCollisionCheck::COLLISION) {
					registry.emplace_or_replace<ToDestroy>(tile);

					Tile tileComp = registry.get<Tile>(tile);
					AddScore(registry, tileComp.points);
					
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
					
					Coordinates& tileCoords = registry.get<Coordinates>(tile);

					UpdateNodeWalkable(registry, tileCoords);
					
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
					// Add cheese score to game manager's score
					auto managerView = registry.view<Score, GameManager>();
					for (auto manager : managerView) {
						if (auto* cheeseScore = registry.try_get<Score>(cheese)) {
							registry.get<Score>(manager).value += cheeseScore->value;
						}
						break;
					}
					registry.emplace_or_replace<ToDestroy>(cheese);

					mciSendString(L"open \"../Audio/Cheese_Pickup.wav\" type waveaudio alias cheese", NULL, 0, NULL);
					mciSendString(L"play cheese from 0", NULL, 0, NULL);
				}
			}
		}

		//Enemy vs DropRock
		for (auto enemy : enemies) {
			for (auto rock : dropRocks) {
				auto& colA = transformedColliders[enemy].collider;
				auto& colB = transformedColliders[rock].collider;

				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(colA, colB, result);

				if (result == GCollision::GCollisionCheck::COLLISION) 
				{
					Transform& enemyTrans = registry.get<Transform>(enemy);
					Transform rockTrans = registry.get<Transform>(rock);
					Enemy& enemyComp = registry.get<Enemy>(enemy);

					if (registry.any_of<Velocity>(rock) && enemyTrans.objectTransform.row4.z < rockTrans.objectTransform.row4.z && !enemyComp.isSquished && !registry.try_get<Ghost>(enemy))
					{
						mciSendString(L"open \"../Audio/Enemy_Squish.wav\" type waveaudio alias squishkill", NULL, 0, NULL);
						mciSendString(L"play squishkill from 0", NULL, 0, NULL);

						enemyComp.isSquished = true;

						DropRock& rockComp = registry.get<DropRock>(rock);
						rockComp.squishedEnemies.push_back(enemy);

						Velocity& enemyVel = registry.get<Velocity>(enemy);
						Velocity& rockVel = registry.get<Velocity>(rock);

						GVECTORF squishVector = { 1.5f, 1.5f, 0.3f, 1.0f };

						GMatrix::ScaleLocalF(enemyTrans.objectTransform, squishVector, enemyTrans.objectTransform);

						enemyVel.speed = rockVel.speed;
						enemyVel.velocity = rockVel.velocity;
					}
				}
			}
		}


		//Player vs DropRock
		for (auto player : players) {
			for (auto rock : dropRocks) {
				auto& colA = transformedColliders[player].collider;
				auto& colB = transformedColliders[rock].collider;

				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(colA, colB, result);

				if (result == GCollision::GCollisionCheck::COLLISION) 
				{
					//Collision occurred, do stuff here

					Transform& playerTrans = registry.get<Transform>(player);
					Transform rockTrans = registry.get<Transform>(rock);

					if (registry.any_of<Velocity>(rock) && playerTrans.objectTransform.row4.z < rockTrans.objectTransform.row4.z)
					{
						if (!registry.try_get<Invul>(player))
						{
							auto& playerHealth = registry.get<Health>(player);
							playerHealth.hp--;

							GAME::Invul invul;
							invul.cooldown = (*config).at("Player").at("invulnPeriod").as<float>();
							registry.emplace<GAME::Invul>(player, invul);
						}
					}
				}
			}
		}

		//HoseEnd vs Enemy
		for (auto hose : hoseEnds)
		{
			for (auto enemy : enemies)
			{
				auto& colA = transformedColliders[hose].collider;
				auto& colB = transformedColliders[enemy].collider;

				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(colA, colB, result);

				if (result == GCollision::GCollisionCheck::COLLISION)
				{

					//Collision occurred, do stuff here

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
						auto& inf = registry.get<Inflation>(enemy);
						inf.inflationLevel += 1;

						//If inflation level is greater than max, destroy enemy. Otherwise attach hose and change enemy model.
						if (inf.inflationLevel > inf.maxInflation)
							KillEnemy(registry, enemy);
						else
						{
							//if hose is currently extending/retracting, stop
							if (registry.all_of<HoseExtRet>(player))
								registry.remove<HoseExtRet>(player);

							//Set attachedEnemy variable to entity "a" and add HoseAttached component to them
							hose.attachedEnemy = enemy;
							registry.emplace_or_replace<HoseAttached>(enemy);

							ChangeEnemyInflationModel(registry, enemy);
						}
					}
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

	void UpdateEnemyFiring(entt::registry& registry, std::vector<entt::entity> activeEnemies)
	{
		auto view = registry.view<GAME::Enemy, GAME::Transform>();

		// Get the player entity
		auto playerView = registry.view<GAME::Player, GAME::Transform>();
		if (playerView.begin() == playerView.end()) return;

		auto player = *playerView.begin();

		for (auto enemy : activeEnemies)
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
			/*HandleEnemyFiring(registry, enemy, playerEntity);*/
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


	void AddScore(entt::registry& registry, int points)
	{
		auto managerView = registry.view<Score,HighScore>();
		for (auto manager : managerView)
		{
			Score& managerComp = registry.get<Score>(manager);
			managerComp.value += points;
		}

	}

	void KillEnemy(entt::registry& registry, entt::entity& enemy)
	{
		enemiesKilled++;

		registry.emplace_or_replace<ToDestroy>(enemy);

		Enemy enemyComp = registry.get<Enemy>(enemy);

		AddScore(registry, enemyComp.killPoints);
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

		//Concatenates correct ini entry using enemy type and inflation level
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

	//Destroys enemy and replaces with another with updated model (used for inflation and deflation)
	void ChangeEnemyGhostModel(entt::registry& registry, entt::entity entity)
	{
		Ghost& ghostComp = registry.get<Ghost>(entity);

		//Get's enemy's transform and Enemy component
		Transform& trans = registry.get<Transform>(entity);
		Enemy& enemy = registry.get<Enemy>(entity);

		std::string name = "";
		
		//Concatenate's correct ini entry using enemy type and inflation level
		if (ghostComp.hasGhostModel)
			name = "Enemy" + std::to_string(enemy.enemyType) + "_Ghost";
		else
			name = "Enemy" + std::to_string(enemy.enemyType);

		//Creates new enemy, initializes with original enemy's transform, and enemy type.
		//auto newEnemy = registry.create();
		//registry.emplace<GAME::Enemy>(newEnemy, enemy);
		InitializeGameEntity(registry, entity, name, trans);
		//InitializeEnemy(registry, newEnemy);

		if (!ghostComp.hasGhostModel)
			registry.remove<Ghost>(entity);

		
		//Destroys original enemy
		//registry.emplace_or_replace<ToDestroy>(entity);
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


			registry.emplace_or_replace<DRAW::GPUInstance>(entityMesh, entityGPUInst);
			registry.emplace_or_replace<DRAW::GeometryData>(entityMesh, entityGeoData);

			if (i == 0)
			{
				GAME::Transform entityTransform;
				entityTransform.objectTransform = entityGPUInst.transform;
				registry.emplace_or_replace<GAME::Transform>(entity, entityTransform);
			}

			newCollection.entityList.push_back(entityMesh);
		}

		registry.emplace_or_replace<DRAW::MeshCollection>(entity, newCollection);
		registry.emplace_or_replace<GAME::Collidable>(entity);
	}

	void InitializeGameEntity(entt::registry& registry, entt::entity& entity, std::string entityName, GAME::Transform playerPos)
	{
		if (registry.all_of<DRAW::MeshCollection>(entity))
		{
			auto& oldCollection = registry.get<DRAW::MeshCollection>(entity);
			for (auto oldMesh : oldCollection.entityList)
			{
				if (registry.valid(oldMesh))
					registry.destroy(oldMesh);
			}
		}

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

			registry.emplace_or_replace<DRAW::GPUInstance>(entityMesh, entityGPUInst);
			registry.emplace_or_replace<DRAW::GeometryData>(entityMesh, entityGeoData);

			if (i == 0)
			{
				GAME::Transform entityTransform;
				entityTransform.objectTransform = playerPos.objectTransform;
				registry.emplace_or_replace<GAME::Transform>(entity, entityTransform);
			}

			newCollection.entityList.push_back(entityMesh);
		}

		registry.emplace_or_replace<DRAW::MeshCollection>(entity, newCollection);
		registry.emplace_or_replace<GAME::Collidable>(entity);
	}

	void InitializeEnemy(entt::registry& registry, entt::entity& enemy)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

		//Velocity
		Velocity enemyVelocity;
		enemyVelocity.speed = (*config).at("Enemy1").at("speed").as<float>();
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
		std::ifstream file(filepath);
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

				if (entry == 'R')
				{
					pathNode->isWalkable = false;
					pathNode->hasRock = true;
				}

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

					if (node->hasRock)
					{
						auto rock = registry.create();
						InitializeGameEntity(registry, rock, "Rock",trans);
						DropRock drop;
						drop.pointMult = (*config).at("Rock").at("pointMult").as<float>();
						registry.emplace<DropRock>(rock,drop);
						registry.emplace<Obstacle>(rock);
						registry.emplace<Coordinates>(rock, coords);
						registry.emplace<Obstacle>(tile);
					}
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

	void InitializeDropRocks(entt::registry& registry)
	{
		auto dropRockView = registry.view<DropRock>();

		for (auto& rock : dropRockView)
		{
			DropRock& rockComp = registry.get<DropRock>(rock);
			Coordinates coords = registry.get<Coordinates>(rock);
			coords.row = coords.row + 1;

			rockComp.tileBelow = CoordinatesToPathNode(registry, coords);
		}
	}

	void RockWiggle(entt::registry& registry, entt::entity& rock, double deltaTime)
	{
			Transform& trans = registry.get<Transform>(rock);
			Wiggle& wig = registry.get<Wiggle>(rock);
			DropRock& rockComp = registry.get<DropRock>(rock);
			NodeVector* vec = GetNodeVector(registry);
			Coordinates rockCoords = WorldPosToCoordinates(registry, trans.objectTransform.row4);

			wig.currWiggleTimer -= deltaTime;

			//Checks if wiggle timer has expired and if the player is in the tile directly below. 
			// If so, will keep wiggling until they leave, once the has cleared the tile, will start falling.
			if (wig.currWiggleTimer <= 0 && GetPlayerNode(registry) != rockComp.tileBelow)
			{
				trans = wig.origRotation;
				registry.remove<Wiggle>(rock);
				registry.emplace<Falling>(rock);

				//if the rock has already fallen out of its starting tile, changes the node to walkable 
				// (otherwise it would make node its leaving walkable even if the dirt tile is still there)
				if (!rockComp.inDirtTile)
					vec->pathNodes[rockCoords.row][rockCoords.column]->isWalkable = true;

				else //if its falling out of its starting tile, toggles the hasRock bool on its path node so the player is able to destroy it
				{
					vec->pathNodes[rockCoords.row][rockCoords.column]->hasRock = false;
				}

				return;
			}

			//If not done wigglin, calculates amount and direction to rotate the rock this frame
			wig.currentOffset += wig.wiggleSpeed * deltaTime * wig.wiggleDir;

			//If it reaches max wiggle in the current direction, reverses direction
			if (wig.currentOffset >= wig.maxOffset) {
				wig.currentOffset = wig.maxOffset;
				wig.wiggleDir = -1;
			}
			else if (wig.currentOffset <= -wig.maxOffset) {
				wig.currentOffset = -wig.maxOffset;
				wig.wiggleDir = 1;
			}

			//Applies wiggle
			GW::MATH::GMatrix::RotateYLocalF(trans.objectTransform, G_DEGREE_TO_RADIAN(wig.currentOffset), trans.objectTransform);
	}

	void RockFall(entt::registry& registry, entt::entity& rock)
	{
		Transform& trans = registry.get<Transform>(rock);
		NodeVector* vec = GetNodeVector(registry);
		DropRock& rockComp = registry.get<DropRock>(rock);
		Coordinates rockCoords = WorldPosToCoordinates(registry, trans.objectTransform.row4);
		PathNode* currentNode = vec->pathNodes[rockCoords.row][rockCoords.column];

		Coordinates tileBelowCoords;
		tileBelowCoords.column = rockCoords.column;	
		tileBelowCoords.row = rockCoords.row + 1;

		if (auto parentCoords = registry.try_get<Coordinates>(rock))
		{
			//Checks if it has left its starting tile
			if (parentCoords->row != rockCoords.row)
			{

				//If so, finds its parent tile, and removes the Obstacle component so the player can collide with and destroy the tile
				auto rockTileView = registry.view<Tile, Obstacle>();
				for (auto tile : rockTileView)
				{
					Coordinates tileCoords = registry.get<Coordinates>(tile);

					if (tileCoords.row == parentCoords->row && tileCoords.column == parentCoords->column)
					{
						registry.remove<Obstacle>(tile);
						registry.remove<Coordinates>(rock);
						rockComp.inDirtTile = false;
					}
				}
			}
		}

		//Checks if it has hit the bottom of the play area
		if (tileBelowCoords.row < vec->pathNodes.size())
		{

			PathNode* tileBelow = CoordinatesToPathNode(registry, tileBelowCoords);

			//If the tile below is walkable, exits function and keeps on fallin
			if (tileBelow->isWalkable)
			{
				return;
			}
			else//Otherwise, if it has reached an undestroyed tile,
			{
				GVECTORF currentTilePos = CoordinatesToPathNode(registry, rockCoords)->position;
				if (trans.objectTransform.row4.z <= currentTilePos.z + 0.01f)     //continues moving until it reaches the center of the tile its currently in
				{
					registry.remove<Falling>(rock);
					registry.remove<Velocity>(rock);                      //removes its Falling and Velocity components to stop its movement
					DropRock& rockComp = registry.get<DropRock>(rock);
					rockComp.tileBelow = tileBelow;						//Gets a reference to the tile below it so it can monitor when that tile gets destroyed
					currentNode->isWalkable = false;					//and sets the node it is currently in to unwalkable
				}
			}
		}
		else //If it has reached the bottom of the map does all of the above except get a reference to the tile below because there is none
		{
			rockComp.hitBottom = true;
			GVECTORF currentTilePos = CoordinatesToPathNode(registry, rockCoords)->position;
			if (trans.objectTransform.row4.z <= currentTilePos.z + 0.01f)
			{
				registry.remove<Falling>(rock);
				registry.remove<Velocity>(rock);
				currentNode->isWalkable = false;
			}
		}
		
		//Checks if it managed to hit any enemies on the way down, if so, kills 'em
		if (rockComp.squishedEnemies.size() > 0)
		{
			for (auto enemy : rockComp.squishedEnemies)
			{
				Enemy& enemyComp = registry.get<Enemy>(enemy);
				enemyComp.killPoints = enemyComp.killPoints * rockComp.pointMult;

				KillEnemy(registry, enemy);
			}

			rockComp.squishedEnemies.clear();
		}
		
	}
	
	//Try to make it spawn based off number of points and spwan instead of number of kills.
	void SpawnCheeseIfReady(entt::registry& registry) {
		static const std::vector<int> thresholds = { 100, 900, 1900, 2500, 3000 };

		auto levelView = registry.view<GAME::Level>();
		if (levelView.empty()) return;
		auto levelEntity = *levelView.begin();
		auto& level = levelView.get<GAME::Level>(levelEntity);

		int playerScore = 0;
		auto scoreView = registry.view<GAME::Score, GAME::GameManager>();
		for (auto manager : scoreView) {
			playerScore = registry.get<GAME::Score>(manager).value;
			break;
		}

		// Find center of the map
		GW::MATH::GVECTORF centerPos = { 0.f, 0.f, 0.f, 1.f };
		auto nodeVecView = registry.view<GAME::NodeVector>();
		if (!nodeVecView.empty()) {
			auto& nodeVec = nodeVecView.get<GAME::NodeVector>(*nodeVecView.begin());
			int rows = nodeVec.pathNodes.size();
			int cols = (rows > 0) ? nodeVec.pathNodes[0].size() : 0;
			int centerRow = rows / 2;
			int centerCol = cols / 2;
			if (rows > 0 && cols > 0) {
				centerPos = nodeVec.pathNodes[centerRow][centerCol]->position;
			}
		}

		for (int threshold : thresholds) {
			// === MODIFIED: Only count points earned THIS level ===
			int pointsThisLevel = playerScore - level.startingScore;
			if (pointsThisLevel >= threshold && level.cheeseSpawnedThresholds.find(threshold) == level.cheeseSpawnedThresholds.end()) {
				// Spawn cheese at map center
				auto cheese = registry.create();
				GAME::InitializeGameEntity(registry, cheese, "Collectible");

				if (auto* t = registry.try_get<GAME::Transform>(cheese)) {
					t->objectTransform.row4.x = centerPos.x;
					t->objectTransform.row4.y = centerPos.y;
					t->objectTransform.row4.z = centerPos.z;
				}

				registry.emplace<GAME::Cheese>(cheese);
				registry.emplace<GAME::Score>(cheese, GAME::Score{ 300 }); // Or whatever cheese is worth
				registry.emplace<GAME::Lifetime>(cheese, GAME::Lifetime{ 8.0f });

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

	void RecordHighScore(entt::registry& registry)
	{
		//Gets the filepath to Documents\MoonDug\highscores.txt 
		char documentsPath[MAX_PATH];
		if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_PERSONAL, NULL, SHGFP_TYPE_CURRENT, documentsPath)))
		{
			std::filesystem::path highScorePath = std::filesystem::path(documentsPath) / "MoonDug" / "highscores.txt";

			//Create the directory if it does not already exist (first time entering a high score)
			std::filesystem::create_directories(highScorePath.parent_path());

			auto managerView = registry.view<Score, HighScore>();
			for (auto manager : managerView)
			{
				HighScore& highScoreComp = registry.get<HighScore>(manager);
				Score& currentScoreComp = registry.get<Score>(manager);

				//Reads in any existing highscores into a vector
				std::vector<int> scores;
				std::ifstream inFile(highScorePath);
				int score;
				while (inFile >> score)
					scores.push_back(score);
				inFile.close();

				//Adds new score, sorts highest to lowest then limits list to the maxHighScores amount
				scores.push_back(currentScoreComp.value);
				std::sort(scores.begin(), scores.end(), std::greater<int>());
				if (scores.size() > highScoreComp.maxHighScores)
					scores.resize(highScoreComp.maxHighScores);

			
				std::ofstream outFile(highScorePath, std::ios::trunc);
				if (!outFile.is_open())
				{
					std::cout << "Failed to open highscores.txt for writing.\n";
					return;
				}
				
				//Writes scores back into highscores.txt
				for (int s : scores)
					outFile << s << "\n";
				outFile.close();
			}
		}
		else
		{
			std::cout << "Could not locate the Documents folder.\n";
		}
	}


	void Reset(entt::registry& registry)
	{
		auto stateView = registry.view<StateCheck>();
		auto stateEntity = *stateView.begin();
		StateCheck& state = stateView.get<StateCheck>(stateEntity);

		auto levelView = registry.view<Level>();
		auto levelEntity = *levelView.begin();
		Level& level = levelView.get<Level>(levelEntity);

		auto scoreView = registry.view<Score,GameManager>();
		auto scoreEntity = *scoreView.begin();
		Score& score = scoreView.get<Score>(scoreEntity);

		state.showLoseScreen = false;
		level.currentLevel = 0;
		level.isWon = false;
		score.value = 0;

		for (auto e : registry.view<GameOver>()) registry.remove<GameOver>(e);
		for (auto e : registry.view<Tile>()) registry.destroy(e);
		for (auto e : registry.view<Enemy>()) registry.destroy(e);
		for (auto e : registry.view<Player>()) registry.destroy(e);
		for (auto e : registry.view<DropRock>()) registry.destroy(e);
		for (auto e : registry.view<GAME::LevelCounter>()) registry.destroy(e);

		ClearNodeVector(registry);
	}

	void CancelHose(entt::registry& registry)
	{
		auto playerView = registry.view<Player>();
		for (auto& player : playerView)
		{
			HoseWeapon& hoseWeapon = registry.get<HoseWeapon>(player);

			if (hoseWeapon.hoseSegs.size() > 0)
			{
				for (auto seg : hoseWeapon.hoseSegs)
					registry.emplace_or_replace<ToDestroy>(seg);

				hoseWeapon.hoseSegs.clear();
				hoseWeapon.currentLength = 0;
			}

			if (registry.any_of<HoseExtRet>(player))
				registry.remove<HoseExtRet>(player);

			if (hoseWeapon.attachedEnemy != entt::null)
			{
				registry.remove<HoseAttached>(hoseWeapon.attachedEnemy);
				hoseWeapon.attachedEnemy = entt::null;
			}
		}
	}

	CONNECT_COMPONENT_LOGIC() {

		registry.on_update<GAME::GameManager>().connect<Update_GameManager>();

	}

}
