// 소프트웨어 디바이스(WARP)를 쓰므로 GPU와 창이 필요 없고 어느 PC에서나 결과가 같다.
// 그래서 다른 백엔드의 그림을 비교하는 기준으로도 쓴다.
#pragma once
#include <cstring>
#include <vector>

#include <d3d11.h>
#include <wrl/client.h>

#include "RendererTests.h"
#include "ReverieDX11.h"

namespace Reverie::Test
{
	struct DX11Target : TargetBase
	{
		template<typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

		ComPtr<ID3D11Device>                          device;
		ComPtr<ID3D11DeviceContext>                   context;
		ComPtr<ID3D11InfoQueue>                       messages;
		ComPtr<ID3D11Texture2D>                       texture;
		ComPtr<ID3D11Texture2D>                       staging;
		ComPtr<ID3D11RenderTargetView>                view;
		std::vector<ComPtr<ID3D11ShaderResourceView>> appTextures;
		DX11Renderer                                  renderer;

		static bool IsAvailable() { return true; }

		bool Create(int _size)
		{
			Resize(_size);
			// 디버그 계층은 Windows의 "그래픽 도구" 기능을 설치한 PC에만 있다
			if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_DEBUG, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context))
				&& FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)))
				return false;
			device.As(&messages);

			D3D11_TEXTURE2D_DESC desc = {};
			desc.Width = desc.Height = static_cast<UINT>(_size);
			desc.MipLevels = desc.ArraySize = 1;
			desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			desc.SampleDesc.Count = 1;
			desc.BindFlags = D3D11_BIND_RENDER_TARGET;
			if (FAILED(device->CreateTexture2D(&desc, nullptr, &texture)))
				return false;
			if (FAILED(device->CreateRenderTargetView(texture.Get(), nullptr, &view)))
				return false;

			desc.BindFlags = 0;
			desc.Usage = D3D11_USAGE_STAGING;
			desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
			return SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)) && renderer.Initialize(device.Get(), context.Get());
		}

		bool Render(const DrawData& _data)
		{
			constexpr float Clear[4] = { 0, 0, 0, 1 };
			context->ClearRenderTargetView(view.Get(), Clear);
			context->OMSetRenderTargets(1, view.GetAddressOf(), nullptr);
			renderer.Render(_data);
			context->CopyResource(staging.Get(), texture.Get());

			D3D11_MAPPED_SUBRESOURCE mapped = {};
			if (FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
				return false;
			for (int y = 0; y < size; ++y)
				std::memcpy(&pixels[static_cast<std::size_t>(y) * size], static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch, size * sizeof(Color));
			context->Unmap(staging.Get(), 0);
			return true;
		}

		TextureId AddTexture(int _width, int _height, const Color* _texels)
		{
			D3D11_TEXTURE2D_DESC desc = {};
			desc.Width = static_cast<UINT>(_width);
			desc.Height = static_cast<UINT>(_height);
			desc.MipLevels = desc.ArraySize = 1;
			desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			desc.SampleDesc.Count = 1;
			desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
			const D3D11_SUBRESOURCE_DATA data = { _texels, static_cast<UINT>(_width * sizeof(Color)), 0 };
			ComPtr<ID3D11Texture2D> created;
			ComPtr<ID3D11ShaderResourceView> createdView;
			if (FAILED(device->CreateTexture2D(&desc, &data, &created)) || FAILED(device->CreateShaderResourceView(created.Get(), nullptr, &createdView)))
				return InvalidTexture;
			appTextures.push_back(createdView);
			return DX11Renderer::ToTextureId(createdView.Get());
		}

		int GetErrorCount() const { return messages ? static_cast<int>(messages->GetNumStoredMessages()) : 0; }
	};

	// _target에 그린 화면이 DX11과 같은지. 도형의 경계에서는 GPU마다 한 픽셀쯤 다를 수 있다.
	template<typename Target>
	void MatchesDX11()
	{
		constexpr int Size = 256;
		DX11Target expected;
		Target actual;
		Context expectedContext, actualContext;
		REQUIRE(expected.Create(Size));
		REQUIRE(actual.Create(Size));
		REQUIRE(expectedContext.AddFont(BuildTestFont(), TestFontSize) != nullptr);
		REQUIRE(actualContext.AddFont(BuildTestFont(), TestFontSize) != nullptr);
		for (int frame = 0; frame < 3; ++frame)    // 창과 레이아웃은 두 번째 프레임에 자리를 잡는다
		{
			DrawSampleScreen(expectedContext, static_cast<float>(Size));
			DrawSampleScreen(actualContext, static_cast<float>(Size));
			REQUIRE(expected.Render(expectedContext.GetDrawData()));
			REQUIRE(actual.Render(actualContext.GetDrawData()));
		}

		int different = 0;
		int drawn = 0;
		for (int i = 0; i < Size * Size; ++i)
		{
			const Color a = expected.pixels[i], b = actual.pixels[i];
			drawn += !(a == Black);
			different += std::abs(a.R() - b.R()) > 2 || std::abs(a.G() - b.G()) > 2 || std::abs(a.B() - b.B()) > 2 || std::abs(a.A() - b.A()) > 2;
		}
		CHECK(drawn > Size * Size / 10);
		if (different > 0)
			std::printf("    %d pixels differ from DX11\n", different);
		CHECK(different <= 16);
		CHECK(actual.GetErrorCount() == 0);
	}
}
