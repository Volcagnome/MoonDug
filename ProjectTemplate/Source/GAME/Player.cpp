#include "GameComponents.h"
#include "../DRAW/DrawComponents.h"
#include <numbers>
#include "../CCL.h"
#include "../../entt-3.13.1/single_include/entt/entt.hpp"
#include "../UTIL/Utilities.h" 


namespace GAME
{
		//Checks if movement from input would cause collision with obstacle.
		bool WillPlayerCollide(entt::registry& registry, entt::entity playerEntity, const GW::MATH::GVECTORF& predictedPos)
		{
			using namespace GW::MATH;

			//Gets player's current transform and collider
			auto& playerTrans = registry.get<GAME::Transform>(playerEntity).objectTransform;
			auto playerCollider = registry.get<DRAW::MeshCollection>(playerEntity).collider;

			//Creates a new transform for the predicted position
			GMATRIXF predictedTrans = playerTrans;
			predictedTrans.row4.x = predictedPos.x;
			predictedTrans.row4.y = predictedPos.y;
			predictedTrans.row4.z = predictedPos.z;

			//Scales player collider extents by predictedTrans scale
			GVECTORF playerScaleVec;
			GMatrix::GetScaleF(predictedTrans, playerScaleVec);

			playerCollider.extent.x *= playerScaleVec.x;
			playerCollider.extent.y *= playerScaleVec.y;
			playerCollider.extent.z *= playerScaleVec.z;

			//Transforms collider centerr to world space using predictedTrans
			GMatrix::VectorXMatrixF(predictedTrans, playerCollider.center, playerCollider.center);

			//Rotates collider orientation by predictedTrans rotation
			GQUATERNIONF playerQuat;
			GQuaternion::SetByMatrixF(predictedTrans, playerQuat);
			GQuaternion::MultiplyQuaternionF(playerCollider.rotation, playerQuat, playerCollider.rotation);

			//Iterates over all obstacles with Transform and Obstacle components
			auto obstacleView = registry.view<GAME::Transform, DRAW::MeshCollection, Obstacle>();
			for (auto obstacleEntity : obstacleView)
			{
				auto& obstacleTrans = registry.get<GAME::Transform>(obstacleEntity).objectTransform;
				auto obstacleCollider = registry.get<DRAW::MeshCollection>(obstacleEntity).collider;

				//Scales obstacle collider extents by obstacleTrans scale
				GVECTORF obstacleScaleVec;
				GMatrix::GetScaleF(obstacleTrans, obstacleScaleVec);

				obstacleCollider.extent.x *= obstacleScaleVec.x;
				obstacleCollider.extent.y *= obstacleScaleVec.y;
				obstacleCollider.extent.z *= obstacleScaleVec.z;

				//Transforms collider center to world space
				GMatrix::VectorXMatrixF(obstacleTrans, obstacleCollider.center, obstacleCollider.center);

				//Rotates collider orientation by obstacleTrans rotation
				GQUATERNIONF obstacleQuat;
				GQuaternion::SetByMatrixF(obstacleTrans, obstacleQuat);
				GQuaternion::MultiplyQuaternionF(obstacleCollider.rotation, obstacleQuat, obstacleCollider.rotation);

				//Checks collision
				GCollision::GCollisionCheck result;
				GCollision::TestOBBToOBBF(playerCollider, obstacleCollider, result);

				if (result == GCollision::GCollisionCheck::COLLISION)
				{
					//Collision detected, return true
					return true;
				}
			}

			//No collision detected, return false
			return false;
		}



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
			float W_KeyState = 0, S_KeyState = 0, A_KeyState = 0, D_KeyState = 0, deltaZ = 0, deltaX = 0;
			float Left_KeyState = 0, Up_KeyState = 0, Right_KeyState = 0, Down_KeyState = 0;
			float Space_KeyState = 0;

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

				float predictedX = transform.objectTransform.row4.x + deltaX * speed * deltaTime;
				float predictedZ = transform.objectTransform.row4.z + deltaZ * speed * deltaTime;
				GW::MATH::GVECTORF predictedPos{ predictedX, transform.objectTransform.row4.y, predictedZ, 1.0f };

				//Checks if applying input would cause collision with an obstacle, if so does not apply movement
				if (!WillPlayerCollide(registry, entity, predictedPos))
				{
					transform.objectTransform.row4.x += deltaX * speed * deltaTime;
					transform.objectTransform.row4.z += deltaZ * speed * deltaTime;
				}


				//Changes player model orientation based on input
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
						angle = 270.0f;           // left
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
			if (canFire)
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
					registry.emplace<Firing>(entity, newFiringState);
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
		}

	CONNECT_COMPONENT_LOGIC() {

		registry.on_update<GAME::Player>().connect<Update_Player>();
	}
}