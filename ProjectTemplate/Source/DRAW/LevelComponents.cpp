#include "DrawComponents.h"
#include "../GAME/GameComponents.h"
#include "../CCL.h"

namespace DRAW
{
	void Construct_CPULevel(entt::registry& registry, entt::entity entity)
	{
		auto& cpuLevel = registry.get<CPULevel>(entity);

		GW::SYSTEM::GLog log;
		log.Create("levelLog");
		log.EnableConsoleLogging(true);

		bool result = cpuLevel.levelData.LoadLevel(cpuLevel.levelFile.c_str(), cpuLevel.modelFolder.c_str(), log);
	}

	void Construct_GPULevel(entt::registry& registry, entt::entity entity)
	{

		if (auto* cpuLevel = registry.try_get<CPULevel>(entity))
		{
			Level_Data& levelData = cpuLevel->levelData;

			registry.emplace<VulkanVertexBuffer>(entity, VulkanVertexBuffer{});
			registry.emplace<std::vector<H2B::VERTEX>>(entity, levelData.levelVertices);

			registry.emplace<VulkanIndexBuffer>(entity, VulkanIndexBuffer{});
			registry.emplace<std::vector<unsigned>>(entity, levelData.levelIndices);
			
			registry.patch<VulkanVertexBuffer>(entity);
			registry.patch<VulkanIndexBuffer>(entity);

			
			registry.ctx().emplace<ModelManager>();
			auto& modelManager = registry.ctx().get<ModelManager>();
		

			for (auto& blenderObject : levelData.blenderObjects)
			{
				auto& model = levelData.levelModels[blenderObject.modelIndex];

				MeshCollection collection;
				collection.collider = levelData.levelColliders[model.colliderIndex];
				
				for (int i = 0; i < model.meshCount; i++)
				{
					auto& mesh = levelData.levelMeshes[model.meshStart + i];

					GeometryData geoData;
					geoData.vertexStart = model.vertexStart;
					geoData.indexCount = mesh.drawInfo.indexCount;
					geoData.indexStart = model.indexStart + mesh.drawInfo.indexOffset;

					entt::entity meshEntity = registry.create();

					GPUInstance gpuInstance;
					gpuInstance.transform = levelData.levelTransforms[blenderObject.transformIndex];
					gpuInstance.matData = levelData.levelMaterials[model.materialStart + mesh.materialIndex].attrib;

					registry.emplace<GPUInstance>(meshEntity, gpuInstance);
					registry.emplace<GeometryData>(meshEntity, geoData);

					if (model.isDynamic)
					{
						registry.emplace<DoNotRender>(meshEntity);
						collection.entityList.push_back(meshEntity);
					}

				}

				if(model.isDynamic)
					modelManager.modelData.insert(std::make_pair(blenderObject.blendername, collection));

				if (model.isCollidable)
				{
					auto newCollidable = registry.create();
					registry.emplace<GAME::Collidable>(newCollidable);
					registry.emplace<DRAW::MeshCollection>(newCollidable, collection);
					GAME::Transform collidableTransform;
					collidableTransform.objectTransform = levelData.levelTransforms[blenderObject.transformIndex];
					registry.emplace<GAME::Transform>(newCollidable, collidableTransform);
					if (!model.isDynamic)
					{
						registry.emplace<GAME::Obstacle>(newCollidable);
					}
				}
			}

		}
	}

	void Destroy_MeshCollection(entt::registry& registry, entt::entity entity)
	{
		auto& meshCollection = registry.get<MeshCollection>(entity);
		for (auto meshEntity : meshCollection.entityList) 
		{
			if (registry.valid(meshEntity)) {
				registry.destroy(meshEntity);
			}
		}
	}

	CONNECT_COMPONENT_LOGIC() {
		// register the Window component's logic
		registry.on_construct<CPULevel>().connect<Construct_CPULevel>();
		registry.on_construct<GPULevel>().connect<Construct_GPULevel>();
		registry.on_destroy<MeshCollection>().connect<Destroy_MeshCollection>();
	}
}