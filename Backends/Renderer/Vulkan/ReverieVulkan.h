#pragma once
#include <cstdint>
#include <memory>

#include <vulkan/vulkan_core.h>

#include "ReverieGUI/DrawList.h"

namespace Reverie
{
	struct VulkanRendererDesc
	{
		// Vulkan을 링크하지 않고 이것으로 필요한 함수를 찾는다. vulkan-1을 링크한 앱은 vkGetInstanceProcAddr을 그대로 준다.
		PFN_vkGetInstanceProcAddr getInstanceProcAddr = nullptr;
		VkInstance                instance = VK_NULL_HANDLE;
		VkPhysicalDevice          physicalDevice = VK_NULL_HANDLE;
		VkDevice                  device = VK_NULL_HANDLE;

		// 그릴 곳. renderPass를 주면 그 렌더 패스에서, 주지 않으면 vkCmdBeginRendering 안에서 colorFormat에 그린다.
		VkRenderPass              renderPass = VK_NULL_HANDLE;
		std::uint32_t             subpass = 0;
		VkFormat                  colorFormat = VK_FORMAT_R8G8B8A8_UNORM;
		VkSampleCountFlagBits     samples = VK_SAMPLE_COUNT_1_BIT;

		// GPU가 아직 끝내지 않은 채로 쌓일 수 있는 프레임의 최대 개수. 프레임마다 버퍼를 따로 둔다.
		std::uint32_t             framesInFlight = 2;
	};

	// DrawData를 Vulkan으로 그린다. 창, 디바이스, 큐, 스왑체인은 만들지 않고 앱의 것을 쓴다.
	// 텍스처 번호가 겹치지 않도록 Context 하나에 렌더러 하나를 쓴다.
	// GPU가 이 렌더러의 명령을 모두 끝낸 뒤, 디바이스보다 먼저 지워야 한다.
	//
	// 렌더링 중에는 텍스처를 복사할 수 없으므로 둘로 나뉜다. EndFrame마다 Prepare를 한 번 부르고 그 명령 버퍼를 반드시 실행한다.
	//   renderer.Prepare(drawData, commandBuffer);
	//   vkCmdBeginRendering(commandBuffer, ...);      // 또는 vkCmdBeginRenderPass
	//   renderer.Render(drawData, commandBuffer);
	//   vkCmdEndRendering(commandBuffer);
	class VulkanRenderer
	{
	public:
		VulkanRenderer();
		~VulkanRenderer();

		VulkanRenderer(const VulkanRenderer&) = delete;
		VulkanRenderer& operator=(const VulkanRenderer&) = delete;

		// 파이프라인을 만든다. 실패하면 false.
		[[nodiscard]] bool Initialize(const VulkanRendererDesc& _desc);

		// 텍스처 요청을 처리하고 정점을 올린다. 렌더링 밖에서 부른다.
		// framesInFlight번 전의 Prepare를 부른 프레임은 GPU가 끝낸 상태여야 한다. 보통 앱이 펜스로 이미 기다린다.
		// 화면 크기가 0이어도 텍스처 요청은 한 번만 나오므로, 최소화된 동안에도 불러야 한다.
		//
		// 앱의 창 밖으로 나간 창(Context::GetDetachedWindows)도 그리려면 OS 창마다 다른 _target을 준다. 0은 앱의 창이다.
		// 버퍼와 프레임을 _target마다 따로 두므로 위의 규칙도 _target마다 따로 지키면 된다. 번호는 0부터 빈틈없이 쓰고 닫힌 창의 것을 다시 쓴다.
		void Prepare(const DrawData& _drawData, VkCommandBuffer _commandBuffer, std::uint32_t _target = 0);

		// 바로 앞에서 Prepare한 것을 렌더링 안에서 색 첨부 하나에 그린다. 깊이 첨부는 두지 않는다. 화면 크기가 0이면 아무것도 하지 않는다.
		// 파이프라인, 뷰포트 같은 상태를 바꾸고 되돌리지 않는다.
		void Render(const DrawData& _drawData, VkCommandBuffer _commandBuffer);

		// 앱 텍스처를 AddImage에 넘길 번호로 바꾼다. 이미지는 SHADER_READ_ONLY_OPTIMAL 상태로 두고
		// GPU가 다 그릴 때까지 앱이 살려 두어야 한다.
		[[nodiscard]] static TextureId ToTextureId(VkImageView _view);

	private:
		struct Impl;
		std::unique_ptr<Impl> impl;
	};
}
