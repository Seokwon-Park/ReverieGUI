#pragma once
#include <cstdint>
#include <memory>

#include <dxgiformat.h>

#include "ReverieGUI/DrawList.h"

struct ID3D12Device;
struct ID3D12GraphicsCommandList;
struct D3D12_CPU_DESCRIPTOR_HANDLE;

namespace Reverie
{
	struct DX12RendererDesc
	{
		ID3D12Device* device = nullptr;
		DXGI_FORMAT   colorFormat = DXGI_FORMAT_R8G8B8A8_UNORM;    // 그릴 렌더 타깃의 형식
		std::uint32_t sampleCount = 1;

		// GPU가 아직 끝내지 않은 채로 쌓일 수 있는 프레임의 최대 개수. 프레임마다 버퍼를 따로 둔다.
		std::uint32_t framesInFlight = 2;
	};

	// DrawData를 DirectX 12로 그린다. 창, 디바이스, 큐, 스왑체인은 만들지 않고 앱의 것을 쓴다.
	// 텍스처 번호가 겹치지 않도록 Context 하나에 렌더러 하나를 쓴다.
	// GPU가 이 렌더러의 명령을 모두 끝낸 뒤에 지워야 한다.
	class DX12Renderer
	{
	public:
		DX12Renderer();
		~DX12Renderer();

		DX12Renderer(const DX12Renderer&) = delete;
		DX12Renderer& operator=(const DX12Renderer&) = delete;

		// 셰이더와 파이프라인을 만든다. 실패하면 false.
		[[nodiscard]] bool Initialize(const DX12RendererDesc& _desc);

		// _commandList에 묶여 있는 렌더 타깃 하나에 그리는 명령을 넣는다. EndFrame마다 한 번 부르고, 그 목록은 반드시 실행한다.
		// framesInFlight번 전의 Render가 넣은 명령은 GPU가 끝낸 상태여야 한다. 보통 앱이 펜스로 이미 기다린다.
		// 화면 크기가 0이면 그리지 않고 텍스처 요청만 처리하므로, 최소화된 동안에도 불러야 한다.
		// 깊이 버퍼는 묶지 않는다. 텍스처를 복사하기도 하므로 BeginRenderPass 안에서는 부를 수 없다.
		// 디스크립터 힙과 루트 시그니처를 포함한 명령 목록의 상태를 바꾸고 되돌리지 않는다.
		//
		// 앱의 창 밖으로 나간 창(Context::GetDetachedWindows)도 그리려면 OS 창마다 다른 _target을 준다. 0은 앱의 창이다.
		// 버퍼와 프레임을 _target마다 따로 두므로 위의 규칙도 _target마다 따로 지키면 된다. 번호는 0부터 빈틈없이 쓰고 닫힌 창의 것을 다시 쓴다.
		void Render(const DrawData& _drawData, ID3D12GraphicsCommandList* _commandList, std::uint32_t _target = 0);

		// 앱 텍스처의 SRV를 AddImage에 넘길 번호로 바꾼다. 매 프레임 렌더러의 힙으로 복사하므로
		// 셰이더에서 보이지 않는 힙(D3D12_DESCRIPTOR_HEAP_FLAG_NONE)에 있는 것이어야 한다.
		// 텍스처는 PIXEL_SHADER_RESOURCE 상태로 두고 GPU가 다 그릴 때까지, SRV는 Render가 끝날 때까지 살려 둔다.
		[[nodiscard]] static TextureId ToTextureId(const D3D12_CPU_DESCRIPTOR_HANDLE& _view);

	private:
		struct Impl;
		std::unique_ptr<Impl> impl;   // d3d12.h를 공개 헤더에 넣지 않는다
	};
}
