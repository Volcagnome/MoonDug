#include "Enemy.h"
#include "GameComponents.h"
#include "Pathfinding.h"
#include "../UTIL/Utilities.h"

namespace GAME
{
	void UpdateEnemyGhostState(entt::registry& registry, double deltaTime)
	{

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
	}

	//Destroys enemy and replaces with another with updated model (used for inflation and deflation)
	void ChangeEnemyInflationModel(entt::registry& registry, entt::entity entity)
	{
		//Gets Inflation component
		Inflation& infl = registry.get<Inflation>(entity);

		//Get's enemy's transform and Enemy component
		Transform& trans = registry.get<Transform>(entity);
		Enemy enemy = registry.get<Enemy>(entity);

		std::string name = "";

		//Concatenates correct ini entry using enemy type and inflation level
		if (infl.inflationLevel > 0)
			name = "Enemy" + std::to_string(enemy.enemyType) + "_" + std::to_string(infl.inflationLevel);
		else
			name = "Enemy" + std::to_string(enemy.enemyType);

		InitializeGameEntity(registry, entity, name, trans);

		//If enemy's inflation is greater than 0 starts Deflation cooldown
		if (infl.inflationLevel > 0)
		{
			Deflate def;
			def.cooldown = infl.deflationCooldown;
			registry.emplace_or_replace<Deflate>(entity, def);
		}
		else if (infl.inflationLevel <= 0 && registry.all_of<Deflate>(entity))
			registry.remove<Deflate>(entity);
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
		InitializeGameEntity(registry, entity, name, trans);
		//InitializeEnemy(registry, newEnemy);

		if (!ghostComp.hasGhostModel)
			registry.remove<Ghost>(entity);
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



			if (firingState.cooldown > 0 || enemyComp.isGhosting || enemyComp.isSquished)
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

	void UpdateEnemyFiring(entt::registry& registry)
	{
		auto enemyView = registry.view<GAME::Enemy, GAME::Transform>();

		// Get the player entity
		auto playerView = registry.view<GAME::Player, GAME::Transform>();
		if (playerView.begin() == playerView.end()) return;

		auto player = *playerView.begin();

		for (auto enemy : enemyView)
		{
			Enemy enemyComp = registry.get<Enemy>(enemy);

			if (!enemyComp.isGhosting && enemyComp.enemyType == 1)
				HandleEnemyFiring(registry, enemy, player);
		}

	}

	void UpdateInflatedEnemies(entt::registry& registry, double deltaTime)
	{
		//Update inflated enemies
		auto inflatedView = registry.view<GAME::Deflate>();
		for (auto infEnemy : inflatedView)
		{
			Deflate& def = registry.get<Deflate>(infEnemy);
			Inflation& inf = registry.get<Inflation>(infEnemy);
			Enemy enemyComp = registry.get<Enemy>(infEnemy);

			if (enemyComp.isSquished)
				continue;

			def.cooldown -= deltaTime;

			if (def.cooldown <= 0.0f)
			{
				inf.inflationLevel -= 1;
				ChangeEnemyInflationModel(registry, infEnemy);
			}
		}
	}
}