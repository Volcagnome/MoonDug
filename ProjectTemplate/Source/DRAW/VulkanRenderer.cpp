#include "DrawComponents.h"
#include "../CCL.h"
// component dependencies
#include "./Utility/FileIntoString.h"
#include "imgui_impl_vulkan.h"

#include "shaderc/shaderc.h" // needed for compiling shaders at runtime
#ifdef _WIN32 // must use MT platform DLL libraries on windows
#pragma comment(lib, "shaderc_combined.lib") 
#endif
#include <imgui_impl_win32.h>
#include "imGUI_Custom.h"
#include "../UTIL/Utilities.h"
#include "../GAME/GameStates.h"
#include "../GAME/GameComponents.h"
#include "../GAME/GameManager.h"

namespace DRAW
{
	//*** HELPER METHODS ***//

	void FeedMouseToImGui(UTIL::Input& input);

	VkViewport CreateViewportFromWindowDimensions(unsigned int windowWidth, unsigned int windowHeight)
	{
		VkViewport retval = {};
		retval.x = 0;
		retval.y = 0;
		retval.width = static_cast<float>(windowWidth);
		retval.height = static_cast<float>(windowHeight);
		retval.minDepth = 0;
		retval.maxDepth = 1;
		return retval;

	}

	VkRect2D CreateScissorFromWindowDimensions(unsigned int windowWidth, unsigned int windowHeight)
	{
		VkRect2D retval = {};
		retval.offset.x = 0;
		retval.offset.y = 0;
		retval.extent.width = windowWidth;
		retval.extent.height = windowHeight;
		return retval;
	}

