// 소프트웨어 디바이스(WARP)로 작은 텍스처에 그리고 픽셀을 읽어 비교한다.
// GPU와 창이 필요 없고 어느 PC에서나 결과가 같다.
#include <cmath>
#include <cstring>
#include <vector>

#include <d3d11.h>
#include <wrl/client.h>

#include "ReverieDX11.h"
#include "ReverieGUI/ReverieGUI.h"
#include "TestFont.h"
#include "TestFramework.h"

using namespace Reverie;
using Microsoft::WRL::ComPtr;

namespace
{
	constexpr UINT TargetSize = 64;

	struct Target
	{
		ComPtr<ID3D11Device>           device;
		ComPtr<ID3D11DeviceContext>    context;
		ComPtr<ID3D11Texture2D>        texture;
		ComPtr<ID3D11Texture2D>        staging;
		ComPtr<ID3D11RenderTargetView> view;
		std::vector<Color>             pixels = std::vector<Color>(TargetSize * TargetSize);

		bool Create()
		{
			if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)))
				return false;

			D3D11_TEXTURE2D_DESC desc = {};
			desc.Width = desc.Height = TargetSize;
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
			return SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging));
		}

		// 검은 바탕에 그리고 픽셀을 읽어 온다
		bool Render(DX11Renderer& _renderer, const DrawData& _data)
		{
			constexpr float Clear[4] = { 0, 0, 0, 1 };
			context->ClearRenderTargetView(view.Get(), Clear);
			context->OMSetRenderTargets(1, view.GetAddressOf(), nullptr);
			_renderer.Render(_data);
			context->CopyResource(staging.Get(), texture.Get());

			D3D11_MAPPED_SUBRESOURCE mapped = {};
			if (FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
				return false;
			for (UINT y = 0; y < TargetSize; ++y)
				std::memcpy(&pixels[y * TargetSize], static_cast<const std::uint8_t*>(mapped.pData) + y * mapped.RowPitch, TargetSize * sizeof(Color));
			context->Unmap(staging.Get(), 0);
			return true;
		}

		Color At(int _x, int _y) const { return pixels[static_cast<std::size_t>(_y) * TargetSize + _x]; }
	};

	template<typename Func>
	bool DrawFrame(Target& _target, DX11Renderer& _renderer, Context& _context, Func _draw)
	{
		_context.BeginFrame(0.0f, { static_cast<float>(TargetSize), static_cast<float>(TargetSize) });
		_draw(_context.GetDrawList());
		_context.EndFrame();
		return _target.Render(_renderer, _context.GetDrawData());
	}

	constexpr Color Red = Color::FromBytes(255, 0, 0);
	constexpr Color Green = Color::FromBytes(0, 255, 0);
	constexpr Color Orange = Color::FromBytes(200, 100, 50);
}

TEST(DX11, RectCoversExactPixels)
{
	Target target;
	DX11Renderer renderer;
	Context context;
	REQUIRE(target.Create());
	REQUIRE(renderer.Initialize(target.device.Get(), target.context.Get()));
	REQUIRE(DrawFrame(target, renderer, context, [](DrawList& _list) { _list.AddRectFilled({ 10, 20, 30, 8 }, Orange); }));

	int wrong = 0;
	for (int y = 0; y < static_cast<int>(TargetSize); ++y)
	{
		for (int x = 0; x < static_cast<int>(TargetSize); ++x)
		{
			const bool inside = x >= 10 && x < 40 && y >= 20 && y < 28;
			wrong += !(target.At(x, y) == (inside ? Orange : Black));
		}
	}
	CHECK(wrong == 0);    // 위치, 크기, 위아래 방향, 색 채널 순서
}

TEST(DX11, ClipRectLimitsPixels)
{
	Target target;
	DX11Renderer renderer;
	Context context;
	REQUIRE(target.Create());
	REQUIRE(renderer.Initialize(target.device.Get(), target.context.Get()));
	REQUIRE(DrawFrame(target, renderer, context, [](DrawList& _list)
	{
		_list.PushClipRect({ 8, 8, 16, 16 });
		_list.AddRectFilled({ 0, 0, 64, 64 }, Red);
		_list.PopClipRect();
		_list.AddRectFilled({ 40, 40, 4, 4 }, Green);
	}));
	CHECK(target.At(7, 8) == Black);
	CHECK(target.At(8, 8) == Red);
	CHECK(target.At(23, 23) == Red);
	CHECK(target.At(24, 23) == Black);
	CHECK(target.At(41, 41) == Green);    // Pop한 뒤에는 잘리지 않는다
}

TEST(DX11, LaterShapesAreOnTopAndBlend)
{
	Target target;
	DX11Renderer renderer;
	Context context;
	REQUIRE(target.Create());
	REQUIRE(renderer.Initialize(target.device.Get(), target.context.Get()));
	REQUIRE(DrawFrame(target, renderer, context, [](DrawList& _list)
	{
		_list.AddRectFilled({ 0, 0, 32, 32 }, Red);
		_list.AddRectFilled({ 0, 0, 16, 16 }, Green);
		_list.AddRectFilled({ 16, 16, 16, 16 }, Color::FromBytes(0, 0, 255, 128));
	}));
	CHECK(target.At(4, 4) == Green);
	const Color blended = target.At(20, 20);
	CHECK(std::abs(blended.R() - 127) <= 1 && blended.G() == 0 && std::abs(blended.B() - 128) <= 1);
	CHECK(blended.A() == 255);
}

