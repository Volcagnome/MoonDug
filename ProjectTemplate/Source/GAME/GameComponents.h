
#ifndef GAME_COMPONENTS_H_
#define GAME_COMPONENTS_H_
#include "../../gateware-main/Gateware.h"

namespace GAME
{
	///*** Tags ***///
	struct Player {};
	struct Enemy {};
	struct Bullet {};
	struct Collidable {};
	struct Tile {};
	struct Obstacle {};
	struct ToDestroy {};
	struct GameOver {};
	struct GameManager {};
	struct FollowPlayer{};

	///*** Components ***///
	struct Transform { GW::MATH::GMATRIXF	objectTransform;};
	struct Firing { float cooldown;};
	struct Invul { float cooldown; };
	struct Velocity { GW::MATH::GVECTORF velocity;};
	struct Health { int hp;};
	struct Shatters 
	{ 
		int initialShatterCount; 
		int shatterAmount; 
		float shatterScale;
	};
	
	
	void InitializeGameEntity(entt::registry& registry, entt::entity& entity, std::string entityName);
	void InitializeGameEntity(entt::registry& registry, entt::entity& entity, std::string entityName, const Transform transform);
	void InitializeEntityVelocity(entt::registry& registry, entt::entity& entity, std::string entityName);
	void InitializeEnemy(entt::registry& registry, entt::entity& enemy);

}// namespace GAME
#endif // !GAME_COMPONENTS_H_