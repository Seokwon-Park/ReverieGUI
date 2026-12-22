// 창과 DX11 디바이스를 만들고 ReverieGUI로 그린다.
// 창, 디바이스, 스왑체인은 앱의 것이고 ReverieGUI는 받아서 쓰기만 한다.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <Windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <wrl/client.h>

#include <ReverieDX11.h>
#include <ReverieGUI/ReverieGUI.h>
#include <ReverieWin32.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

using Microsoft::WRL::ComPtr;

namespace
{
	LRESULT CALLBACK WindowProc(HWND _window, UINT _message, WPARAM _wParam, LPARAM _lParam)
	{
		if (auto* platform = reinterpret_cast<Reverie::Win32Platform*>(GetWindowLongPtrW(_window, GWLP_USERDATA)))
			platform->HandleMessage(_window, _message, _wParam, _lParam);

		if (_message == WM_DESTROY)
		{
			PostQuitMessage(0);
			return 0;
		}
		return DefWindowProcW(_window, _message, _wParam, _lParam);
	}

	HWND CreateMainWindow()
	{
		// 배율이 100%가 아닌 모니터에서도 좌표 1이 실제 픽셀 1이 되게 한다
		SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

		WNDCLASSW windowClass = {};
		windowClass.lpfnWndProc = WindowProc;
		windowClass.hInstance = GetModuleHandleW(nullptr);
		windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
		windowClass.lpszClassName = L"ReverieGUI.Example";
		if (RegisterClassW(&windowClass) == 0)
			return nullptr;

		return CreateWindowExW(0, windowClass.lpszClassName, L"ReverieGUI Example", WS_OVERLAPPEDWINDOW,
			CW_USEDEFAULT, CW_USEDEFAULT, 960, 600, nullptr, nullptr, windowClass.hInstance, nullptr);
	}

	struct Graphics
	{
		ComPtr<ID3D11Device>           device;
		ComPtr<ID3D11DeviceContext>    context;
		ComPtr<IDXGISwapChain1>        swapChain;
		ComPtr<ID3D11RenderTargetView> target;
		UINT width = 0;
		UINT height = 0;

		bool Create(HWND _window)
		{
			UINT flags = 0;
#ifdef _DEBUG
			flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
			HRESULT result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context);
			if (FAILED(result) && flags != 0)   // Windows의 "그래픽 도구"가 없으면 디버그 디바이스를 만들 수 없다
				result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context);
			if (FAILED(result))
				return false;

