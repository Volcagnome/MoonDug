#include "GameManager.h"
#include "../CCL.h"
#include "../DRAW/DrawComponents.h"
#include "../UTIL/Utilities.h"
#include <mmsystem.h>
#include <shlobj.h>
#include <filesystem>
#include <string>
#include "Enemy.h"

#pragma comment(lib, "winmm.lib")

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
		bool digSoundPlayed = false;

		CheckGameOverState(registry, entity);
		SpawnCheeseIfReady(registry);

		UpdateEnemyGhostState(registry, deltaTime);
		UpdateEnemyFiring(registry);
		UpdateDropRocks(registry, deltaTime);
		UpdateMovingNonPlayerEntities(registry, deltaTime);

		//Update player entity
		auto playerView = registry.view<GAME::Player>();
		for (auto playerEntity : playerView)
		{
			registry.patch<GAME::Player>(playerEntity);
		}

		UpdateInflatedEnemies(registry, deltaTime);
		UpdateTransformEntities(registry);

		//Update collisions
		std::unordered_map<entt::entity, TransformedCollider> transformedColliders = CreateColliderMap(registry);

		auto tiles = registry.view<Tile, Collidable>();
		auto enemies = registry.view<Enemy, Collidable>();
		auto players = registry.view<Player, Collidable>();
		auto obstacles = registry.view<Obstacle, Collidable>();
		auto cheeses = registry.view<Cheese, Collidable>();
		auto hoseEnds = registry.view<HoseEnd, Collidable>();
		auto bullets = registry.view<Bullet, Collidable>();
		auto dropRocks = registry.view<DropRock, Collidable>();

		CheckCollisions_EnemyVSPlayer(registry, enemies, players, transformedColliders);
		CheckCollisions_BulletVSPlayer(registry, bullets, players, transformedColliders);
		CheckCollisions_PlayerVSTile(registry, players, tiles, transformedColliders, digSoundPlayed);
		CheckCollisions_BulletVSTile(registry, bullets, tiles, transformedColliders);
		CheckCollisions_PlayerVSCheese(registry, players, cheeses, transformedColliders);
		CheckCollisions_EnemyVSRock(registry, enemies, dropRocks, transformedColliders);
		CheckCollisions_PlayerVSRock(registry, players, dropRocks, transformedColliders);
		CheckCollisions_EnemyVSHoseEnd(registry, enemies, hoseEnds, transformedColliders);

		//this should despawn everything that has a Lifetime component automatically when their lifetime hits 0
		UpdateLifetimeSystem(registry, deltaTime);

		//Destroy objects with ToDestroy tag
		auto destroyView = registry.view<ToDestroy>();
		for (auto ent : destroyView)
			registry.destroy(ent);
	}

	State GetGameState(entt::registry& registry)
	{
		State currentState;

		auto managerView = registry.view<GameManager, GameState>();
		for (auto manager : managerView)
		{
			GameState stateComp = registry.get<GameState>(manager);

			currentState = stateComp.currentState;
		}
		return currentState;
	}

	void SetGameState(entt::registry& registry, State newState)
	{
		auto managerView = registry.view<GameManager, GameState>();
		for (auto manager : managerView)
		{
			GameState& stateComp = registry.get<GameState>(manager);
			stateComp.currentState = newState;
		}
	}


	void CheckGameOverState(entt::registry& registry, entt::entity& gameManager)
	{
		//Check game state
		auto checkPlayerView = registry.view<Player>();

		for (auto player : checkPlayerView)
		{
			Health playerHealth = registry.get<Health>(player);
			if (playerHealth.hp <= 0)
			{
				std::cout << "You Lose. Game over, dork";
				registry.emplace_or_replace<GameOver>(gameManager);
				SetGameState(registry, State::GAME_LOST);
				RecordHighScore(registry);
			}
		}

		auto checkEnemyView = registry.view<Enemy>();
		if (checkEnemyView.size() == 0)
		{
			auto levelView = registry.view<Level>();
			GAME::Level& level = levelView.get<GAME::Level>(*levelView.begin());
			if (level.currentLevel < level.finalLevel)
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

				GAME::SetupGameLevels(registry, level.currentLevel);
			}
			else if (level.currentLevel >= level.finalLevel)
			{
				std::cout << "Game Over. You win this time.";
				registry.emplace_or_replace<GameOver>(gameManager);

				if (checkEnemyView.size() == 0)
					SetGameState(registry, State::GAME_WON);

				RecordHighScore(registry);
			}
		}
	}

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

	std::unordered_map<entt::entity, TransformedCollider> CreateColliderMap(entt::registry& registry)
	{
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

		return transformedColliders;
	}

	void CheckCollisions_EnemyVSPlayer(entt::registry& registry,
		entt::view<entt::get_t<Enemy, Collidable>>& enemies,
		entt::view<entt::get_t<Player, Collidable>>& players,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

		//Enemy vs Player
		for (auto enemy : enemies) {
			for (auto player : players) {
				auto& colA = colliderMap[enemy].collider;
				auto& colB = colliderMap[player].collider;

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
	}
	void CheckCollisions_BulletVSPlayer(entt::registry& registry,
		entt::view<entt::get_t<Bullet, Collidable>>& bullets,
		entt::view<entt::get_t<Player, Collidable>>& players,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;


		for (auto bullet : bullets) {
			for (auto player : players) {
				auto& colA = colliderMap[bullet].collider;
				auto& colB = colliderMap[player].collider;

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
	}

	void CheckCollisions_PlayerVSTile(entt::registry& registry,
		entt::view<entt::get_t<Player, Collidable>>& players,
		entt::view<entt::get_t<Tile, Collidable>>& tiles,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap, bool digSoundPlayed)
	{
		// Get player center coords once per loop
		for (auto player : players) {
			auto& playerTrans = registry.get<Transform>(player).objectTransform;
			Coordinates playerCoords = WorldPosToCoordinates(registry, playerTrans.row4);

			NodeVector* vec = GetNodeVector(registry);
			// guard if no nodes
			if (!vec || vec->pathNodes.empty()) continue;

			// Find the tile entity at playerCoords (if any)
			entt::entity tileToDestroy = entt::null;
			for (auto tile : tiles) {
				Coordinates tcoords = registry.get<Coordinates>(tile);
				if (tcoords.row == playerCoords.row && tcoords.column == playerCoords.column) {
					// Skip if node currently has a rock
					if (vec->pathNodes[tcoords.row][tcoords.column]->hasRock)
						break;
					tileToDestroy = tile;
					break;
				}
			}

			if (tileToDestroy != entt::null) {
				// Optional: confirm overlap/collision with the tile's collider before destroying
				auto& colA = colliderMap[player].collider;
				auto& colB = colliderMap[tileToDestroy].collider;
				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(colA, colB, result);

				if (result == GCollision::GCollisionCheck::COLLISION) {
					registry.emplace_or_replace<ToDestroy>(tileToDestroy);

					Tile tileComp = registry.get<Tile>(tileToDestroy);
					AddScore(registry, tileComp.points);

					UpdateNodeWalkable(registry, registry.get<Coordinates>(tileToDestroy));
					if (!digSoundPlayed) {
						PlayDigSound();
						digSoundPlayed = true;
					}
				}
			}
		}
	}

	void CheckCollisions_BulletVSTile(entt::registry& registry,
		entt::view<entt::get_t<Bullet, Collidable>>& bullets,
		entt::view<entt::get_t<Tile, Collidable>>& tiles,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap)
	{

		// Bullet vs Tile
		for (auto bullet : bullets) {
			for (auto tile : tiles) {
				auto& colA = colliderMap[bullet].collider;
				auto& colB = colliderMap[tile].collider;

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
	}

	void CheckCollisions_PlayerVSCheese(entt::registry& registry,
		entt::view<entt::get_t<Player, Collidable>>& players,
		entt::view<entt::get_t<Cheese, Collidable>>& cheeses,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap)
	{
		//Player vs Cheese
		for (auto player : players) {
			for (auto cheese : cheeses) {
				auto& colA = colliderMap[player].collider;
				auto& colB = colliderMap[cheese].collider;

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
		
	}

	void CheckCollisions_EnemyVSRock(entt::registry& registry,
		entt::view<entt::get_t<Enemy, Collidable>>& enemies,
		entt::view<entt::get_t<DropRock, Collidable>>& dropRocks,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap)
	{
		//Enemy vs DropRock
		for (auto enemy : enemies) {
			for (auto rock : dropRocks) {
				auto& colA = colliderMap[enemy].collider;
				auto& colB = colliderMap[rock].collider;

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

						if (registry.all_of<Deflate>(enemy))
							registry.remove<Deflate>(enemy);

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
	}

	void CheckCollisions_PlayerVSRock(entt::registry& registry,
		entt::view<entt::get_t<Player, Collidable>>& players,
		entt::view<entt::get_t<DropRock, Collidable>>& dropRocks,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

		//Player vs DropRock
		for (auto player : players) {
			for (auto rock : dropRocks) {
				auto& colA = colliderMap[player].collider;
				auto& colB = colliderMap[rock].collider;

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

	}

	void CheckCollisions_EnemyVSHoseEnd(entt::registry& registry,
		entt::view<entt::get_t<Enemy, Collidable>>& enemies,
		entt::view<entt::get_t<HoseEnd, Collidable>>& hoseEnds,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap)
	{

		//HoseEnd vs Enemy
		for (auto hose : hoseEnds)
		{
			for (auto enemy : enemies)
			{
				auto& colA = colliderMap[hose].collider;
				auto& colB = colliderMap[enemy].collider;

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
	}

	

	void UpdateDropRocks(entt::registry& registry, double deltaTime)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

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
	}

	void UpdateMovingNonPlayerEntities(entt::registry& registry, double deltaTime)
	{
		//Update moving non-player entitites
		auto velocityEntityView = registry.view<GAME::Transform, GAME::Velocity>();

		for (auto velocityEntity : velocityEntityView)
		{


			if (auto infl = registry.try_get<Inflation>(velocityEntity))
			{
				Enemy& enemyComp = registry.get<Enemy>(velocityEntity);

				if (infl->inflationLevel > 0 && !enemyComp.isSquished)
					continue;
			}

			Transform& trans = velocityEntityView.get<GAME::Transform>(velocityEntity);
			Velocity& vel = velocityEntityView.get<GAME::Velocity>(velocityEntity);

			trans.objectTransform.row4.x += vel.velocity.x * deltaTime;
			trans.objectTransform.row4.z += vel.velocity.z * deltaTime;
		}

	}

	void UpdateTransformEntities(entt::registry& registry)
	{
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
		int rowIndex = 0;

		//Reads file one line at a time
		while (std::getline(file, line))
		{
			//Creates new row vector
			std::vector<PathNode*> row;

			//Parses each character in the current line
			for (int colIndex = 0; colIndex < line.size(); ++colIndex)
			{
				//Creates a new pathNode struct
				PathNode* pathNode = new PathNode;
				char entry = line[colIndex];


				//If current entry is R or X, node is unwalkable. If entry is R, will instantiate a rock as well as a dirt tile
				if (entry == 'R' || entry == '-')
				{
					pathNode->isWalkable = false;

					if(entry == 'R')
						pathNode->hasRock = true;
				}

				//If current char is 0, square has no dirt tile and is walkable
				else
				{
					pathNode->isWalkable = true;

					if (entry != '0')
					{
						Coordinates coords;
						coords.row = rowIndex;
						coords.column = colIndex;
						LoadEnemyFromLayout(registry, entry, coords);
					}
				}

				//Either way pushes to the PathNode the current row vector
				if(entry != ' ')
					row.push_back(pathNode);
			}

			//Pushes the completed row to the layout vector
			if (!row.empty())
				layout.push_back(row);

			rowIndex++;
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
		auto managerView = registry.view<Score,GameManager,Level>();
		auto manager = *managerView.begin();
		Score& score = registry.get<Score>(manager);
		Level& level = registry.get<Level>(manager);

		level.currentLevel = 1;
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

	void GAME::SetupGameLevels(entt::registry& registry, int currentLevel)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;
		std::vector<std::vector<GAME::PathNode*>> levelLayout;

		auto managerView = registry.view<GameManager, NodeVector>();

		NodeVector vectorComp = registry.get<NodeVector>(*managerView.begin());

		InitializePlayer(registry);

		std::string levelPath = "../Levels/Level" + std::to_string(currentLevel) + ".txt";
		levelLayout = GAME::LoadLevelLayout(levelPath, registry);
		LoadLevel(registry, levelLayout, vectorComp.tileSpacing);

		SpawnLevelCounters(registry, currentLevel);
	}

	 void LoadLevel(entt::registry& registry, std::vector<std::vector<PathNode*>>& layout, float tileSpacing)
	{
		InitializeFromLayout(registry, layout, tileSpacing);
		InitializeNodes(registry, layout, tileSpacing);
		InitializeDropRocks(registry);
		SpawnEnemies(registry);
	}

	 void InitializePlayer(entt::registry& registry)
	 {
		 std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

		 //Initialize Player same spawn location no matter the level
		 auto player = registry.create();
		 GAME::InitializeGameEntity(registry, player, "Player");
		 GAME::Player playerComp;
		 playerComp.attackCooldown = (*config).at("Player").at("firerate").as<float>();
		 playerComp.speed = (*config).at("Player").at("speed").as<float>();
		 registry.emplace<GAME::Player>(player, playerComp);
		 GAME::Health playerHealth;
		 playerHealth.hp = (*config).at("Player").at("hitpoints").as<int>();
		 registry.emplace<GAME::Health>(player, playerHealth);
		 GAME::HoseWeapon playerHose;
		 playerHose.maxLength = (*config).at("HoseSeg").at("maxLength").as<int>();
		 playerHose.extendInterval = (*config).at("HoseSeg").at("extendInterval").as<float>();
		 registry.emplace<GAME::HoseWeapon>(player, playerHose);
	 }

	void LoadEnemyFromLayout(entt::registry& registry, char enemyType, Coordinates& coords)
	{
		std::shared_ptr<const GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

		auto enemy = registry.create();

		std::string enemyTypeStr(1, enemyType);
		std::string  enemyName = "Enemy" + enemyTypeStr;

		GAME::InitializeGameEntity(registry, enemy, enemyName);
		GAME::Enemy enemyComp;
		enemyComp.enemyType = enemyType - '0';
		enemyComp.killPoints = (*config).at(enemyName).at("killPoints").as<int>();
		registry.emplace<Coordinates>(enemy, coords);
		registry.emplace<GAME::Enemy>(enemy, enemyComp);
		GAME::InitializeEnemy(registry, enemy);
	}

	void SpawnLevelCounters(entt::registry& registry, int level)
	{
		float xValue = -43.0;

		for (int i = 0; i < level; i++)
		{
			auto levelCounter = registry.create();
			GAME::Transform counterTrans;
			GMatrix::IdentityF(counterTrans.objectTransform);
			counterTrans.objectTransform.row4 = { xValue,0,32.5f,1 };
			InitializeGameEntity(registry, levelCounter, "SpacePlant", counterTrans);
			registry.emplace<GAME::LevelCounter>(levelCounter);

			xValue += 4.0;
		}

	}

	void SpawnEnemies(entt::registry& registry)
	{
		auto& enemyView = registry.view<Enemy, Coordinates, Transform>();

		for (auto enemy : enemyView)
		{
			Transform& trans = registry.get<Transform>(enemy);
			Coordinates coords = registry.get<Coordinates>(enemy);

			trans.objectTransform.row4 = CoordinatesToWorldPosition(registry, coords.row, coords.column);

			registry.remove<Coordinates>(enemy);
		}
	}


	CONNECT_COMPONENT_LOGIC() {

		registry.on_update<GAME::GameManager>().connect<Update_GameManager>();

	}

}
