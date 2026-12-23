// 함수는 앱이 준 getInstanceProcAddr로 찾는다. vulkan-1.lib이 필요 없고, Vulkan이 없는 PC에서도 프로그램이 켜진다.
#define VK_NO_PROTOTYPES
#include "ReverieVulkan.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ReverieGUI/Core.h"
#include "ReverieSpirV.h"

namespace Reverie
{
	namespace
	{
#define RV_VK_FUNCTIONS(X) \
		X(AllocateDescriptorSets) \
		X(AllocateMemory) \
		X(BindBufferMemory) \
		X(BindImageMemory) \
		X(CmdBindDescriptorSets) \
		X(CmdBindIndexBuffer) \
		X(CmdBindPipeline) \
		X(CmdBindVertexBuffers) \
		X(CmdCopyBufferToImage) \
		X(CmdDrawIndexed) \
		X(CmdPipelineBarrier) \
		X(CmdPushConstants) \
		X(CmdSetScissor) \
		X(CmdSetViewport) \
		X(CreateBuffer) \
		X(CreateDescriptorPool) \
		X(CreateDescriptorSetLayout) \
		X(CreateGraphicsPipelines) \
		X(CreateImage) \
		X(CreateImageView) \
		X(CreatePipelineLayout) \
		X(CreateSampler) \
		X(CreateShaderModule) \
		X(DestroyBuffer) \
		X(DestroyDescriptorPool) \
		X(DestroyDescriptorSetLayout) \
		X(DestroyImage) \
		X(DestroyImageView) \
		X(DestroyPipeline) \
		X(DestroyPipelineLayout) \
		X(DestroySampler) \
		X(DestroyShaderModule) \
		X(FreeMemory) \
		X(GetBufferMemoryRequirements) \
		X(GetImageMemoryRequirements) \
		X(MapMemory) \
		X(ResetDescriptorPool) \
		X(UpdateDescriptorSets)

		struct Functions
		{
#define RV_VK_DECLARE(_name) PFN_vk##_name _name = nullptr;
			RV_VK_FUNCTIONS(RV_VK_DECLARE)
#undef RV_VK_DECLARE

			// 하나라도 없으면 false
			bool Load(PFN_vkGetDeviceProcAddr _getProc, VkDevice _device)
			{
				bool complete = true;
#define RV_VK_LOAD(_name) \
				_name = reinterpret_cast<PFN_vk##_name>(_getProc(_device, "vk" #_name)); \
				complete = complete && _name != nullptr;
				RV_VK_FUNCTIONS(RV_VK_LOAD)
#undef RV_VK_LOAD
				return complete;
			}
		};
	}

	struct VulkanRenderer::Impl
	{
		// CPU가 쓰고 GPU가 읽는 버퍼. 지울 때까지 매핑해 둔다.
		struct Buffer
		{
			VkBuffer       buffer = VK_NULL_HANDLE;
			VkDeviceMemory memory = VK_NULL_HANDLE;
			std::byte*     data = nullptr;
			std::uint32_t  capacity = 0;    // 원소 개수
		};

		struct Texture
		{
			VkImage        image = VK_NULL_HANDLE;
			VkDeviceMemory memory = VK_NULL_HANDLE;
			VkImageView    view = VK_NULL_HANDLE;
		};

		// GPU가 지난 프레임의 것을 읽는 동안 다음 프레임을 쓰므로 한 벌씩 따로 둔다
		struct Frame
		{
			Buffer               vertices;
			Buffer               indices;
			VkDescriptorPool     descriptors = VK_NULL_HANDLE;    // 이 프레임에 쓰는 텍스처
			std::uint32_t        descriptorCapacity = 0;
			std::vector<Buffer>  uploads;                         // 아래 둘은 이 프레임이 끝날 때까지만 필요하다
			std::vector<Texture> replaced;
		};

		// OS 창 하나
		struct Target
		{
			std::vector<Frame> frames;
			std::size_t        frameIndex = 0;
		};

