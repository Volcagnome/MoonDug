#include "GameComponents.h"
#include <numbers>
#include "../CCL.h"
#include "../../entt-3.13.1/single_include/entt/entt.hpp"
#include "../UTIL/Utilities.h" 


namespace GAME
{
	void Update_Player(entt::registry& registry, entt::entity entity)
	{
		//Get utility components
		auto& transform = registry.get<GAME::Transform>(entity);
		auto& input = registry.ctx().get<UTIL::Input>();
		auto& deltaTime = registry.ctx().get<UTIL::DeltaTime>().dtSec;
		std::shared_ptr<GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

	//Player Movement

		//set player speed
		float speed = (*config).at("Player").at("speed").as<float>();

		//declare input variables
		float W_KeyState, S_KeyState, A_KeyState, D_KeyState, deltaZ, deltaX = 0;
		float Left_KeyState, Up_KeyState, Right_KeyState, Down_KeyState = 0;

		//Get input
		input.immediateInput.GetState(G_KEY_W, W_KeyState);
		input.immediateInput.GetState(G_KEY_S, S_KeyState);
		input.immediateInput.GetState(G_KEY_D, D_KeyState);
		input.immediateInput.GetState(G_KEY_A, A_KeyState);

		//Calculate movement based on input
		deltaZ = W_KeyState - S_KeyState;
		deltaX = D_KeyState - A_KeyState;

		

		//Get movement vector magnitude
		float magnitude = sqrt(deltaX * deltaX + deltaZ * deltaZ);

		//Normalize movement vector and apply movement to player transform
		if (magnitude > 0)
		{
			deltaX /= magnitude;
			deltaZ /= magnitude;

			transform.objectTransform.row4.x += deltaX * speed * deltaTime;
			transform.objectTransform.row4.z += deltaZ * speed * deltaTime;


			// Changes player model orientation based on input
			float angle = 0.0f;

			if (fabs(deltaZ) > fabs(deltaX))
			{
				if (deltaZ > 0)
					angle = 0.0f;             // forward
				else
					angle = 180.0f;           // backward
			}
			else
			{
				if (deltaX > 0)
					angle = 90.0f;            // right
				else
				{
					angle = 270.0f;           // left

				}
			}
			
			float radians = angle * (3.14159 / 180.0f);

			transform.objectTransform.row1 = { cos(radians), 0, -sin(radians), 0 };
			transform.objectTransform.row2 = { 0, 1, 0, 0 };
			transform.objectTransform.row3 = { sin(radians), 0, cos(radians), 0 };
		}
		

	//Player attack

		bool canFire = true;

		//If player has a Firing component, if timer is at or below zero, removes it and allows player to fire. Otherwise decrements timer.
		if (registry.try_get<GAME::Firing>(entity))
		{
			Firing& playerFiringState = registry.get<Firing>(entity);

			if (playerFiringState.cooldown <= 0)
			{
				registry.remove<Firing>(entity);
			}

			if (playerFiringState.cooldown > 0)
			{
				playerFiringState.cooldown -= deltaTime;
				canFire = false;
			}
		}

		//If player can fire (has no Firing component), gets firing input, instantiates a bullet in the correct direction and adds a Firing component.
		if(canFire)
		{
			input.immediateInput.GetState(G_KEY_LEFT, Left_KeyState);
			input.immediateInput.GetState(G_KEY_UP, Up_KeyState);
			input.immediateInput.GetState(G_KEY_RIGHT, Right_KeyState);
			input.immediateInput.GetState(G_KEY_DOWN, Down_KeyState);

			//If any of the firing keys are pressed
			if (Left_KeyState == 1 || Up_KeyState == 1 || Right_KeyState == 1 || Down_KeyState == 1)
			{
				Transform playerPos = registry.get<Transform>(entity);

				//Creates a new bullet and emplaces Bullet tag
				auto bullet = registry.create();
				InitializeGameEntity(registry, bullet, "Bullet", playerPos);
				registry.emplace<GAME::Bullet>(bullet);

				//Calculate direction to fire bullet based on input
				float dirX = Right_KeyState - Left_KeyState;
				float dirZ = Up_KeyState - Down_KeyState;

				//Normalize direction of bullet
				float magnitude = sqrt(dirX * dirX + dirZ * dirZ);
				if (magnitude > 0)
				{
					dirX /= magnitude;
					dirZ /= magnitude;
				}

				//Create new Velocity component and scale vector based on speed
				GAME::Velocity newVelocity;
				float bulletSpeed = (*config).at("Bullet").at("speed").as<float>();
				newVelocity.velocity = { dirX * bulletSpeed, 0.0f, dirZ * bulletSpeed };
				registry.emplace<GAME::Velocity>(bullet, newVelocity);

				//Add firing component to player to initiate firing cooldown
				Firing newFiringState;
				newFiringState.cooldown = (*config).at("Player").at("firerate").as<float>();
				registry.emplace<Firing>(entity,newFiringState);
			}
		}

	
		//Track player invulnerability period

		if (registry.try_get<GAME::Invul>(entity))
		{
			Invul& invulPeriod = registry.get<Invul>(entity);

			if (invulPeriod.cooldown <= 0)
			{
				registry.remove<Invul>(entity);
			}

			if (invulPeriod.cooldown > 0)
			{
				invulPeriod.cooldown -= deltaTime;
			}
		}
	}

	CONNECT_COMPONENT_LOGIC() {

		registry.on_update<GAME::Player>().connect<Update_Player>();

	}
}