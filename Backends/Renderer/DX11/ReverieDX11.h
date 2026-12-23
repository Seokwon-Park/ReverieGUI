#pragma once
#include <memory>

#include "ReverieGUI/DrawList.h"

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;

namespace Reverie
{
	// DrawData를 DirectX 11로 그린다. 창, 디바이스, 스왑체인은 만들지 않고 앱의 것을 쓴다.
	// 텍스처 번호가 겹치지 않도록 Context 하나에 렌더러 하나를 쓴다.
	class DX11Renderer
	{
	public:
		DX11Renderer();
		~DX11Renderer();

		DX11Renderer(const DX11Renderer&) = delete;
		DX11Renderer& operator=(const DX11Renderer&) = delete;

		// 셰이더와 상태 객체를 만든다. 실패하면 false. 기능 수준 10_0 이상이 필요하다.
		[[nodiscard]] bool Initialize(ID3D11Device* _device, ID3D11DeviceContext* _context);

		// 지금 묶여 있는 렌더 타깃에 그린다. EndFrame마다 한 번 부르고, 앱의 창 밖으로 나간 창이 있으면 이어서 그것마다 한 번씩 부른다.
		// 화면 크기가 0이면 그리지 않고 텍스처 요청만 처리하므로, 최소화된 동안에도 불러야 한다.
		// 파이프라인 상태(셰이더, 뷰포트, 블렌드 등)를 바꾸고 되돌리지 않는다.
		void Render(const DrawData& _drawData);

		// 앱 텍스처를 AddImage에 넘길 번호로 바꾼다. 참조를 늘리지 않으므로
		// Render가 끝날 때까지 앱이 살려 두어야 한다.
		[[nodiscard]] static TextureId ToTextureId(ID3D11ShaderResourceView* _view);

	private:
		struct Impl;
		std::unique_ptr<Impl> impl;   // d3d11.h를 공개 헤더에 넣지 않는다
	};
}
