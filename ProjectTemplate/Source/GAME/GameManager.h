#pragma once
#include "Pathfinding.h"

namespace GAME
{
	using namespace GW::MATH;

	State GetGameState(entt::registry& registry);
	void SetGameState(entt::registry& registry, State newState);
	void CheckGameOverState(entt::registry& registry, entt::entity& gameManager);
	void UpdateDropRocks(entt::registry& registry, double deltaTime);
	void UpdateMovingNonPlayerEntities(entt::registry& registry, double deltaTime);
	void UpdateTransformEntities(entt::registry& registry);
	void AddScore(entt::registry& registry, int points);
	void CancelHose(entt::registry& registry);
	void UpdateLifetimeSystem(entt::registry& registry, float deltaTime);
	void RecordHighScore(entt::registry& registry);
	void Reset(entt::registry& registry);
	void KillEnemy(entt::registry& registry, entt::entity& enemy);
	void SpawnCheeseIfReady(entt::registry&);

	//Collision checks
	std::unordered_map<entt::entity, TransformedCollider> CreateColliderMap(entt::registry& registry);
	void CheckCollisions_EnemyVSPlayer(entt::registry& registry,
		entt::view<entt::get_t<Enemy, Collidable>>& enemies,
		entt::view<entt::get_t<Player, Collidable>>& players,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap);
	void CheckCollisions_BulletVSPlayer(entt::registry& registry,
		entt::view<entt::get_t<Bullet, Collidable>>& bullets,
		entt::view<entt::get_t<Player, Collidable>>& players,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap);
	void CheckCollisions_PlayerVSTile(entt::registry& registry,
		entt::view<entt::get_t<Player, Collidable>>& players,
		entt::view<entt::get_t<Tile, Collidable>>& tiles,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap, bool digSoundPlayed);
	void CheckCollisions_BulletVSTile(entt::registry& registry,
		entt::view<entt::get_t<Bullet, Collidable>>& bullets,
		entt::view<entt::get_t<Tile, Collidable>>& tiles,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap);
	void CheckCollisions_PlayerVSCheese(entt::registry& registry,
		entt::view<entt::get_t<Player, Collidable>>& players,
		entt::view<entt::get_t<Cheese, Collidable>>& cheeses,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap);
	void CheckCollisions_EnemyVSRock(entt::registry& registry,
		entt::view<entt::get_t<Enemy, Collidable>>& enemies,
		entt::view<entt::get_t<DropRock, Collidable>>& dropRocks,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap);
	void CheckCollisions_PlayerVSRock(entt::registry& registry,
		entt::view<entt::get_t<Player, Collidable>>& players,
		entt::view<entt::get_t<DropRock, Collidable>>& dropRocks,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap);
	void CheckCollisions_EnemyVSHoseEnd(entt::registry& registry,
		entt::view<entt::get_t<Enemy, Collidable>>& enemies,
		entt::view<entt::get_t<HoseEnd, Collidable>>& hoseEnds,
		std::unordered_map<entt::entity, TransformedCollider>& colliderMap);

	//Rock
	void RockWiggle(entt::registry& registry, entt::entity& rock, double deltaTime);
	void RockFall(entt::registry& registry, entt::entity& rock);

	//Sound Effects
	void InitDigSounds();
	void CleanupDigSounds();
	void PlayDigSound();
}
	

