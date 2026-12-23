// Windows에 들어 있는 소프트웨어 디바이스가 없어서 이 PC의 드라이버로 돌린다. 창은 필요 없다.
// Vulkan SDK가 설치돼 있으면 검증 계층(동기화 검사 포함)을 켜고, 알림이 하나라도 오면 실패로 본다.
#define VK_NO_PROTOTYPES
#include <cstring>
#include <vector>

#include <Windows.h>

#include "DX11Target.h"
#include "ReverieVulkan.h"

using namespace Reverie;
using namespace Reverie::Test;

namespace
{
#define RV_TEST_VK_FUNCTIONS(X) \
	X(AllocateCommandBuffers) \
	X(AllocateMemory) \
	X(BeginCommandBuffer) \
	X(BindBufferMemory) \
	X(BindImageMemory) \
	X(CmdBeginRendering) \
	X(CmdBeginRenderPass) \
	X(CmdCopyBufferToImage) \
	X(CmdCopyImageToBuffer) \
	X(CmdEndRendering) \
	X(CmdEndRenderPass) \
	X(CmdPipelineBarrier) \
	X(CreateBuffer) \
	X(CreateCommandPool) \
	X(CreateFramebuffer) \
	X(CreateImage) \
	X(CreateImageView) \
	X(CreateRenderPass) \
	X(DestroyBuffer) \
	X(DestroyCommandPool) \
	X(DestroyDevice) \
	X(DestroyFramebuffer) \
	X(DestroyImage) \
	X(DestroyImageView) \
	X(DestroyRenderPass) \
	X(DeviceWaitIdle) \
	X(EndCommandBuffer) \
	X(FreeMemory) \
	X(GetBufferMemoryRequirements) \
	X(GetDeviceQueue) \
	X(GetImageMemoryRequirements) \
	X(MapMemory) \
	X(QueueSubmit)

	// 만드는 데 오래 걸리므로 모든 테스트가 하나를 함께 쓴다
	struct Device
	{
		PFN_vkGetInstanceProcAddr        getInstanceProcAddr = nullptr;
		VkInstance                       instance = VK_NULL_HANDLE;
		VkDebugUtilsMessengerEXT         messenger = VK_NULL_HANDLE;
		VkPhysicalDevice                 physicalDevice = VK_NULL_HANDLE;
		VkPhysicalDeviceMemoryProperties memory = {};
		VkDevice                         device = VK_NULL_HANDLE;
		std::uint32_t                    queueFamily = 0;
		VkQueue                          queue = VK_NULL_HANDLE;
		bool                             ready = false;
		int                              errors = 0;
#define RV_TEST_VK_DECLARE(_name) PFN_vk##_name _name = nullptr;
		RV_TEST_VK_FUNCTIONS(RV_TEST_VK_DECLARE)

		template<typename Func>
		Func Load(const char* _name) const { return reinterpret_cast<Func>(getInstanceProcAddr(instance, _name)); }

		static VkBool32 VKAPI_CALL OnMessage(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* _data, void* _user)
		{
			std::printf("    %s\n", _data->pMessage);
			++static_cast<Device*>(_user)->errors;
			return VK_FALSE;
		}

		Device() { ready = Create(); }
		Device(const Device&) = delete;
		Device& operator=(const Device&) = delete;
		~Device()
		{
			if (device != VK_NULL_HANDLE)
				DestroyDevice(device, nullptr);
			if (messenger != VK_NULL_HANDLE)
				Load<PFN_vkDestroyDebugUtilsMessengerEXT>("vkDestroyDebugUtilsMessengerEXT")(instance, messenger, nullptr);
			if (instance != VK_NULL_HANDLE)
				Load<PFN_vkDestroyInstance>("vkDestroyInstance")(instance, nullptr);
		}