		Functions                        vk;
		VkDevice                         device = VK_NULL_HANDLE;
		VkPhysicalDeviceMemoryProperties memoryProperties = {};
		VkSampler                        sampler = VK_NULL_HANDLE;
		VkDescriptorSetLayout            setLayout = VK_NULL_HANDLE;
		VkPipelineLayout                 pipelineLayout = VK_NULL_HANDLE;
		VkPipeline                       pipeline = VK_NULL_HANDLE;
		std::uint32_t                    framesInFlight = 0;
		std::vector<Target>              targets;
		const Frame*                     preparedFrame = nullptr;    // Prepare가 그릴 준비를 마친 것. 그릴 것이 없으면 nullptr

		std::unordered_map<TextureId, Texture>         libraryTextures;
		std::unordered_map<TextureId, VkDescriptorSet> boundTextures;    // 이번 프레임의 것

		~Impl();
		bool          CreatePipeline(const VulkanRendererDesc& _desc);
		VkShaderModule CreateShader(const std::uint32_t* _code, std::size_t _size) const;
		std::uint32_t FindMemoryType(std::uint32_t _allowed, VkMemoryPropertyFlags _required) const;
		bool          CreateBuffer(Buffer& _buffer, VkDeviceSize _size, VkBufferUsageFlags _usage) const;
		void          DestroyBuffer(Buffer& _buffer) const;
		bool          CreateTexture(Texture& _texture, std::uint32_t _width, std::uint32_t _height) const;
		void          DestroyTexture(Texture& _texture) const;
		Frame&        BeginFrame(std::uint32_t _target);
		void          ReleaseFinished(Frame& _frame) const;
		void          ProcessRequest(const TextureRequest& _request, Frame& _frame, VkCommandBuffer _commandBuffer);
		bool          EnsureBuffer(Buffer& _buffer, std::uint32_t _count, std::uint32_t _stride, VkBufferUsageFlags _usage) const;
		bool          UploadGeometry(const DrawData& _drawData, Frame& _frame) const;
		bool          WriteDescriptors(const DrawData& _drawData, Frame& _frame);
		void          BindPipeline(Vec2 _displaySize, const Frame& _frame, VkCommandBuffer _commandBuffer) const;
	};

	// ---------------------------------------------------------------- 생성

	VulkanRenderer::VulkanRenderer() = default;
	VulkanRenderer::~VulkanRenderer() = default;

	bool VulkanRenderer::Initialize(const VulkanRendererDesc& _desc)
	{
		RV_ASSERT(_desc.getInstanceProcAddr != nullptr && _desc.instance != VK_NULL_HANDLE);
		RV_ASSERT(_desc.physicalDevice != VK_NULL_HANDLE && _desc.device != VK_NULL_HANDLE && _desc.framesInFlight > 0);

		const auto getMemoryProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
			_desc.getInstanceProcAddr(_desc.instance, "vkGetPhysicalDeviceMemoryProperties"));
		const auto getDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(_desc.getInstanceProcAddr(_desc.instance, "vkGetDeviceProcAddr"));
		if (getMemoryProperties == nullptr || getDeviceProcAddr == nullptr)
			return false;

		Functions functions;
		if (!functions.Load(getDeviceProcAddr, _desc.device))
			return false;

		auto created = std::make_unique<Impl>();
		created->vk = functions;
		created->device = _desc.device;
		created->framesInFlight = _desc.framesInFlight;
		getMemoryProperties(_desc.physicalDevice, &created->memoryProperties);
		if (!created->CreatePipeline(_desc))
			return false;