TEST(DX11, RoundedCornersAndBorders)
{
	Target target;
	DX11Renderer renderer;
	Context context;
	REQUIRE(target.Create());
	REQUIRE(renderer.Initialize(target.device.Get(), target.context.Get()));
	REQUIRE(DrawFrame(target, renderer, context, [](DrawList& _list)
	{
		_list.AddRectFilled({ 0, 0, 30, 30 }, Red, 10.0f);
		_list.AddRect({ 32, 32, 30, 30 }, Green, 0.0f, 2.0f);
	}));
	CHECK(target.At(0, 0) == Black && target.At(29, 0) == Black && target.At(0, 29) == Black && target.At(29, 29) == Black);
	CHECK(target.At(15, 0) == Red && target.At(0, 15) == Red && target.At(15, 15) == Red);
	CHECK(target.At(32, 32) == Green && target.At(33, 33) == Green && target.At(61, 61) == Green);
	CHECK(target.At(34, 34) == Black && target.At(47, 47) == Black);
	CHECK(target.At(62, 47) == Black && target.At(31, 47) == Black);
}

TEST(DX11, AppTextureIsDrawnUpright)
{
	Target target;
	DX11Renderer renderer;
	Context context;
	REQUIRE(target.Create());
	REQUIRE(renderer.Initialize(target.device.Get(), target.context.Get()));

	const Color texels[4] = { Red, Green, Orange, White };    // 왼쪽 위, 오른쪽 위, 왼쪽 아래, 오른쪽 아래
	D3D11_TEXTURE2D_DESC desc = {};
	desc.Width = desc.Height = 2;
	desc.MipLevels = desc.ArraySize = 1;
	desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	desc.SampleDesc.Count = 1;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	const D3D11_SUBRESOURCE_DATA data = { texels, 2 * sizeof(Color), 0 };
	ComPtr<ID3D11Texture2D> texture;
	ComPtr<ID3D11ShaderResourceView> view;
	REQUIRE(SUCCEEDED(target.device->CreateTexture2D(&desc, &data, &texture)));
	REQUIRE(SUCCEEDED(target.device->CreateShaderResourceView(texture.Get(), nullptr, &view)));

	REQUIRE(DrawFrame(target, renderer, context, [&](DrawList& _list)
	{
		_list.AddImage(DX11Renderer::ToTextureId(view.Get()), { 0, 0, 64, 64 });
	}));
	CHECK(target.At(2, 2) == Red);
	CHECK(target.At(61, 2) == Green);
	CHECK(target.At(2, 61) == Orange);
	CHECK(target.At(61, 61) == White);
}

TEST(DX11, TextCoversExactPixels)
{
	Target target;
	DX11Renderer renderer;
	Context context;
	REQUIRE(target.Create());
	REQUIRE(renderer.Initialize(target.device.Get(), target.context.Get()));
	Font* font = context.AddFont(Test::BuildTestFont(), Test::TestFontSize);
	REQUIRE(font != nullptr);

	const auto countWrong = [&](auto _isInside)
	{
		int wrong = 0;
		for (int y = 0; y < static_cast<int>(TargetSize); ++y)
			for (int x = 0; x < static_cast<int>(TargetSize); ++x)
				wrong += !(target.At(x, y) == (_isInside(x, y) ? Orange : Black));
		return wrong;
	};
	const auto inA = [](int _x, int _y) { return _x >= 11 && _x < 19 && _y >= 22 && _y < 32; };
	const auto inB = [](int _x, int _y) { return _x >= 20 && _x < 28 && _y >= 28 && _y < 32; };

	REQUIRE(DrawFrame(target, renderer, context, [&](DrawList& _list) { _list.AddText(*font, { 10, 20 }, Orange, "A"); }));
	CHECK(countWrong(inA) == 0);

	// 이미 만든 텍스처에 B만 더해진다. A는 그대로 남아 있어야 한다.
	REQUIRE(DrawFrame(target, renderer, context, [&](DrawList& _list) { _list.AddText(*font, { 10, 20 }, Orange, "AB"); }));
	CHECK(countWrong([&](int _x, int _y) { return inA(_x, _y) || inB(_x, _y); }) == 0);
}

TEST(DX11, BuffersGrowAcrossFrames)
{
	Target target;
	DX11Renderer renderer;
	Context context;
	REQUIRE(target.Create());
	REQUIRE(renderer.Initialize(target.device.Get(), target.context.Get()));
	for (int count : { 1, 5000, 3 })
	{
		REQUIRE(DrawFrame(target, renderer, context, [&](DrawList& _list)
		{
			for (int i = 0; i < count - 1; ++i)
				_list.AddRectFilled({ 0, 0, 8, 8 }, Red);
			_list.AddRectFilled({ 0, 0, 8, 8 }, Green);    // 마지막 것이 보여야 한다
		}));
		CHECK(target.At(4, 4) == Green);
	}
}

TEST(DX11, ZeroSizeFrameStillCreatesTextures)
{
	// 최소화된 채로 시작한 앱. 흰 텍스처 요청은 이 프레임에만 나온다.
	Target target;
	DX11Renderer renderer;
	Context context;
	REQUIRE(target.Create());
	REQUIRE(renderer.Initialize(target.device.Get(), target.context.Get()));
	context.BeginFrame(0.0f, { 0, 0 });
	context.GetDrawList().AddRectFilled({ 0, 0, 8, 8 }, Red);
	context.EndFrame();
	renderer.Render(context.GetDrawData());
	REQUIRE(DrawFrame(target, renderer, context, [](DrawList& _list) { _list.AddRectFilled({ 0, 0, 8, 8 }, Red); }));
	CHECK(target.At(4, 4) == Red);
}