		bool Create()
		{
			const HMODULE module = LoadLibraryW(L"vulkan-1.dll");
			if (module == nullptr)
				return false;
			getInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(reinterpret_cast<void*>(GetProcAddress(module, "vkGetInstanceProcAddr")));

			std::uint32_t count = 0;
			const auto enumerateLayers = Load<PFN_vkEnumerateInstanceLayerProperties>("vkEnumerateInstanceLayerProperties");
			enumerateLayers(&count, nullptr);
			std::vector<VkLayerProperties> layers(count);
			enumerateLayers(&count, layers.data());
			const char* const validation = "VK_LAYER_KHRONOS_validation";
			bool validated = false;
			for (const VkLayerProperties& layer : layers)
				validated = validated || std::strcmp(layer.layerName, validation) == 0;

			// 동기화 검사는 기본으로 꺼져 있고, 셰이더가 텍스처를 읽는 것까지 보려면 하나를 더 켜야 한다
			const char* const extensions[] = { VK_EXT_DEBUG_UTILS_EXTENSION_NAME, VK_EXT_LAYER_SETTINGS_EXTENSION_NAME };
			const VkBool32 on = VK_TRUE;
			const VkLayerSettingEXT settings[] =
			{
				{ validation, "validate_sync", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1, &on },
				{ validation, "syncval_shader_accesses_heuristic", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1, &on },
			};
			VkLayerSettingsCreateInfoEXT features = { VK_STRUCTURE_TYPE_LAYER_SETTINGS_CREATE_INFO_EXT };
			features.settingCount = 2;
			features.pSettings = settings;
			VkApplicationInfo application = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
			application.apiVersion = VK_API_VERSION_1_3;
			VkInstanceCreateInfo instanceInfo = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
			instanceInfo.pApplicationInfo = &application;
			if (validated)
			{
				instanceInfo.pNext = &features;
				instanceInfo.enabledLayerCount = 1;
				instanceInfo.ppEnabledLayerNames = &validation;
				instanceInfo.enabledExtensionCount = 2;
				instanceInfo.ppEnabledExtensionNames = extensions;
			}
			if (Load<PFN_vkCreateInstance>("vkCreateInstance")(&instanceInfo, nullptr, &instance) != VK_SUCCESS)
				return false;
			if (validated)
			{
				VkDebugUtilsMessengerCreateInfoEXT info = { VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT };
				info.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
				info.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
				info.pfnUserCallback = &OnMessage;
				info.pUserData = this;
				Load<PFN_vkCreateDebugUtilsMessengerEXT>("vkCreateDebugUtilsMessengerEXT")(instance, &info, nullptr, &messenger);
			}

			const auto enumerateDevices = Load<PFN_vkEnumeratePhysicalDevices>("vkEnumeratePhysicalDevices");
			enumerateDevices(instance, &count, nullptr);
			std::vector<VkPhysicalDevice> devices(count);
			enumerateDevices(instance, &count, devices.data());
			for (VkPhysicalDevice candidate : devices)
				if (CreateDevice(candidate))
					return true;
			return false;
		}

		bool CreateDevice(VkPhysicalDevice _candidate)
		{
			VkPhysicalDeviceProperties properties = {};
			Load<PFN_vkGetPhysicalDeviceProperties>("vkGetPhysicalDeviceProperties")(_candidate, &properties);
			if (properties.apiVersion < VK_API_VERSION_1_3)    // vkCmdBeginRendering
				return false;

			std::uint32_t count = 0;
			const auto getFamilies = Load<PFN_vkGetPhysicalDeviceQueueFamilyProperties>("vkGetPhysicalDeviceQueueFamilyProperties");
			getFamilies(_candidate, &count, nullptr);
			std::vector<VkQueueFamilyProperties> families(count);
			getFamilies(_candidate, &count, families.data());
			queueFamily = 0;
			while (queueFamily < count && (families[queueFamily].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0)
				++queueFamily;
			if (queueFamily == count)
				return false;

			const float priority = 1.0f;
			VkDeviceQueueCreateInfo queueInfo = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
			queueInfo.queueFamilyIndex = queueFamily;
			queueInfo.queueCount = 1;
			queueInfo.pQueuePriorities = &priority;
			VkPhysicalDeviceVulkan13Features features = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
			features.dynamicRendering = VK_TRUE;
			VkDeviceCreateInfo info = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
			info.pNext = &features;
			info.queueCreateInfoCount = 1;
			info.pQueueCreateInfos = &queueInfo;
			if (Load<PFN_vkCreateDevice>("vkCreateDevice")(_candidate, &info, nullptr, &device) != VK_SUCCESS)
				return false;

			physicalDevice = _candidate;
			Load<PFN_vkGetPhysicalDeviceMemoryProperties>("vkGetPhysicalDeviceMemoryProperties")(_candidate, &memory);
#define RV_TEST_VK_LOAD(_name) _name = Load<PFN_vk##_name>("vk" #_name);
			RV_TEST_VK_FUNCTIONS(RV_TEST_VK_LOAD)
			GetDeviceQueue(device, queueFamily, 0, &queue);
			return true;
		}

		static Device& Get()
		{
			static Device device;
			return device;
		}
	};