		impl = std::move(created);
		return true;
	}

	VulkanRenderer::Impl::~Impl()
	{
		for (Target& target : targets)
		{
			for (Frame& frame : target.frames)
			{
				ReleaseFinished(frame);
				DestroyBuffer(frame.vertices);
				DestroyBuffer(frame.indices);
				vk.DestroyDescriptorPool(device, frame.descriptors, nullptr);    // VK_NULL_HANDLE은 무시한다
			}
		}
		for (auto& [id, texture] : libraryTextures)
			DestroyTexture(texture);
		vk.DestroyPipeline(device, pipeline, nullptr);
		vk.DestroyPipelineLayout(device, pipelineLayout, nullptr);
		vk.DestroyDescriptorSetLayout(device, setLayout, nullptr);
		vk.DestroySampler(device, sampler, nullptr);
	}

	VkShaderModule VulkanRenderer::Impl::CreateShader(const std::uint32_t* _code, std::size_t _size) const
	{
		VkShaderModuleCreateInfo info = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
		info.codeSize = _size;
		info.pCode = _code;
		VkShaderModule module = VK_NULL_HANDLE;
		return vk.CreateShaderModule(device, &info, nullptr, &module) == VK_SUCCESS ? module : VK_NULL_HANDLE;
	}

	bool VulkanRenderer::Impl::CreatePipeline(const VulkanRendererDesc& _desc)
	{
		VkSamplerCreateInfo samplerInfo = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
		samplerInfo.magFilter = VK_FILTER_LINEAR;
		samplerInfo.minFilter = VK_FILTER_LINEAR;
		samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
		samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		samplerInfo.maxLod = VK_LOD_CLAMP_NONE;
		if (vk.CreateSampler(device, &samplerInfo, nullptr, &sampler) != VK_SUCCESS)
			return false;

		VkDescriptorSetLayoutBinding binding = {};
		binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		binding.descriptorCount = 1;
		binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
		binding.pImmutableSamplers = &sampler;
		VkDescriptorSetLayoutCreateInfo setInfo = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
		setInfo.bindingCount = 1;
		setInfo.pBindings = &binding;
		if (vk.CreateDescriptorSetLayout(device, &setInfo, nullptr, &setLayout) != VK_SUCCESS)
			return false;

		const VkPushConstantRange constants = { VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(float) * 2 };
		VkPipelineLayoutCreateInfo layoutInfo = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
		layoutInfo.setLayoutCount = 1;
		layoutInfo.pSetLayouts = &setLayout;
		layoutInfo.pushConstantRangeCount = 1;
		layoutInfo.pPushConstantRanges = &constants;
		if (vk.CreatePipelineLayout(device, &layoutInfo, nullptr, &pipelineLayout) != VK_SUCCESS)
			return false;

		const VkVertexInputBindingDescription vertexBinding = { 0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX };
		const VkVertexInputAttributeDescription attributes[] =
		{
			{ 0, 0, VK_FORMAT_R32G32_SFLOAT,  offsetof(Vertex, position) },
			{ 1, 0, VK_FORMAT_R32G32_SFLOAT,  offsetof(Vertex, uv) },
			{ 2, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, color) },
		};
		VkPipelineVertexInputStateCreateInfo vertexInput = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
		vertexInput.vertexBindingDescriptionCount = 1;
		vertexInput.pVertexBindingDescriptions = &vertexBinding;
		vertexInput.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(std::size(attributes));
		vertexInput.pVertexAttributeDescriptions = attributes;

		VkPipelineInputAssemblyStateCreateInfo inputAssembly = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
		inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

		VkPipelineViewportStateCreateInfo viewport = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
		viewport.viewportCount = 1;
		viewport.scissorCount = 1;

		VkPipelineRasterizationStateCreateInfo rasterization = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
		rasterization.polygonMode = VK_POLYGON_MODE_FILL;
		rasterization.cullMode = VK_CULL_MODE_NONE;
		rasterization.lineWidth = 1.0f;

		VkPipelineMultisampleStateCreateInfo multisample = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
		multisample.rasterizationSamples = _desc.samples;

		// 깊이와 스텐실은 모두 끈다. 그리는 순서가 겹침 순서다.
		const VkPipelineDepthStencilStateCreateInfo depthStencil = { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };

		VkPipelineColorBlendAttachmentState attachment = {};
		attachment.blendEnable = VK_TRUE;
		attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		attachment.colorBlendOp = VK_BLEND_OP_ADD;
		attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		attachment.alphaBlendOp = VK_BLEND_OP_ADD;
		attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
		VkPipelineColorBlendStateCreateInfo blend = { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
		blend.attachmentCount = 1;
		blend.pAttachments = &attachment;

		const VkDynamicState dynamicStates[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
		VkPipelineDynamicStateCreateInfo dynamic = { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
		dynamic.dynamicStateCount = static_cast<std::uint32_t>(std::size(dynamicStates));
		dynamic.pDynamicStates = dynamicStates;

		VkPipelineRenderingCreateInfo rendering = { VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
		rendering.colorAttachmentCount = 1;
		rendering.pColorAttachmentFormats = &_desc.colorFormat;

		VkPipelineShaderStageCreateInfo stages[2] = {};
		stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
		stages[0].module = CreateShader(VertexSpirV, sizeof(VertexSpirV));
		stages[0].pName = "main";
		stages[1] = stages[0];
		stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
		stages[1].module = CreateShader(FragmentSpirV, sizeof(FragmentSpirV));

		VkGraphicsPipelineCreateInfo info = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
		info.pNext = _desc.renderPass == VK_NULL_HANDLE ? &rendering : nullptr;
		info.stageCount = 2;
		info.pStages = stages;
		info.pVertexInputState = &vertexInput;
		info.pInputAssemblyState = &inputAssembly;
		info.pViewportState = &viewport;
		info.pRasterizationState = &rasterization;
		info.pMultisampleState = &multisample;
		info.pDepthStencilState = &depthStencil;
		info.pColorBlendState = &blend;
		info.pDynamicState = &dynamic;
		info.layout = pipelineLayout;
		info.renderPass = _desc.renderPass;
		info.subpass = _desc.subpass;

		const bool created = stages[0].module != VK_NULL_HANDLE && stages[1].module != VK_NULL_HANDLE
			&& vk.CreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline) == VK_SUCCESS;
		vk.DestroyShaderModule(device, stages[0].module, nullptr);
		vk.DestroyShaderModule(device, stages[1].module, nullptr);
		return created;
	}

	// ---------------------------------------------------------------- 메모리

	std::uint32_t VulkanRenderer::Impl::FindMemoryType(std::uint32_t _allowed, VkMemoryPropertyFlags _required) const
	{
		for (std::uint32_t i = 0; i < memoryProperties.memoryTypeCount; ++i)
			if ((_allowed & (1u << i)) != 0 && (memoryProperties.memoryTypes[i].propertyFlags & _required) == _required)
				return i;
		return 0;    // 아래에서 쓰는 두 종류는 Vulkan이 언제나 있다고 보장하므로 여기까지 오지 않는다
	}

	bool VulkanRenderer::Impl::CreateBuffer(Buffer& _buffer, VkDeviceSize _size, VkBufferUsageFlags _usage) const
	{
		VkBufferCreateInfo info = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
		info.size = _size;
		info.usage = _usage;
		info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		if (vk.CreateBuffer(device, &info, nullptr, &_buffer.buffer) != VK_SUCCESS)
			return false;

		VkMemoryRequirements requirements = {};
		vk.GetBufferMemoryRequirements(device, _buffer.buffer, &requirements);
		VkMemoryAllocateInfo allocation = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
		allocation.allocationSize = requirements.size;
		allocation.memoryTypeIndex = FindMemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

		void* data = nullptr;
		if (vk.AllocateMemory(device, &allocation, nullptr, &_buffer.memory) != VK_SUCCESS
			|| vk.BindBufferMemory(device, _buffer.buffer, _buffer.memory, 0) != VK_SUCCESS
			|| vk.MapMemory(device, _buffer.memory, 0, VK_WHOLE_SIZE, 0, &data) != VK_SUCCESS)
		{
			DestroyBuffer(_buffer);
			return false;
		}
		_buffer.data = static_cast<std::byte*>(data);
		return true;
	}

	void VulkanRenderer::Impl::DestroyBuffer(Buffer& _buffer) const
	{
		vk.DestroyBuffer(device, _buffer.buffer, nullptr);
		vk.FreeMemory(device, _buffer.memory, nullptr);    // 매핑도 함께 풀린다
		_buffer = {};
	}

	bool VulkanRenderer::Impl::CreateTexture(Texture& _texture, std::uint32_t _width, std::uint32_t _height) const
	{
		VkImageCreateInfo info = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
		info.imageType = VK_IMAGE_TYPE_2D;
		info.format = VK_FORMAT_R8G8B8A8_UNORM;   // sRGB가 아니다. 색 값을 바꾸지 않고 그대로 쓴다
		info.extent = { _width, _height, 1 };
		info.mipLevels = 1;
		info.arrayLayers = 1;
		info.samples = VK_SAMPLE_COUNT_1_BIT;
		info.tiling = VK_IMAGE_TILING_OPTIMAL;
		info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
		info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		if (vk.CreateImage(device, &info, nullptr, &_texture.image) != VK_SUCCESS)
			return false;

		VkMemoryRequirements requirements = {};
		vk.GetImageMemoryRequirements(device, _texture.image, &requirements);
		VkMemoryAllocateInfo allocation = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
		allocation.allocationSize = requirements.size;
		allocation.memoryTypeIndex = FindMemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
		if (vk.AllocateMemory(device, &allocation, nullptr, &_texture.memory) != VK_SUCCESS
			|| vk.BindImageMemory(device, _texture.image, _texture.memory, 0) != VK_SUCCESS)
		{
			DestroyTexture(_texture);
			return false;
		}

		VkImageViewCreateInfo viewInfo = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
		viewInfo.image = _texture.image;
		viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
		viewInfo.format = info.format;
		viewInfo.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
		if (vk.CreateImageView(device, &viewInfo, nullptr, &_texture.view) != VK_SUCCESS)
		{
			DestroyTexture(_texture);
			return false;
		}
		return true;
	}

	void VulkanRenderer::Impl::DestroyTexture(Texture& _texture) const
	{
		vk.DestroyImageView(device, _texture.view, nullptr);
		vk.DestroyImage(device, _texture.image, nullptr);
		vk.FreeMemory(device, _texture.memory, nullptr);
		_texture = {};
	}

	void VulkanRenderer::Impl::ReleaseFinished(Frame& _frame) const
	{
		for (Buffer& buffer : _frame.uploads)
			DestroyBuffer(buffer);
		for (Texture& texture : _frame.replaced)
			DestroyTexture(texture);
		_frame.uploads.clear();
		_frame.replaced.clear();
	}

	// ---------------------------------------------------------------- 텍스처

	TextureId VulkanRenderer::ToTextureId(VkImageView _view)
	{
		const TextureId id = (TextureId)_view;    // 32비트에서는 정수, 64비트에서는 포인터라서 C 방식으로 바꾼다
		RV_ASSERT(!IsLibraryTexture(id));
		return id;
	}

	// 만들거나 고칠 픽셀을 버퍼에 쓰고, 텍스처로 복사하는 명령을 넣는다
	void VulkanRenderer::Impl::ProcessRequest(const TextureRequest& _request, Frame& _frame, VkCommandBuffer _commandBuffer)
	{
		const bool creating = _request.kind == TextureRequestKind::Create;
		VkImage image = VK_NULL_HANDLE;
		if (creating)
		{
			Texture texture;
			const bool created = CreateTexture(texture, _request.width, _request.height);
			RV_ASSERT(created && "ReverieGUI 텍스처를 만들지 못했다");
			if (!created)
				return;

			Texture& stored = libraryTextures[_request.id];
			if (stored.image != VK_NULL_HANDLE)
				_frame.replaced.push_back(stored);    // GPU가 아직 읽고 있을 수 있다
			stored = texture;
			image = texture.image;
		}
		else
		{
			const auto found = libraryTextures.find(_request.id);
			RV_ASSERT(found != libraryTextures.end() && "텍스처 요청을 처리하지 않은 프레임이 있다");
			if (found == libraryTextures.end())
				return;
			image = found->second.image;
		}

		const std::size_t rowBytes = static_cast<std::size_t>(_request.width) * 4;
		Buffer upload;
		const bool uploaded = CreateBuffer(upload, rowBytes * _request.height, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
		RV_ASSERT(uploaded && "텍스처를 올릴 메모리를 받지 못했다");
		if (!uploaded)
			return;
		for (std::uint32_t y = 0; y < _request.height; ++y)
			std::memcpy(upload.data + y * rowBytes, _request.pixels + static_cast<std::size_t>(y) * _request.rowPitch, rowBytes);
		_frame.uploads.push_back(upload);

		VkImageMemoryBarrier barrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
		barrier.srcAccessMask = 0;    // 읽기만 하던 것이라 넘겨줄 쓰기가 없다
		barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
		barrier.oldLayout = creating ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		barrier.image = image;
		barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
		// 지난 프레임이 이 텍스처를 다 읽을 때까지 기다린다. 같은 텍스처를 한 프레임에 두 번 고치는 경우도 앞의 장벽과 이어진다.
		vk.CmdPipelineBarrier(_commandBuffer, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);

		VkBufferImageCopy region = {};
		region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
		region.imageOffset = { static_cast<std::int32_t>(_request.x), static_cast<std::int32_t>(_request.y), 0 };
		region.imageExtent = { _request.width, _request.height, 1 };
		vk.CmdCopyBufferToImage(_commandBuffer, upload.buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

		barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
		barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
		barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		vk.CmdPipelineBarrier(_commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
	}

	// ---------------------------------------------------------------- 그리기

	bool VulkanRenderer::Impl::EnsureBuffer(Buffer& _buffer, std::uint32_t _count, std::uint32_t _stride, VkBufferUsageFlags _usage) const
	{
		if (_buffer.buffer != VK_NULL_HANDLE && _count <= _buffer.capacity)
			return true;

		// 조금씩 늘어날 때마다 다시 만들지 않도록 여유를 둔다
		const std::uint32_t capacity = std::max(_count + _count / 2, 1024u);
		DestroyBuffer(_buffer);    // 이 버퍼를 읽던 프레임은 끝났다
		if (!CreateBuffer(_buffer, static_cast<VkDeviceSize>(capacity) * _stride, _usage))
			return false;
		_buffer.capacity = capacity;
		return true;
	}

	// 모든 DrawList를 버퍼 하나에 차례로 이어 붙인다
	bool VulkanRenderer::Impl::UploadGeometry(const DrawData& _drawData, Frame& _frame) const
	{
		if (!EnsureBuffer(_frame.vertices, _drawData.totalVertices, sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT)
			|| !EnsureBuffer(_frame.indices, _drawData.totalIndices, sizeof(Index), VK_BUFFER_USAGE_INDEX_BUFFER_BIT))
			return false;

		std::byte* vertexDestination = _frame.vertices.data;
		std::byte* indexDestination = _frame.indices.data;
		for (const DrawList* list : _drawData.lists)
		{
			const auto vertices = std::as_bytes(list->GetVertices());
			const auto indices = std::as_bytes(list->GetIndices());
			std::memcpy(vertexDestination, vertices.data(), vertices.size());
			std::memcpy(indexDestination, indices.data(), indices.size());
			vertexDestination += vertices.size();
			indexDestination += indices.size();
		}
		return true;
	}

	// 이번 프레임에 쓰는 텍스처마다 디스크립터 셋을 만들고 boundTextures에 적는다
	bool VulkanRenderer::Impl::WriteDescriptors(const DrawData& _drawData, Frame& _frame)
	{
		boundTextures.clear();
		for (const DrawList* list : _drawData.lists)
			for (const DrawCommand& command : list->GetCommands())
				if (command.texture != InvalidTexture)
					boundTextures.try_emplace(command.texture, VK_NULL_HANDLE);

		const auto count = static_cast<std::uint32_t>(boundTextures.size());
		if (_frame.descriptors != VK_NULL_HANDLE && count <= _frame.descriptorCapacity)
		{
			vk.ResetDescriptorPool(device, _frame.descriptors, 0);
		}
		else
		{
			vk.DestroyDescriptorPool(device, _frame.descriptors, nullptr);
			_frame.descriptors = VK_NULL_HANDLE;

			const std::uint32_t capacity = std::max(count + count / 2, 64u);
			const VkDescriptorPoolSize size = { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, capacity };
			VkDescriptorPoolCreateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
			info.maxSets = capacity;
			info.poolSizeCount = 1;
			info.pPoolSizes = &size;
			if (vk.CreateDescriptorPool(device, &info, nullptr, &_frame.descriptors) != VK_SUCCESS)
				return false;
			_frame.descriptorCapacity = capacity;
		}

		for (auto& [id, set] : boundTextures)
		{
			VkImageView view = (VkImageView)id;
			if (IsLibraryTexture(id))
			{
				const auto found = libraryTextures.find(id);
				RV_ASSERT(found != libraryTextures.end() && "텍스처 요청을 처리하지 않은 프레임이 있다");
				if (found == libraryTextures.end())
					continue;    // set이 비어 있어 그리지 않는다
				view = found->second.view;
			}

			VkDescriptorSetAllocateInfo allocation = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
			allocation.descriptorPool = _frame.descriptors;
			allocation.descriptorSetCount = 1;
			allocation.pSetLayouts = &setLayout;
			if (vk.AllocateDescriptorSets(device, &allocation, &set) != VK_SUCCESS)
				return false;

			const VkDescriptorImageInfo image = { VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };    // 샘플러는 레이아웃에 들어 있다
			VkWriteDescriptorSet write = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
			write.dstSet = set;
			write.descriptorCount = 1;
			write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			write.pImageInfo = &image;
			vk.UpdateDescriptorSets(device, 1, &write, 0, nullptr);
		}
		return true;
	}

	VulkanRenderer::Impl::Frame& VulkanRenderer::Impl::BeginFrame(std::uint32_t _target)
	{
		if (_target >= targets.size())
			targets.resize(_target + 1);
		Target& target = targets[_target];
		target.frames.resize(framesInFlight);
		target.frameIndex = (target.frameIndex + 1) % framesInFlight;
		return target.frames[target.frameIndex];
	}

	void VulkanRenderer::Prepare(const DrawData& _drawData, VkCommandBuffer _commandBuffer, std::uint32_t _target)
	{
		RV_ASSERT(impl && "Initialize를 먼저 불러야 한다");
		RV_ASSERT(_commandBuffer != VK_NULL_HANDLE);
		if (!impl)
			return;

		Impl::Frame& frame = impl->BeginFrame(_target);
		impl->ReleaseFinished(frame);

		for (const TextureRequest& request : _drawData.textureRequests)
			impl->ProcessRequest(request, frame, _commandBuffer);

		const bool ready = !_drawData.lists.empty() && _drawData.displaySize.x > 0.0f && _drawData.displaySize.y > 0.0f
			&& impl->UploadGeometry(_drawData, frame) && impl->WriteDescriptors(_drawData, frame);
		impl->preparedFrame = ready ? &frame : nullptr;
	}

	void VulkanRenderer::Impl::BindPipeline(Vec2 _displaySize, const Frame& _frame, VkCommandBuffer _commandBuffer) const
	{
		const float pixelToClip[2] = { 2.0f / _displaySize.x, 2.0f / _displaySize.y };
		const VkViewport viewport = { 0.0f, 0.0f, _displaySize.x, _displaySize.y, 0.0f, 1.0f };
		const VkDeviceSize offset = 0;
		vk.CmdBindPipeline(_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
		vk.CmdPushConstants(_commandBuffer, pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pixelToClip), pixelToClip);
		vk.CmdSetViewport(_commandBuffer, 0, 1, &viewport);
		vk.CmdBindVertexBuffers(_commandBuffer, 0, 1, &_frame.vertices.buffer, &offset);
		vk.CmdBindIndexBuffer(_commandBuffer, _frame.indices.buffer, 0, VK_INDEX_TYPE_UINT32);
	}

	void VulkanRenderer::Render(const DrawData& _drawData, VkCommandBuffer _commandBuffer)
	{
		RV_ASSERT(impl && "Initialize를 먼저 불러야 한다");
		if (!impl || impl->preparedFrame == nullptr)
			return;

		const Functions& vk = impl->vk;
		impl->BindPipeline(_drawData.displaySize, *impl->preparedFrame, _commandBuffer);

		std::uint32_t indexOffset = 0;
		std::uint32_t vertexOffset = 0;
		for (const DrawList* list : _drawData.lists)
		{
			for (const DrawCommand& command : list->GetCommands())
			{
				const auto texture = impl->boundTextures.find(command.texture);
				if (texture == impl->boundTextures.end() || texture->second == VK_NULL_HANDLE)
					continue;

				const long left = std::lround(command.clipRect.x);
				const long top = std::lround(command.clipRect.y);
				const long right = std::lround(command.clipRect.Right());
				const long bottom = std::lround(command.clipRect.Bottom());
				const VkRect2D scissor =
				{
					{ static_cast<std::int32_t>(left), static_cast<std::int32_t>(top) },
					{ static_cast<std::uint32_t>(right - left), static_cast<std::uint32_t>(bottom - top) },
				};
				vk.CmdSetScissor(_commandBuffer, 0, 1, &scissor);
				vk.CmdBindDescriptorSets(_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, impl->pipelineLayout, 0, 1, &texture->second, 0, nullptr);
				vk.CmdDrawIndexed(_commandBuffer, command.indexCount, 1, indexOffset + command.firstIndex, static_cast<std::int32_t>(vertexOffset), 0);
			}
			indexOffset += static_cast<std::uint32_t>(list->GetIndices().size());
			vertexOffset += static_cast<std::uint32_t>(list->GetVertices().size());
		}
	}
}