	void InitializeDescriptors(entt::registry& registry, entt::entity entity)
	{
		auto& vulkanRenderer = registry.get<VulkanRenderer>(entity);

		unsigned int frameCount;
		vulkanRenderer.vlkSurface.GetSwapchainImageCount(frameCount);
		vulkanRenderer.descriptorSets.resize(frameCount);

#pragma region Descriptor Layout
		VkDescriptorSetLayoutBinding layoutBinding[2] = {};
		layoutBinding[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		layoutBinding[0].descriptorCount = 1;
		layoutBinding[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
		layoutBinding[0].binding = 0;
		layoutBinding[0].pImmutableSamplers = nullptr;
		
		layoutBinding[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		layoutBinding[1].descriptorCount = 1;
		layoutBinding[1].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
		layoutBinding[1].binding = 1;
		layoutBinding[1].pImmutableSamplers = nullptr;

		VkDescriptorSetLayoutCreateInfo setCreateInfo = {};
		setCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
		setCreateInfo.bindingCount = 2;
		setCreateInfo.pBindings = layoutBinding;
		setCreateInfo.flags = 0;
		setCreateInfo.pNext = nullptr;
		vkCreateDescriptorSetLayout(vulkanRenderer.device, &setCreateInfo, nullptr, &vulkanRenderer.descriptorLayout);
#pragma endregion

#pragma region Descriptor Pool
		VkDescriptorPoolCreateInfo descriptorpool_create_info = {};
		descriptorpool_create_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
		VkDescriptorPoolSize descriptorpool_size[2] = {
			{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, frameCount },
			{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, frameCount }
		};
		descriptorpool_create_info.poolSizeCount = 2;
		descriptorpool_create_info.pPoolSizes = descriptorpool_size;
		descriptorpool_create_info.maxSets = frameCount;
		descriptorpool_create_info.flags = 0;
		descriptorpool_create_info.pNext = nullptr;
		vkCreateDescriptorPool(vulkanRenderer.device, &descriptorpool_create_info, nullptr, &vulkanRenderer.descriptorPool);
#pragma endregion

#pragma region Allocate Descriptor Sets
		VkDescriptorSetAllocateInfo allocateInfo = {};
		allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
		allocateInfo.descriptorSetCount = 1;
		allocateInfo.descriptorPool = vulkanRenderer.descriptorPool;
		allocateInfo.pSetLayouts = &vulkanRenderer.descriptorLayout;
		allocateInfo.pNext = nullptr;
		for (int i = 0; i < frameCount; i++)
		{
			vkAllocateDescriptorSets(vulkanRenderer.device, &allocateInfo, &vulkanRenderer.descriptorSets[i]);
		}
#pragma endregion

		// Add the 2 buffers, this will create the initial buffers so we can finish building our descriptor set
		auto& storageBuffer = registry.emplace<VulkanGPUInstanceBuffer>(entity,
			VulkanGPUInstanceBuffer{16}); // Start with a reasonable size of elements. The Buffer will grow if it needs to later
		auto& uniformBuffer = registry.emplace<VulkanUniformBuffer>(entity);

		 
		for (int i = 0; i < frameCount; i++)
		{
			
			VkDescriptorBufferInfo uniformBufferInfo = { uniformBuffer.buffer[i], 0, VK_WHOLE_SIZE};
			VkWriteDescriptorSet uniformWrite = {};
			uniformWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			uniformWrite.dstSet = vulkanRenderer.descriptorSets[i];
			uniformWrite.dstBinding = 0; // 0 For the uniform buffer
			uniformWrite.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
			uniformWrite.descriptorCount = 1;
			uniformWrite.pBufferInfo = &uniformBufferInfo;

			VkDescriptorBufferInfo storageBufferInfo = { storageBuffer.buffer[i], 0, VK_WHOLE_SIZE };
			VkWriteDescriptorSet storageWrite = {};
			storageWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			storageWrite.dstSet = vulkanRenderer.descriptorSets[i];
			storageWrite.dstBinding = 1; // 1 For the storage buffer
			storageWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
			storageWrite.descriptorCount = 1;
			storageWrite.pBufferInfo = &storageBufferInfo;

			VkWriteDescriptorSet descriptorWrites[] = { uniformWrite, storageWrite };
			vkUpdateDescriptorSets(vulkanRenderer.device, 2, descriptorWrites, 0, nullptr);
		}

	}

	void InitializeGraphicsPipeline(entt::registry& registry, entt::entity entity)
	{
		auto& vulkanRenderer = registry.get<VulkanRenderer>(entity);
		GW::SYSTEM::GWindow win = registry.get<GW::SYSTEM::GWindow>(entity);

		// Create Pipeline & Layout (Thanks Tiny!)
		VkPipelineShaderStageCreateInfo stage_create_info[2] = {};
		// Create Stage Info for Vertex Shader
		stage_create_info[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stage_create_info[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
		stage_create_info[0].module = vulkanRenderer.vertexShader;
		stage_create_info[0].pName = "main";

		// Create Stage Info for Fragment Shader
		stage_create_info[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stage_create_info[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
		stage_create_info[1].module = vulkanRenderer.fragmentShader;
		stage_create_info[1].pName = "main";

		VkPipelineInputAssemblyStateCreateInfo assembly_create_info = {};
		assembly_create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
		assembly_create_info.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		assembly_create_info.primitiveRestartEnable = false;

		VkVertexInputBindingDescription vertex_binding_description = {};
		vertex_binding_description.binding = 0;
		vertex_binding_description.stride = sizeof(H2B::VERTEX);
		vertex_binding_description.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

		VkVertexInputAttributeDescription vertex_attribute_description[3];
		vertex_attribute_description[0].binding = 0;
		vertex_attribute_description[0].location = 0;
		vertex_attribute_description[0].format = VK_FORMAT_R32G32B32_SFLOAT;
		vertex_attribute_description[0].offset = offsetof(H2B::VERTEX, pos);

		vertex_attribute_description[1].binding = 0;
		vertex_attribute_description[1].location = 1;
		vertex_attribute_description[1].format = VK_FORMAT_R32G32B32_SFLOAT;
		vertex_attribute_description[1].offset = offsetof(H2B::VERTEX, uvw);

		vertex_attribute_description[2].binding = 0;
		vertex_attribute_description[2].location = 2;
		vertex_attribute_description[2].format = VK_FORMAT_R32G32B32_SFLOAT;
		vertex_attribute_description[2].offset = offsetof(H2B::VERTEX, nrm);

		VkPipelineVertexInputStateCreateInfo input_vertex_info = {};
		input_vertex_info.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
		input_vertex_info.vertexBindingDescriptionCount = 1;
		input_vertex_info.pVertexBindingDescriptions = &vertex_binding_description;
		input_vertex_info.vertexAttributeDescriptionCount = 3;
		input_vertex_info.pVertexAttributeDescriptions = vertex_attribute_description;

		unsigned int windowWidth, windowHeight;
		win.GetClientWidth(windowWidth);
		win.GetClientHeight(windowHeight);
		VkViewport viewport = CreateViewportFromWindowDimensions(windowWidth, windowHeight);

		VkRect2D scissor = CreateScissorFromWindowDimensions(windowWidth, windowHeight);

		VkPipelineViewportStateCreateInfo viewport_create_info = {};
		viewport_create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
		viewport_create_info.viewportCount = 1;
		viewport_create_info.pViewports = &viewport;
		viewport_create_info.scissorCount = 1;
		viewport_create_info.pScissors = &scissor;

		VkPipelineRasterizationStateCreateInfo rasterization_create_info = {};
		rasterization_create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
		rasterization_create_info.rasterizerDiscardEnable = VK_FALSE;
		rasterization_create_info.polygonMode = VK_POLYGON_MODE_FILL;
		rasterization_create_info.lineWidth = 1.0f;
		rasterization_create_info.cullMode = VK_CULL_MODE_BACK_BIT;
		rasterization_create_info.frontFace = VK_FRONT_FACE_CLOCKWISE;
		rasterization_create_info.depthClampEnable = VK_FALSE;
		rasterization_create_info.depthBiasEnable = VK_FALSE;
		rasterization_create_info.depthBiasClamp = 0.0f;
		rasterization_create_info.depthBiasConstantFactor = 0.0f;
		rasterization_create_info.depthBiasSlopeFactor = 0.0f;

		VkPipelineMultisampleStateCreateInfo multisample_create_info = {};
		multisample_create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
		multisample_create_info.sampleShadingEnable = VK_FALSE;
		multisample_create_info.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
		multisample_create_info.minSampleShading = 1.0f;
		multisample_create_info.pSampleMask = VK_NULL_HANDLE;
		multisample_create_info.alphaToCoverageEnable = VK_FALSE;
		multisample_create_info.alphaToOneEnable = VK_FALSE;

		VkPipelineDepthStencilStateCreateInfo depth_stencil_create_info = {};
		depth_stencil_create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
		depth_stencil_create_info.depthTestEnable = VK_TRUE;
		depth_stencil_create_info.depthWriteEnable = VK_TRUE;
		depth_stencil_create_info.depthCompareOp = VK_COMPARE_OP_LESS;
		depth_stencil_create_info.depthBoundsTestEnable = VK_FALSE;
		depth_stencil_create_info.minDepthBounds = 0.0f;
		depth_stencil_create_info.maxDepthBounds = 1.0f;
		depth_stencil_create_info.stencilTestEnable = VK_FALSE;

		VkPipelineColorBlendAttachmentState color_blend_attachment_state = {};
		color_blend_attachment_state.colorWriteMask = 0xF;
		color_blend_attachment_state.blendEnable = VK_FALSE;
		color_blend_attachment_state.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR;
		color_blend_attachment_state.dstColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR;
		color_blend_attachment_state.colorBlendOp = VK_BLEND_OP_ADD;
		color_blend_attachment_state.srcAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		color_blend_attachment_state.dstAlphaBlendFactor = VK_BLEND_FACTOR_DST_ALPHA;
		color_blend_attachment_state.alphaBlendOp = VK_BLEND_OP_ADD;

		VkPipelineColorBlendStateCreateInfo color_blend_create_info = {};
		color_blend_create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
		color_blend_create_info.logicOpEnable = VK_FALSE;
		color_blend_create_info.logicOp = VK_LOGIC_OP_COPY;
		color_blend_create_info.attachmentCount = 1;
		color_blend_create_info.pAttachments = &color_blend_attachment_state;
		color_blend_create_info.blendConstants[0] = 0.0f;
		color_blend_create_info.blendConstants[1] = 0.0f;
		color_blend_create_info.blendConstants[2] = 0.0f;
		color_blend_create_info.blendConstants[3] = 0.0f;

		// Dynamic State 
		VkDynamicState dynamic_states[2] =
		{
			// By setting these we do not need to re-create the pipeline on Resize
			VK_DYNAMIC_STATE_VIEWPORT,
			VK_DYNAMIC_STATE_SCISSOR
		};
		VkPipelineDynamicStateCreateInfo dynamic_create_info = {};
		dynamic_create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
		dynamic_create_info.dynamicStateCount = 2;
		dynamic_create_info.pDynamicStates = dynamic_states;

		InitializeDescriptors(registry, entity);

		VkPipelineLayoutCreateInfo pipeline_layout_create_info = {};
		pipeline_layout_create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
		pipeline_layout_create_info.setLayoutCount = 1;
		pipeline_layout_create_info.pSetLayouts = &vulkanRenderer.descriptorLayout;
		pipeline_layout_create_info.pushConstantRangeCount = 0;
		pipeline_layout_create_info.pPushConstantRanges = nullptr;

		vkCreatePipelineLayout(vulkanRenderer.device, &pipeline_layout_create_info, nullptr, &vulkanRenderer.pipelineLayout);

		// Pipeline State... (FINALLY) 
		VkGraphicsPipelineCreateInfo pipeline_create_info = {};
		pipeline_create_info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
		pipeline_create_info.stageCount = 2;
		pipeline_create_info.pStages = stage_create_info;
		pipeline_create_info.pInputAssemblyState = &assembly_create_info;
		pipeline_create_info.pVertexInputState = &input_vertex_info;
		pipeline_create_info.pViewportState = &viewport_create_info;
		pipeline_create_info.pRasterizationState = &rasterization_create_info;
		pipeline_create_info.pMultisampleState = &multisample_create_info;
		pipeline_create_info.pDepthStencilState = &depth_stencil_create_info;
		pipeline_create_info.pColorBlendState = &color_blend_create_info;
		pipeline_create_info.pDynamicState = &dynamic_create_info;
		pipeline_create_info.layout = vulkanRenderer.pipelineLayout;
		pipeline_create_info.renderPass = vulkanRenderer.renderPass;
		pipeline_create_info.subpass = 0;
		pipeline_create_info.basePipelineHandle = VK_NULL_HANDLE;

		vkCreateGraphicsPipelines(vulkanRenderer.device, VK_NULL_HANDLE, 1, &pipeline_create_info, nullptr, &vulkanRenderer.pipeline);
	}

	void InitializeImGUI(DRAW::VulkanRenderer& renderer)
	{
		VkDescriptorPoolSize pool_sizes[] = 
		{
			{ VK_DESCRIPTOR_TYPE_SAMPLER, 1000 },
			{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1000 },
			{ VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1000 },
			{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1000 },
			{ VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1000 },
			{ VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1000 },
			{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1000 },
			{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1000 },
			{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1000 },
			{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1000 },
			{ VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 1000 }
		};

		VkDescriptorPoolCreateInfo pool_info{};
		pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
		pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
		pool_info.maxSets = 1000 * (uint32_t)std::size(pool_sizes);
		pool_info.poolSizeCount = (uint32_t)std::size(pool_sizes);
		pool_info.pPoolSizes = pool_sizes;

		if (vkCreateDescriptorPool(renderer.device, &pool_info, nullptr, &renderer.imguiDescriptorPool) != VK_SUCCESS)
		{
			std::cout << "Failed to create ImGui descriptor pool!" << std::endl;
			abort();
		}
	}

	VkCommandBuffer BeginSingleTimeCommands(VkDevice device, VkCommandPool commandPool)
	{
		VkCommandBufferAllocateInfo allocInfo{};
		allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
		allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		allocInfo.commandPool = commandPool;
		allocInfo.commandBufferCount = 1;

		VkCommandBuffer commandBuffer;
		vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer);

		VkCommandBufferBeginInfo beginInfo{};
		beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
		// VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT indicates the buffer will be submitted once and then reset
		beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

		vkBeginCommandBuffer(commandBuffer, &beginInfo);

		return commandBuffer;
	}

	void InitializeImGuiVulkanBackend(DRAW::VulkanRenderer& vulkanRenderer)
	{
		void* instancePtr = nullptr;
		vulkanRenderer.vlkSurface.GetInstance(&instancePtr);
		VkInstance instance = reinterpret_cast<VkInstance>(instancePtr);

		unsigned int graphicsIndex = 0;
		unsigned int presentIndex = 0;
		vulkanRenderer.vlkSurface.GetQueueFamilyIndices(graphicsIndex, presentIndex);

		void* queue = nullptr;
		vulkanRenderer.vlkSurface.GetGraphicsQueue(&queue);
		VkQueue graphicsQueue = reinterpret_cast<VkQueue>(queue);

		unsigned int imageCount;
		vulkanRenderer.vlkSurface.GetSwapchainImageCount(imageCount);

		ImGui_ImplVulkan_InitInfo init_info = {};
		init_info.Instance = instance;
		init_info.PhysicalDevice = vulkanRenderer.physicalDevice;
		init_info.Device = vulkanRenderer.device;
		init_info.QueueFamily = graphicsIndex;
		init_info.Queue = graphicsQueue;
		init_info.PipelineCache = VK_NULL_HANDLE;
		init_info.DescriptorPool = vulkanRenderer.imguiDescriptorPool;
		init_info.Subpass = 0;
		init_info.MinImageCount = imageCount;
		init_info.ImageCount = imageCount;
		init_info.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
		init_info.Allocator = nullptr;
		init_info.CheckVkResultFn = nullptr;

		init_info.RenderPass = vulkanRenderer.renderPass;

		ImGui_ImplVulkan_Init(&init_info);
	}

	//*** SYSTEMS ***//

	// run this code when a VulkanRenderer component is connected
		void Construct_VulkanRenderer(entt::registry& registry, entt::entity entity)
		{
			if (!registry.all_of<GW::SYSTEM::GWindow>(entity))
			{
				std::cout << "Window not added to the registry yet!" << std::endl;
				abort();
				return;
			}

			if (!registry.all_of<VulkanRendererInitialization>(entity))
			{
				std::cout << "Initialization Data not added to the registry yet!" << std::endl;
				abort();
				return;
			}

			auto& vulkanRenderer = registry.get<VulkanRenderer>(entity);
			auto& initializationData = registry.get<VulkanRendererInitialization>(entity);

			GW::SYSTEM::GWindow win = registry.get<GW::SYSTEM::GWindow>(entity);		
	#ifndef NDEBUG
			const char* debugLayers[] = {
				"VK_LAYER_KHRONOS_validation", // standard validation layer
			};
			if (-vulkanRenderer.vlkSurface.Create(win, GW::GRAPHICS::DEPTH_BUFFER_SUPPORT,
				sizeof(debugLayers) / sizeof(debugLayers[0]),
				debugLayers, 0, nullptr, 0, nullptr, false))
	#else
			if (-vulkanRenderer.vlkSurface.Create(win, GW::GRAPHICS::DEPTH_BUFFER_SUPPORT))
	#endif
			{
				std::cout << "Failed to create Vulkan Surface!" << std::endl;
				abort();
				return;
			}

			vulkanRenderer.clrAndDepth[0].color = initializationData.clearColor;
			vulkanRenderer.clrAndDepth[1].depthStencil = initializationData.depthStencil;

			// Create Projection matrix
			float aspectRatio;
			vulkanRenderer.vlkSurface.GetAspectRatio(aspectRatio);
			GW::MATH::GMatrix::ProjectionVulkanLHF(G2D_DEGREE_TO_RADIAN_F(initializationData.fovDegrees), aspectRatio, initializationData.nearPlane, initializationData.farPlane, vulkanRenderer.projMatrix);

			vulkanRenderer.vlkSurface.GetDevice((void**)&vulkanRenderer.device);
			vulkanRenderer.vlkSurface.GetPhysicalDevice((void**)&vulkanRenderer.physicalDevice);
			vulkanRenderer.vlkSurface.GetRenderPass((void**)&vulkanRenderer.renderPass);

			ImGuiIO& io = ImGui::GetIO();
			//io.Fonts->AddFontFromFileTTF("DejaVuSans.ttf", 24.0f, NULL, io.Fonts->GetGlyphRangesDefault());
			io.Fonts->AddFontFromFileTTF("../Font/DejaVuSans.ttf", 24.0f, NULL, io.Fonts->GetGlyphRangesDefault());

			InitializeImGUI(vulkanRenderer);
			InitializeImGuiVulkanBackend(vulkanRenderer);

			// Intialize runtime shader compiler HLSL -> SPIRV
			shaderc_compiler_t compiler = shaderc_compiler_initialize();
			shaderc_compile_options_t options = shaderc_compile_options_initialize();
			shaderc_compile_options_set_source_language(options, shaderc_source_language_hlsl);
			shaderc_compile_options_set_invert_y(options, false);
	#ifndef NDEBUG
			shaderc_compile_options_set_generate_debug_info(options);
	#endif

			// Vertex Shader
			std::string vertexShaderSource = ReadFileIntoString(initializationData.vertexShaderName.c_str());

			shaderc_compilation_result_t result = shaderc_compile_into_spv( // compile
				compiler, vertexShaderSource.c_str(), vertexShaderSource.length(),
				shaderc_vertex_shader, "main.vert", "main", options);

			if (shaderc_result_get_compilation_status(result) != shaderc_compilation_status_success) // errors?
			{
				std::cout << "Vertex Shader Errors : \n" << shaderc_result_get_error_message(result) << std::endl;
				abort();
				return;
			}

			GvkHelper::create_shader_module(vulkanRenderer.device, shaderc_result_get_length(result), // load into Vulkan
				(char*)shaderc_result_get_bytes(result), &vulkanRenderer.vertexShader);

			shaderc_result_release(result); // done

			// Fragment Shader
			std::string fragmentShaderSource = ReadFileIntoString(initializationData.fragmentShaderName.c_str());

			result = shaderc_compile_into_spv( // compile
				compiler, fragmentShaderSource.c_str(), fragmentShaderSource.length(),
				shaderc_fragment_shader, "main.frag", "main", options);

			if (shaderc_result_get_compilation_status(result) != shaderc_compilation_status_success) // errors?
			{
				std::cout << "Fragment Shader Errors : \n" << shaderc_result_get_error_message(result) << std::endl;
				abort();
				return;
			}

			GvkHelper::create_shader_module(vulkanRenderer.device, shaderc_result_get_length(result), // load into Vulkan
				(char*)shaderc_result_get_bytes(result), &vulkanRenderer.fragmentShader);

			shaderc_result_release(result); // done

			// Free runtime shader compiler resources
			shaderc_compile_options_release(options);
			shaderc_compiler_release(compiler);

			InitializeGraphicsPipeline(registry, entity);

			// Remove the initializtion data as we no longer need it
			registry.remove<VulkanRendererInitialization>(entity);

		}

	// run this code when a VulkanRenderer component is updated
	void Update_VulkanRenderer(entt::registry& registry, entt::entity entity)
	{
		auto& vulkanRenderer = registry.get<VulkanRenderer>(entity);

		if (-vulkanRenderer.vlkSurface.StartFrame(2, vulkanRenderer.clrAndDepth))
		{
			std::cout << "Failed to start frame!" << std::endl;
			return;
		}

		auto win = registry.get<GW::SYSTEM::GWindow>(entity);
		unsigned int frame;
		vulkanRenderer.vlkSurface.GetSwapchainCurrentImage(frame);

		VkCommandBuffer commandBuffer;
		unsigned int currentBuffer;
		vulkanRenderer.vlkSurface.GetSwapchainCurrentImage(currentBuffer);
		vulkanRenderer.vlkSurface.GetCommandBuffer(currentBuffer, (void**)&commandBuffer);

		unsigned int windowWidth, windowHeight;
		win.GetClientWidth(windowWidth);
		win.GetClientHeight(windowHeight);
		VkViewport viewport = CreateViewportFromWindowDimensions(windowWidth, windowHeight);
		vkCmdSetViewport(commandBuffer, 0, 1, &viewport);

		VkRect2D scissor = CreateScissorFromWindowDimensions(windowWidth, windowHeight);
		vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

		vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vulkanRenderer.pipeline);

		// Starts new ImGui frame
		auto& input = registry.ctx().get<UTIL::Input>();
		FeedMouseToImGui(input);
		ImGui_ImplVulkan_NewFrame();
		ImGui_ImplWin32_NewFrame();
		ImGui::NewFrame();

		//
			// ==== TITLE SCREEN UI ====
			//
		if (GameStates::currentState == GameState::TITLE) {
			
			ImGuiIO& io = ImGui::GetIO();
			ImVec2 windowSize = io.DisplaySize;
			ImVec2 titleWindowSize(300, 220); // Estimate, tweak as needed
			ImVec2 titleWindowPos(
				(windowSize.x - titleWindowSize.x) * 0.5f,
				(windowSize.y - titleWindowSize.y) * 0.5f
			);
			ImGui::SetNextWindowPos(titleWindowPos, ImGuiCond_Always);
			ImGui::Begin("TitleScreen", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);

			ImGui::SetWindowFontScale(2.5f);
			ImGui::TextColored(ImVec4(1, 1, 0.5, 1), "Moon Dug");
			ImGui::SetWindowFontScale(1.0f);
			ImGui::Spacing();

			if (ImGui::Button("Start Game", ImVec2(200, 40))) {
				GameStates::currentState = GameState::PLAYING;

				auto titleView = registry.view<GAME::TitleScene>();
				for (auto scene : titleView)
					registry.emplace_or_replace<GAME::ToDestroy>(scene);

				DRAW::PositionCamera(registry, 0, entity);
			}
			ImGui::Spacing();
			if (ImGui::Button("Quit", ImVec2(200, 40))) {
				exit(0);
			}

			ImGui::Spacing();
			if (ImGui::Button("High Scores", ImVec2(200, 40))) {
				GameStates::currentState = GameState::HIGHSCORES;
			}


			ImGui::End();
		}

		//
		// ==== NORMAL GAME RENDERING ====
		//
		
			// Update uniform and storage buffers
			registry.patch<VulkanUniformBuffer>(entity);

			// TODO: Build draw instructions

			// Check for presence of the buffers first as they take a few frames before they are created
			if (registry.all_of<VulkanVertexBuffer, VulkanIndexBuffer>(entity))
			{
				auto& vertexBuffer = registry.get<VulkanVertexBuffer>(entity);
				auto& indexBuffer = registry.get<VulkanIndexBuffer>(entity);

				if (vertexBuffer.buffer != VK_NULL_HANDLE && indexBuffer.buffer != VK_NULL_HANDLE)
				{
					VkDeviceSize offsets[] = { 0 };
					vkCmdBindVertexBuffers(commandBuffer, 0, 1, &vertexBuffer.buffer, offsets);
					vkCmdBindIndexBuffer(commandBuffer, indexBuffer.buffer, 0, VkIndexType::VK_INDEX_TYPE_UINT32);
				}

				auto instances = registry.group<GeometryData>(entt::get<GPUInstance>, entt::exclude<DoNotRender>);

				instances.sort<GeometryData>([](const GeometryData& a, const GeometryData& b) {
					return a < b;
					});

				std::vector<GPUInstance> instanceData;
				std::map<GeometryData, int> drawCalls;

				for (auto entity : instances)
				{
					GeometryData& geoData = instances.get<GeometryData>(entity);
					GPUInstance& gpuInstance = instances.get<GPUInstance>(entity);

					instanceData.push_back(gpuInstance);

					if (drawCalls.find(geoData) == drawCalls.end()) {
						drawCalls[geoData] = 1;
					}
					else {
						drawCalls[geoData]++;
					}
				}

				registry.emplace<std::vector<GPUInstance>>(entity, instanceData);

				// TODO: Update buffers here before the bind of the descriptor sets

				auto& vulkanGPUInstanceBuffer = registry.get<VulkanGPUInstanceBuffer>(entity);
				registry.patch<VulkanGPUInstanceBuffer>(entity);

				vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vulkanRenderer.pipelineLayout, 0, 1, &vulkanRenderer.descriptorSets[frame], 0, nullptr);

				// TODO: Draw all the things that need drawing

				int instanceOffset = 0;
				for (auto& [geoData, instanceCount] : drawCalls)
				{
					vkCmdDrawIndexed(commandBuffer, geoData.indexCount, instanceCount, geoData.indexStart, geoData.vertexStart, instanceOffset);
					instanceOffset += instanceCount;
				}
			}

			// UI rendering functions for gameplay

			if (GameStates::currentState == GameState::PLAYING)
			{
				RenderScore(registry);
				RenderPlayerLives(registry);
				RenderLoseScreen(registry);
				RenderPauseScreen(registry);
				RenderWinScreen(registry);
			}

			if (GameStates::currentState == GameState::HIGHSCORES)
			{
				RenderHighScores(registry);
				RenderScore(registry);
			}

		//
		// ==== END IMGUI FRAME ====
		//
		ImGui::Render();
		ImDrawData* draw_data = ImGui::GetDrawData();
		ImGui_ImplVulkan_RenderDrawData(draw_data, commandBuffer);

		vulkanRenderer.vlkSurface.EndFrame(true);
	}

	// run this code when a VulkanRenderer component is updated
	void Destroy_VulkanRenderer(entt::registry& registry, entt::entity entity)
	{
		auto& vulkanRenderer = registry.get<VulkanRenderer>(entity);
		// wait till everything has completed
		vkDeviceWaitIdle(vulkanRenderer.device);

		ImGui_ImplVulkan_Shutdown();
		ImGui_ImplWin32_Shutdown();
		// Destroy ImGui context
		ImGui::DestroyContext();

		// Remove Buffer compontents
		registry.remove<VulkanIndexBuffer>(entity);
		registry.remove<VulkanVertexBuffer>(entity);
		registry.remove<VulkanGPUInstanceBuffer>(entity);
		registry.remove<VulkanUniformBuffer>(entity);


		vkDestroyDescriptorSetLayout(vulkanRenderer.device, vulkanRenderer.descriptorLayout, nullptr);
		vkDestroyDescriptorPool(vulkanRenderer.device, vulkanRenderer.descriptorPool, nullptr);
		vkDestroyDescriptorPool(vulkanRenderer.device, vulkanRenderer.imguiDescriptorPool, nullptr);

		// Release allocated shaders & pipeline
		vkDestroyShaderModule(vulkanRenderer.device, vulkanRenderer.vertexShader, nullptr);
		vkDestroyShaderModule(vulkanRenderer.device, vulkanRenderer.fragmentShader, nullptr);
		vkDestroyPipelineLayout(vulkanRenderer.device, vulkanRenderer.pipelineLayout, nullptr);
		vkDestroyPipeline(vulkanRenderer.device, vulkanRenderer.pipeline, nullptr);
	}

	// Use this MACRO to connect the EnTT Component Logic
	CONNECT_COMPONENT_LOGIC() {
		// register the Window component's logic
		registry.on_construct<VulkanRenderer>().connect<Construct_VulkanRenderer>();
		registry.on_update<VulkanRenderer>().connect<Update_VulkanRenderer>();
		registry.on_destroy<VulkanRenderer>().connect<Destroy_VulkanRenderer>();
	}

	void FeedMouseToImGui(UTIL::Input& input)
	{
		ImGuiIO& io = ImGui::GetIO();

		// Mouse position
		float x = 0.0f, y = 0.0f;
		input.immediateInput.GetMousePosition(x, y);
		io.AddMousePosEvent(x, y);

		// Mouse buttons (left, right, middle)
		float left = 0.0f, right = 0.0f, middle = 0.0f;
		input.immediateInput.GetState(G_BUTTON_LEFT, left);
		input.immediateInput.GetState(G_BUTTON_RIGHT, right);
		input.immediateInput.GetState(G_BUTTON_MIDDLE, middle);

		io.AddMouseButtonEvent(0, left > 0.5f);
		io.AddMouseButtonEvent(1, right > 0.5f);
		io.AddMouseButtonEvent(2, middle > 0.5f);
	}

} // namespace DRAW