	struct VulkanTarget : TargetBase
	{
		static constexpr int      SlotCount = 2;
		static constexpr VkFormat Format = VK_FORMAT_R8G8B8A8_UNORM;

		struct Image
		{
			VkImage        image = VK_NULL_HANDLE;
			VkDeviceMemory memory = VK_NULL_HANDLE;
			VkImageView    view = VK_NULL_HANDLE;
		};
		struct Buffer
		{
			VkBuffer       buffer = VK_NULL_HANDLE;
			VkDeviceMemory memory = VK_NULL_HANDLE;
			void*          data = nullptr;
		};
		struct Slot
		{
			VkCommandBuffer commands = VK_NULL_HANDLE;
			Image           target;
			Buffer          readback;
			VkFramebuffer   framebuffer = VK_NULL_HANDLE;
			bool            recorded = false;
		};

		Device&            vk = Device::Get();
		bool               useRenderPass = false;    // Create보다 먼저 정한다
		VkRenderPass       renderPass = VK_NULL_HANDLE;
		VkCommandPool      pool = VK_NULL_HANDLE;
		Slot               slots[SlotCount];
		std::vector<Image> appTextures;
		int                errorsBefore = vk.errors;
		std::uint32_t      framesInFlight = SlotCount;
		VulkanRenderer     renderer;

		static bool IsAvailable() { return Device::Get().ready; }

		VulkanTarget() = default;
		VulkanTarget(const VulkanTarget&) = delete;
		VulkanTarget& operator=(const VulkanTarget&) = delete;
		~VulkanTarget()
		{
			if (!vk.ready)
				return;
			vk.DeviceWaitIdle(vk.device);
			for (Slot& slot : slots)
			{
				vk.DestroyFramebuffer(vk.device, slot.framebuffer, nullptr);
				Destroy(slot.target);
				Destroy(slot.readback);
			}
			for (Image& image : appTextures)
				Destroy(image);
			vk.DestroyRenderPass(vk.device, renderPass, nullptr);
			vk.DestroyCommandPool(vk.device, pool, nullptr);
		}

		void Destroy(Image& _image)
		{
			vk.DestroyImageView(vk.device, _image.view, nullptr);
			vk.DestroyImage(vk.device, _image.image, nullptr);
			vk.FreeMemory(vk.device, _image.memory, nullptr);
		}
		void Destroy(Buffer& _buffer)
		{
			vk.DestroyBuffer(vk.device, _buffer.buffer, nullptr);
			vk.FreeMemory(vk.device, _buffer.memory, nullptr);
		}

		VkDeviceMemory Allocate(const VkMemoryRequirements& _requirements, VkMemoryPropertyFlags _properties)
		{
			VkMemoryAllocateInfo info = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
			info.allocationSize = _requirements.size;
			while (info.memoryTypeIndex < vk.memory.memoryTypeCount && ((_requirements.memoryTypeBits & (1u << info.memoryTypeIndex)) == 0
				|| (vk.memory.memoryTypes[info.memoryTypeIndex].propertyFlags & _properties) != _properties))
				++info.memoryTypeIndex;
			VkDeviceMemory memory = VK_NULL_HANDLE;
			vk.AllocateMemory(vk.device, &info, nullptr, &memory);
			return memory;
		}