			ComPtr<IDXGIFactory2> factory;
			if (FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory))))
				return false;

			DXGI_SWAP_CHAIN_DESC1 desc = {};
			desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			desc.SampleDesc.Count = 1;
			desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
			desc.BufferCount = 2;
			desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
			desc.Scaling = DXGI_SCALING_NONE;
			return SUCCEEDED(factory->CreateSwapChainForHwnd(device.Get(), _window, &desc, nullptr, nullptr, &swapChain));
		}

		bool Resize(UINT _width, UINT _height)
		{
			if (target && _width == width && _height == height)
				return true;

			context->OMSetRenderTargets(0, nullptr, nullptr);   // 백 버퍼를 붙잡고 있으면 크기를 바꿀 수 없다
			target.Reset();
			if (FAILED(swapChain->ResizeBuffers(0, _width, _height, DXGI_FORMAT_UNKNOWN, 0)))
				return false;

			ComPtr<ID3D11Texture2D> backBuffer;
			if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer))))
				return false;
			if (FAILED(device->CreateRenderTargetView(backBuffer.Get(), nullptr, &target)))
				return false;

			width = _width;
			height = _height;
			return true;
		}
	};

	// Windows에 들어 있는 맑은 고딕. 글꼴 파일을 읽는 것은 라이브러리가 아니라 앱의 일이다.
	std::vector<std::uint8_t> ReadSystemFont()
	{
		wchar_t directory[MAX_PATH] = {};
		const UINT length = GetWindowsDirectoryW(directory, MAX_PATH);
		if (length == 0 || length >= MAX_PATH)
			return {};

		std::ifstream file(std::wstring(directory) + L"\\Fonts\\malgun.ttf", std::ios::binary);
		return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
	}

	struct DemoState
	{
		bool lampOn = false;
		int  count = 0;
	};

	void DrawDemo(Reverie::Context& _context, DemoState& _state)
	{
		using Reverie::Color;
		using Reverie::Rect;

		constexpr Color Panel = Color::FromBytes(38, 41, 52);
		constexpr Color Border = Color::FromBytes(70, 76, 96);
		constexpr Color LampOn = Color::FromBytes(240, 190, 90);
		constexpr Color Bar = Color::FromBytes(90, 200, 130);
		constexpr Color Text = Color::FromBytes(235, 238, 245);
		constexpr int   MaxCount = 10;

		Reverie::DrawList& draw = _context.GetDrawList();
		const Rect panel = { 40, 40, 360, 200 };
		draw.AddRectFilled(panel, Panel, 12.0f);
		draw.AddRect(panel, Border, 12.0f, 2.0f);

		// 누를 때마다 오른쪽 램프가 켜지고 꺼진다
		// ### 뒤가 ID라서 보이는 글자가 바뀌어도 같은 버튼이다
		if (Reverie::Button(_context, _state.lampOn ? "램프 끄기###Lamp" : "램프 켜기###Lamp", { 64, 64, 140, 40 }))
			_state.lampOn = !_state.lampOn;
		const Rect lamp = { 228, 64, 40, 40 };
		if (_state.lampOn)
			draw.AddRectFilled(lamp, LampOn, 20.0f);
		draw.AddRect(lamp, Border, 20.0f, 2.0f);

		// 하나씩 늘리고 줄인다
		if (Reverie::Button(_context, "추가", { 64, 124, 64, 40 }))
			_state.count = std::min(_state.count + 1, MaxCount);
		if (Reverie::Button(_context, "제거", { 140, 124, 64, 40 }))
			_state.count = std::max(_state.count - 1, 0);
		for (int i = 0; i < _state.count; ++i)
			draw.AddRectFilled({ 228.0f + 15.0f * static_cast<float>(i), 124, 10, 40 }, Bar, 3.0f);

		if (Reverie::Font* font = _context.GetDefaultFont())
		{
			const std::string text = "막대 " + std::to_string(_state.count) + "개 / 최대 " + std::to_string(MaxCount) + "개";
			draw.AddText(*font, { 64, 188 }, Text, text);
		}
	}
}

int main()
{
	const HWND window = CreateMainWindow();
	Graphics graphics;
	if (window == nullptr || !graphics.Create(window))
	{
		std::printf("창이나 DX11 디바이스를 만들지 못했다\n");
		return 1;
	}

	Reverie::Context context;
	Reverie::DX11Renderer renderer;
	if (!renderer.Initialize(graphics.device.Get(), graphics.context.Get()))
	{
		std::printf("DX11 렌더러를 초기화하지 못했다\n");
		return 1;
	}

	if (context.AddFont(ReadSystemFont(), 20.0f) == nullptr)
		std::printf("맑은 고딕을 읽지 못해 글자 없이 실행한다\n");

	Reverie::Win32Platform platform(context);
	SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&platform));
	ShowWindow(window, SW_SHOWDEFAULT);
	DemoState demo;

	auto previous = std::chrono::steady_clock::now();
	while (true)
	{
		MSG message = {};
		while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
		{
			if (message.message == WM_QUIT)
				return 0;
			TranslateMessage(&message);
			DispatchMessageW(&message);
		}

		RECT client = {};
		GetClientRect(window, &client);
		if (client.right <= 0 || client.bottom <= 0)   // 최소화됨. 메시지가 올 때까지 쉰다
		{
			WaitMessage();
			continue;
		}
		if (!graphics.Resize(static_cast<UINT>(client.right), static_cast<UINT>(client.bottom)))
		{
			std::printf("스왑체인 크기를 바꾸지 못했다\n");
			return 1;
		}

		const auto now = std::chrono::steady_clock::now();
		const float deltaTime = std::chrono::duration<float>(now - previous).count();
		previous = now;

		context.BeginFrame(deltaTime, { static_cast<float>(client.right), static_cast<float>(client.bottom) });
		DrawDemo(context, demo);
		context.EndFrame();

		constexpr float Background[4] = { 0.09f, 0.10f, 0.13f, 1.0f };
		graphics.context->ClearRenderTargetView(graphics.target.Get(), Background);
		graphics.context->OMSetRenderTargets(1, graphics.target.GetAddressOf(), nullptr);
		renderer.Render(context.GetDrawData());

		if (FAILED(graphics.swapChain->Present(1, 0)))
		{
			std::printf("화면에 표시하지 못했다 (디바이스가 사라졌을 수 있다)\n");
			return 1;
		}
	}
}
