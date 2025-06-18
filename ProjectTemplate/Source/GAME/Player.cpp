#include "GameComponents.h"
#include "GameManager.h"
#include "../DRAW/DrawComponents.h"
#include <numbers>
#include "../CCL.h"
#include "../../entt-3.13.1/single_include/entt/entt.hpp"
#include "../UTIL/Utilities.h" 


namespace GAME
{
	void Update_Player(entt::registry& registry, entt::entity player);
	void UpdatePlayerMovement(entt::registry& registry, entt::entity& player, HoseWeapon& hoseWeapon, UTIL::Input input, double deltaTime);
	bool WillPlayerCollide(entt::registry& registry, entt::entity playerEntity, const GW::MATH::GVECTORF& predictedPos);
	void ExtendHose(entt::registry& registry, entt::entity player);
	void RetractHose(entt::registry& registry, entt::entity player);
	void UpdateHoseWeapon(entt::registry& registry, entt::entity player, double deltaTime);
	void AttachedHoseAttack(entt::registry& registry, HoseWeapon& hoseWeapon, entt::entity player);

		void Update_Player(entt::registry& registry, entt::entity player)
		{
			//Get utility components
			auto& transform = registry.get<GAME::Transform>(player);
			auto& input = registry.ctx().get<UTIL::Input>();
			auto& deltaTime = registry.ctx().get<UTIL::DeltaTime>().dtSec;
			auto& hoseWeapon = registry.get<HoseWeapon>(player);

			std::shared_ptr<GameConfig> config = registry.ctx().get<UTIL::Config>().gameConfig;

			//Player Movement
			UpdatePlayerMovement(registry, player, hoseWeapon, input, deltaTime);

			//Player attack
			bool canFire = true;

			//If player has a Firing component, if timer is at or below zero, removes it and allows player to fire. 
			// Otherwise decrements timer.
			if (registry.try_get<GAME::Firing>(player))
			{
				Firing& playerFiringState = registry.get<Firing>(player);

				if (playerFiringState.cooldown <= 0)
				{
					registry.remove<Firing>(player);
				}

				if (playerFiringState.cooldown > 0)
				{
					playerFiringState.cooldown -= deltaTime;
					canFire = false;
				}
			}


			//Gets attack input
			float Space_KeyState = 0;
			input.immediateInput.GetState(G_KEY_SPACE, Space_KeyState);

			//If attack key is pressed and hose is not at max length and there is no enemy attached
			if (Space_KeyState == 1 && hoseWeapon.currentLength < hoseWeapon.maxLength && hoseWeapon.attachedEnemy == entt::null)
			{
				//If hose not already extending, starts hose extention
				if (!registry.all_of<HoseExtRet>(player))
				{
					HoseExtRet newExt;
					newExt.segmentCooldown = hoseWeapon.extendInterval;
					newExt.isExtending = true;
					registry.emplace_or_replace<HoseExtRet>(player, newExt);
				}


			}//If attack is not on cooldown and fire button is pressed and an enemy is attached, inflates attached enemy
			else if (canFire && Space_KeyState == 1 && hoseWeapon.attachedEnemy != entt::null)
				AttachedHoseAttack(registry, hoseWeapon, player);	
					
			UpdateHoseWeapon(registry, player, deltaTime);

				//input.immediateInput.GetState(G_KEY_LEFT, Left_KeyState);
				//input.immediateInput.GetState(G_KEY_UP, Up_KeyState);
				//input.immediateInput.GetState(G_KEY_RIGHT, Right_KeyState);
				//input.immediateInput.GetState(G_KEY_DOWN, Down_KeyState);

				////If any of the firing keys are pressed
				//if (Left_KeyState == 1 || Up_KeyState == 1 || Right_KeyState == 1 || Down_KeyState == 1)
				//{
				//	Transform playerPos = registry.get<Transform>(entity);

				//	//Creates a new bullet and emplaces Bullet tag
				//	auto bullet = registry.create();
				//	InitializeGameEntity(registry, bullet, "Bullet", playerPos);
				//	registry.emplace<GAME::Bullet>(bullet);

				//	//Calculate direction to fire bullet based on input
				//	float dirX = Right_KeyState - Left_KeyState;
				//	float dirZ = Up_KeyState - Down_KeyState;

				//	//Normalize direction of bullet
				//	float magnitude = sqrt(dirX * dirX + dirZ * dirZ);
				//	if (magnitude > 0)
				//	{
				//		dirX /= magnitude;
				//		dirZ /= magnitude;
				//	}

				//	//Create new Velocity component and scale vector based on speed
				//	GAME::Velocity newVelocity;
				//	float bulletSpeed = (*config).at("Bullet").at("speed").as<float>();
				//	newVelocity.velocity = { dirX * bulletSpeed, 0.0f, dirZ * bulletSpeed };
				//	registry.emplace<GAME::Velocity>(bullet, newVelocity);

				//	//Add firing component to player to initiate firing cooldown
				//	Firing newFiringState;
				//	newFiringState.cooldown = (*config).at("Player").at("firerate").as<float>();
				//	registry.emplace<Firing>(entity, newFiringState);
				//}

				//Track player invulnerability period
				if (registry.try_get<GAME::Invul>(player))
				{
					Invul& invulPeriod = registry.get<Invul>(player);

					if (invulPeriod.cooldown <= 0)
					{
						registry.remove<Invul>(player);
					}

					if (invulPeriod.cooldown > 0)
					{
						invulPeriod.cooldown -= deltaTime;
					}
				}
		}