		Image CreateImage(int _width, int _height, VkImageUsageFlags _usage)
		{
			Image created;
			VkImageCreateInfo info = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
			info.imageType = VK_IMAGE_TYPE_2D;
			info.format = Format;
			info.extent = { static_cast<std::uint32_t>(_width), static_cast<std::uint32_t>(_height), 1 };
			info.mipLevels = info.arrayLayers = 1;
			info.samples = VK_SAMPLE_COUNT_1_BIT;
			info.usage = _usage;
			vk.CreateImage(vk.device, &info, nullptr, &created.image);
			VkMemoryRequirements requirements = {};
			vk.GetImageMemoryRequirements(vk.device, created.image, &requirements);
			created.memory = Allocate(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
			vk.BindImageMemory(vk.device, created.image, created.memory, 0);
			VkImageViewCreateInfo viewInfo = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
			viewInfo.image = created.image;
			viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
			viewInfo.format = Format;
			viewInfo.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
			vk.CreateImageView(vk.device, &viewInfo, nullptr, &created.view);
			return created;
		}

		Buffer CreateBuffer(VkDeviceSize _size, VkBufferUsageFlags _usage)
		{
			Buffer created;
			VkBufferCreateInfo info = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
			info.size = _size;
			info.usage = _usage;
			vk.CreateBuffer(vk.device, &info, nullptr, &created.buffer);
			VkMemoryRequirements requirements = {};
			vk.GetBufferMemoryRequirements(vk.device, created.buffer, &requirements);
			created.memory = Allocate(requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
			vk.BindBufferMemory(vk.device, created.buffer, created.memory, 0);
			vk.MapMemory(vk.device, created.memory, 0, VK_WHOLE_SIZE, 0, &created.data);
			return created;
		}

		void Transition(VkCommandBuffer _commands, VkImage _image, VkImageLayout _before, VkImageLayout _after,
			VkPipelineStageFlags _beforeStage, VkAccessFlags _beforeAccess, VkPipelineStageFlags _afterStage, VkAccessFlags _afterAccess)
		{
			VkImageMemoryBarrier barrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
			barrier.srcAccessMask = _beforeAccess;
			barrier.dstAccessMask = _afterAccess;
			barrier.oldLayout = _before;
			barrier.newLayout = _after;
			barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			barrier.image = _image;
			barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
			vk.CmdPipelineBarrier(_commands, _beforeStage, _afterStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
		}

		bool Create(int _size)
		{
			Resize(_size);
			if (!vk.ready)
				return false;

			VkCommandPoolCreateInfo poolInfo = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
			poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
			poolInfo.queueFamilyIndex = vk.queueFamily;
			if (vk.CreateCommandPool(vk.device, &poolInfo, nullptr, &pool) != VK_SUCCESS)
				return false;

			if (useRenderPass)
			{
				VkAttachmentDescription attachment = {};
				attachment.format = Format;
				attachment.samples = VK_SAMPLE_COUNT_1_BIT;
				attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
				attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
				attachment.initialLayout = attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
				const VkAttachmentReference reference = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
				VkSubpassDescription subpass = {};
				subpass.colorAttachmentCount = 1;
				subpass.pColorAttachments = &reference;
				VkRenderPassCreateInfo info = { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
				info.attachmentCount = info.subpassCount = 1;
				info.pAttachments = &attachment;
				info.pSubpasses = &subpass;
				if (vk.CreateRenderPass(vk.device, &info, nullptr, &renderPass) != VK_SUCCESS)
					return false;
			}

			for (Slot& slot : slots)
			{
				VkCommandBufferAllocateInfo info = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
				info.commandPool = pool;
				info.commandBufferCount = 1;
				if (vk.AllocateCommandBuffers(vk.device, &info, &slot.commands) != VK_SUCCESS)
					return false;
				slot.target = CreateImage(_size, _size, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
				slot.readback = CreateBuffer(static_cast<VkDeviceSize>(_size) * _size * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
				if (slot.target.view == VK_NULL_HANDLE || slot.readback.data == nullptr)
					return false;
				if (useRenderPass)
				{
					VkFramebufferCreateInfo framebuffer = { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
					framebuffer.renderPass = renderPass;
					framebuffer.attachmentCount = framebuffer.layers = 1;
					framebuffer.pAttachments = &slot.target.view;
					framebuffer.width = framebuffer.height = static_cast<std::uint32_t>(_size);
					if (vk.CreateFramebuffer(vk.device, &framebuffer, nullptr, &slot.framebuffer) != VK_SUCCESS)
						return false;
				}
			}

			VulkanRendererDesc desc;
			desc.getInstanceProcAddr = vk.getInstanceProcAddr;
			desc.instance = vk.instance;
			desc.physicalDevice = vk.physicalDevice;
			desc.device = vk.device;
			desc.renderPass = renderPass;
			desc.colorFormat = Format;
			desc.framesInFlight = framesInFlight;
			return renderer.Initialize(desc);
		}

		bool Begin(Slot& _slot)
		{
			VkCommandBufferBeginInfo info = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
			info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
			return vk.BeginCommandBuffer(_slot.commands, &info) == VK_SUCCESS;
		}

		bool Record(int _slot, const DrawData& _data, std::uint32_t _window = 0)
		{
			Slot& slot = slots[_slot];
			if (!Begin(slot))
				return false;
			renderer.Prepare(_data, slot.commands, _window);
			Transition(slot.commands, slot.target.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
				VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT);

			const VkClearValue clear = { { { 0, 0, 0, 1 } } };
			const VkRect2D area = { { 0, 0 }, { static_cast<std::uint32_t>(size), static_cast<std::uint32_t>(size) } };
			if (useRenderPass)
			{
				VkRenderPassBeginInfo info = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
				info.renderPass = renderPass;
				info.framebuffer = slot.framebuffer;
				info.renderArea = area;
				info.clearValueCount = 1;
				info.pClearValues = &clear;
				vk.CmdBeginRenderPass(slot.commands, &info, VK_SUBPASS_CONTENTS_INLINE);
				renderer.Render(_data, slot.commands);
				vk.CmdEndRenderPass(slot.commands);
			}
			else
			{
				VkRenderingAttachmentInfo attachment = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
				attachment.imageView = slot.target.view;
				attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
				attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
				attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
				attachment.clearValue = clear;
				VkRenderingInfo info = { VK_STRUCTURE_TYPE_RENDERING_INFO };
				info.renderArea = area;
				info.layerCount = 1;
				info.colorAttachmentCount = 1;
				info.pColorAttachments = &attachment;
				vk.CmdBeginRendering(slot.commands, &info);
				renderer.Render(_data, slot.commands);
				vk.CmdEndRendering(slot.commands);
			}

			Transition(slot.commands, slot.target.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
				VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
			VkBufferImageCopy region = {};
			region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
			region.imageExtent = { static_cast<std::uint32_t>(size), static_cast<std::uint32_t>(size), 1 };
			vk.CmdCopyImageToBuffer(slot.commands, slot.target.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, slot.readback.buffer, 1, &region);
			VkMemoryBarrier toHost = { VK_STRUCTURE_TYPE_MEMORY_BARRIER };
			toHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
			toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
			vk.CmdPipelineBarrier(slot.commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &toHost, 0, nullptr, 0, nullptr);
			slot.recorded = vk.EndCommandBuffer(slot.commands) == VK_SUCCESS;
			return slot.recorded;
		}

		bool Execute()
		{
			for (Slot& slot : slots)
			{
				if (!slot.recorded)
					continue;
				VkSubmitInfo info = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
				info.commandBufferCount = 1;
				info.pCommandBuffers = &slot.commands;
				if (vk.QueueSubmit(vk.queue, 1, &info, VK_NULL_HANDLE) != VK_SUCCESS)
					return false;
				slot.recorded = false;
			}
			return vk.DeviceWaitIdle(vk.device) == VK_SUCCESS;
		}

		bool Read(int _slot)
		{
			std::memcpy(pixels.data(), slots[_slot].readback.data, pixels.size() * sizeof(Color));
			return true;
		}

		bool Render(const DrawData& _data) { return Record(0, _data) && Execute() && Read(0); }

		TextureId AddTexture(int _width, int _height, const Color* _texels)
		{
			const std::size_t bytes = static_cast<std::size_t>(_width) * _height * sizeof(Color);
			Buffer upload = CreateBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
			const Image image = CreateImage(_width, _height, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
			appTextures.push_back(image);
			std::memcpy(upload.data, _texels, bytes);

			Slot& slot = slots[0];
			if (!Begin(slot))
				return InvalidTexture;
			Transition(slot.commands, image.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
				VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
			VkBufferImageCopy region = {};
			region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
			region.imageExtent = { static_cast<std::uint32_t>(_width), static_cast<std::uint32_t>(_height), 1 };
			vk.CmdCopyBufferToImage(slot.commands, upload.buffer, image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
			Transition(slot.commands, image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
				VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
			slot.recorded = vk.EndCommandBuffer(slot.commands) == VK_SUCCESS;
			const bool executed = Execute();
			Destroy(upload);
			return executed ? VulkanRenderer::ToTextureId(image.view) : InvalidTexture;
		}

		int GetErrorCount() const { return vk.errors - errorsBefore; }
	};
}

RENDERER_TESTS(Vulkan, VulkanTarget)

TEST(Vulkan, FramesInFlightAreIndependent)
{
	if (!VulkanTarget::IsAvailable())
		SKIP("no Vulkan 1.3 driver");
	FramesInFlightAreIndependent<VulkanTarget>();
}

TEST(Vulkan, WindowsAreIndependent)
{
	if (!VulkanTarget::IsAvailable())
		SKIP("no Vulkan 1.3 driver");
	FramesInFlightAreIndependent<VulkanTarget>(true);
}

TEST(Vulkan, MatchesDX11)
{
	if (!VulkanTarget::IsAvailable())
		SKIP("no Vulkan 1.3 driver");
	MatchesDX11<VulkanTarget>();
}

TEST(Vulkan, DrawsInsideRenderPass)
{
	if (!VulkanTarget::IsAvailable())
		SKIP("no Vulkan 1.3 driver");
	VulkanTarget target;
	target.useRenderPass = true;
	Context context;
	REQUIRE(target.Create(64));
	REQUIRE(DrawFrame(target, context, [](DrawList& _list) { _list.AddRectFilled({ 10, 20, 30, 8 }, Orange); }));
	CHECK(CountWrong(target, Orange, [](int _x, int _y) { return _x >= 10 && _x < 40 && _y >= 20 && _y < 28; }) == 0);
	CHECK(target.GetErrorCount() == 0);
}

// 렌더러가 남기고 간 것이 없는지. 검증 계층은 디바이스를 지울 때 남은 것을 알리므로 디바이스를 따로 만든다.
TEST(Vulkan, DestroysEverything)
{
	if (!VulkanTarget::IsAvailable())
		SKIP("no Vulkan 1.3 driver");
	Device own;
	REQUIRE(own.ready);
	{
		VulkanRendererDesc desc;
		desc.getInstanceProcAddr = own.getInstanceProcAddr;
		desc.instance = own.instance;
		desc.physicalDevice = own.physicalDevice;
		desc.device = own.device;
		VulkanRenderer renderer;
		REQUIRE(renderer.Initialize(desc));

		VkCommandPoolCreateInfo poolInfo = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
		poolInfo.queueFamilyIndex = own.queueFamily;
		VkCommandPool pool = VK_NULL_HANDLE;
		REQUIRE(own.CreateCommandPool(own.device, &poolInfo, nullptr, &pool) == VK_SUCCESS);
		VkCommandBufferAllocateInfo allocation = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
		allocation.commandPool = pool;
		allocation.commandBufferCount = 1;
		VkCommandBuffer commands = VK_NULL_HANDLE;
		REQUIRE(own.AllocateCommandBuffers(own.device, &allocation, &commands) == VK_SUCCESS);
		VkCommandBufferBeginInfo begin = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
		REQUIRE(own.BeginCommandBuffer(commands, &begin) == VK_SUCCESS);
		Context context;
		context.BeginFrame(0.0f, { 64, 64 });
		context.GetDrawList().AddRectFilled({ 0, 0, 8, 8 }, Red);
		context.EndFrame();
		renderer.Prepare(context.GetDrawData(), commands);
		renderer.Prepare(context.GetDrawData(), commands, 2);
		own.EndCommandBuffer(commands);
		own.DestroyCommandPool(own.device, pool, nullptr);
	}
	own.DestroyDevice(own.device, nullptr);
	own.device = VK_NULL_HANDLE;
	CHECK(own.errors == 0);
}