		void UpdatePlayerMovement(entt::registry& registry, entt::entity& player, HoseWeapon& hoseWeapon, UTIL::Input input, double deltaTime)
		{
			Player playerComp = registry.get<Player>(player);
			Transform& transform = registry.get<Transform>(player);

			//set player speed
			float speed = playerComp.speed;


			//declare input variables
			float W_KeyState = 0, S_KeyState = 0, A_KeyState = 0, D_KeyState = 0, deltaZ = 0, deltaX = 0;
			float Left_KeyState = 0, Up_KeyState = 0, Right_KeyState = 0, Down_KeyState = 0;

			//Get input
			input.immediateInput.GetState(G_KEY_W, W_KeyState);
			input.immediateInput.GetState(G_KEY_S, S_KeyState);
			input.immediateInput.GetState(G_KEY_D, D_KeyState);
			input.immediateInput.GetState(G_KEY_A, A_KeyState);
	

			//Calculate movement based on input
			deltaZ = W_KeyState - S_KeyState;
			deltaX = D_KeyState - A_KeyState;

			if (deltaZ != 0)
				deltaX = 0;
			else if (deltaX != 0)
				deltaZ = 0;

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
				if (!WillPlayerCollide(registry, player, predictedPos))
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

				if (hoseWeapon.currentLength > 0)
				{
					for (auto seg : hoseWeapon.hoseSegs)
						registry.emplace_or_replace<ToDestroy>(seg);
				
					hoseWeapon.hoseSegs.clear();
					hoseWeapon.currentLength = 0;
				}

				if (registry.all_of<HoseExtRet>(player))
					registry.remove<HoseExtRet>(player);

				if (hoseWeapon.attachedEnemy != entt::null)
				{
					registry.remove<HoseAttached>(hoseWeapon.attachedEnemy);
					hoseWeapon.attachedEnemy = entt::null;
				}
			}
		}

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

		//Adds one segment to the hose
		void ExtendHose(entt::registry& registry, entt::entity player)
		{
			//Get hose data and player transform
			auto& hose = registry.get<HoseWeapon>(player);
			auto& playerTransform = registry.get<Transform>(player);

			//Calculate forward vector
			GW::MATH::GVECTORF forward = {
				playerTransform.objectTransform.row3.x,
				playerTransform.objectTransform.row3.y,
				playerTransform.objectTransform.row3.z,
				0.0f
			};

			//Normalize forward vector
			float length = std::sqrt(forward.x * forward.x + forward.y * forward.y + forward.z * forward.z);
			if (length != 0.0f)
			{
				forward.x /= length;
				forward.y /= length;
				forward.z /= length;
			}

			// Determine base position: last segment or player
			GW::MATH::GVECTORF basePos;
			GW::MATH::GMATRIXF baseMatrix;

			float offset = 1.0f;

			//Initializes basePos and baseMatrix to the current end segment or to the player if no segments exist
			if (!hose.hoseSegs.empty())
			{
				auto lastSeg = hose.hoseSegs.back();
				const auto& lastTrans = registry.get<Transform>(lastSeg);
				basePos = lastTrans.objectTransform.row4;
				baseMatrix = lastTrans.objectTransform;
			}
			else
			{
				basePos = playerTransform.objectTransform.row4;
				baseMatrix = playerTransform.objectTransform;
				offset = 3.5f;
			}

			//Calculates new segment position
			GW::MATH::GVECTORF newPos = { basePos.x + forward.x * offset, basePos.y + forward.y * offset, basePos.z + forward.z * offset, 1.0f };

			//Copies base transform and assign new position
			GW::MATH::GMATRIXF hoseMatrix = baseMatrix;
			hoseMatrix.row4 = newPos;

			Transform hoseTransform;
			hoseTransform.objectTransform = hoseMatrix;

			//Creates and initializes the new hose segment
			auto hoseSegment = registry.create();
			InitializeGameEntity(registry, hoseSegment, "HoseSeg", hoseTransform);

			//Adds HoseEnd component to new segment
			registry.emplace<HoseEnd>(hoseSegment);

			//If other hose segments exist, removes HoseEnd component from previous segment
			if (!hose.hoseSegs.empty())
				registry.remove<HoseEnd>(hose.hoseSegs.back());

			//Pushes new segment to the segment vector within the HoseWeapon component and increments segment count
			hose.hoseSegs.push_back(hoseSegment);
			hose.currentLength++;
		}

		//Removes one segment from the hose
		void RetractHose(entt::registry& registry, entt::entity player)
		{
			HoseWeapon& hose = registry.get<HoseWeapon>(player);

			registry.emplace_or_replace<ToDestroy>(hose.hoseSegs.back());
			hose.hoseSegs.pop_back();
			hose.currentLength--;

			//If more hose segments exist, marks the new end as HoseEnd
			if (!hose.hoseSegs.empty())
				registry.emplace<HoseEnd>(hose.hoseSegs.back());
		}

		void UpdateHoseWeapon(entt::registry& registry, entt::entity player, double deltaTime)
		{
			//Update Player Hose extension/retraction
			auto hoseView = registry.view<HoseExtRet, HoseWeapon>();
			for (auto player : hoseView)
			{
				HoseExtRet& ext = registry.get<HoseExtRet>(player);
				HoseWeapon& weap = registry.get<HoseWeapon>(player);

				//Decrements hose extension/retraction cooldown
				ext.segmentCooldown -= deltaTime;

				//if hose has reached max length, start retraction
				if (weap.currentLength >= weap.maxLength)
					ext.isExtending = false;

				//If cooldown has expired, hose is not at max length and is currently extending, adds a segment and restarts cooldown
				if (ext.segmentCooldown <= 0 && weap.currentLength < weap.maxLength && ext.isExtending)
				{
					ExtendHose(registry, player);
					ext.segmentCooldown = weap.extendInterval;
				}
				//If cooldown has expired, hose length is not 0 and hose is currently retracting, removes segment and restarts cooldown
				else if (ext.segmentCooldown <= 0 && weap.currentLength > 0 && !ext.isExtending)
				{
					RetractHose(registry, player);
					ext.segmentCooldown = weap.extendInterval;
				}

				//If current length has reached 0, removes cooldown component
				if (weap.currentLength <= 0 && !ext.isExtending)
					registry.remove<HoseExtRet>(player);
			}
		}

		void AttachedHoseAttack(entt::registry& registry, HoseWeapon& hoseWeapon, entt::entity player)
		{
			//Increases enemy inflation by one level and calls fuction to update model
			Inflation& infl = registry.get<Inflation>(hoseWeapon.attachedEnemy);
			infl.inflationLevel++;

			//If inflation level is above max destroy enemy, resets hose and exits function. 
			// Otherwise updates enemy model and resets attack cooldown
			if (infl.inflationLevel > infl.maxInflation)
			{
				KillEnemy(registry, hoseWeapon.attachedEnemy);

				hoseWeapon.attachedEnemy = entt::null;

				//Retracts hose
				HoseExtRet ret;
				ret.isExtending = false;
				registry.emplace<HoseExtRet>(player, ret);

				return;
			}
			else
				ChangeEnemyInflationModel(registry, hoseWeapon.attachedEnemy);

			//Add firing component to player to initiate attack cooldown
			Player playerComp = registry.get<Player>(player);
			Firing newFiringState;
			newFiringState.cooldown = playerComp.attackCooldown;
			registry.emplace<Firing>(player, newFiringState);
		}

	CONNECT_COMPONENT_LOGIC() {

		registry.on_update<GAME::Player>().connect<Update_Player>();
	}
}