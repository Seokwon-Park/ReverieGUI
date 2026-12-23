// 창과 DX11 디바이스를 만들고 ReverieGUI로 그린다.
// 창, 디바이스, 스왑체인은 앱의 것이고 ReverieGUI는 받아서 쓰기만 한다.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <Windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <wrl/client.h>

#include <ReverieDX11.h>
#include <ReverieGUI/ReverieGUI.h>
#ifdef RV_EXAMPLE_LIMINAL
#include <Liminal/Liminal.h>
#include <ReverieLiminal.h>
#else
#include <ReverieWin32.h>
#endif

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

using Microsoft::WRL::ComPtr;

namespace
{
	// 앱의 창과 백엔드. 창을 만드는 방법만 다르고 나머지 코드는 같다.
#ifdef RV_EXAMPLE_LIMINAL
	struct AppWindow
	{
		Liminal::Window*                        window = nullptr;
		std::optional<Reverie::LiminalPlatform> platform;

		~AppWindow()
		{
			platform.reset();
			Liminal::Window::Destroy(window);
			Liminal::Shutdown();
		}

		bool Create(Reverie::Context& _context)
		{
			Liminal::WindowDesc desc;
			desc.title = "ReverieGUI Example (Liminal)";
			desc.width = 960;
			desc.height = 600;
			desc.visible = false;
			desc.systemImeUI = false;    // 조합 중인 글자는 InputText가 그린다
			if (!Liminal::Initialize() || (window = Liminal::Window::Create(desc)) == nullptr)
				return false;
			platform.emplace(_context, *window);
			return true;
		}

		HWND GetHandle() const { return static_cast<HWND>(window->GetNativeHandle().win32.hwnd); }
		void Show() { window->Show(); }
		void Wait() { Liminal::WaitEvents(); }
		void Update() { platform->Update(); }

		// 창을 닫았으면 false
		bool HandleEvents()
		{
			Liminal::PollEvents();
			Liminal::Event event;
			while (Liminal::NextEvent(event))
			{
				if (event.type == Liminal::EventType::WindowClose)
					return false;
				platform->HandleEvent(event);
			}
			return true;
		}

		// 픽셀. 최소화됐으면 0
		SIZE GetSize() const
		{
			const Liminal::Extent size = window->GetFramebufferSize();
			return window->IsMinimized() ? SIZE{} : SIZE{ size.width, size.height };
		}
	};
#else
	LRESULT CALLBACK WindowProc(HWND _window, UINT _message, WPARAM _wParam, LPARAM _lParam)
	{
		if (auto* platform = reinterpret_cast<Reverie::Win32Platform*>(GetWindowLongPtrW(_window, GWLP_USERDATA)))
		{
			if (const auto result = platform->HandleMessage(_window, _message, _wParam, _lParam))
				return *result;
		}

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

	struct AppWindow
	{
		HWND                                  window = nullptr;
		std::optional<Reverie::Win32Platform> platform;

		bool Create(Reverie::Context& _context)
		{
			window = CreateMainWindow();
			if (window == nullptr)
				return false;
			platform.emplace(_context);
			SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&*platform));
			return true;
		}

		HWND GetHandle() const { return window; }
		void Show() { ShowWindow(window, SW_SHOWDEFAULT); }
		void Wait() { WaitMessage(); }
		void Update() { platform->Update(window); }

		// 창을 닫았으면 false
		bool HandleEvents()
		{
			MSG message = {};
			while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
			{
				if (message.message == WM_QUIT)
					return false;
				TranslateMessage(&message);
				DispatchMessageW(&message);
			}
			return true;
		}

		// 픽셀. 최소화됐으면 0
		SIZE GetSize() const
		{
			RECT client = {};
			GetClientRect(window, &client);
			return { client.right, client.bottom };
		}
	};
#endif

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

	struct SceneItem
	{
		std::string name;
		int         parent = -1;    // 없으면 맨 바깥이다
		bool        visible = true;
		float       position[3] = {};
	};

	struct DemoState
	{
		bool  lampOn = false;
		bool  lightTheme = false;
		bool  showLog = true;
		bool  followLog = true;
		int   count = 0;
		int   lampColor = 0;
		float brightness = 80.0f;
		float rounding = 6.0f;
		float position[3] = {};
		std::string name = "램프";
		std::string memo;
		std::vector<std::string> log;

		std::vector<SceneItem> scene = { { "방" }, { "책상", 0 }, { "램프", 1 }, { "컵", 1 }, { "창문", 0 }, { "마당" }, { "나무", 5 } };
		int selected = 2;
		int sceneTab = 0;
	};

	Reverie::Color Mix(Reverie::Color _from, Reverie::Color _to, float _ratio)
	{
		const auto mix = [&](int _a, int _b) { return static_cast<std::uint8_t>(_a + (_b - _a) * _ratio); };
		return Reverie::Color::FromBytes(mix(_from.R(), _to.R()), mix(_from.G(), _to.G()), mix(_from.B(), _to.B()));
	}

	// _parent의 자식을 모두 그린다. 펼친 자식 안에서는 다시 자신을 부른다.
	void DrawSceneTree(Reverie::Context& _context, DemoState& _state, int _parent)
	{
		using namespace Reverie;

		for (int i = 0; i < static_cast<int>(_state.scene.size()); ++i)
		{
			if (_state.scene[static_cast<std::size_t>(i)].parent != _parent)
				continue;

			// 이름은 겹칠 수 있고 바뀌기도 하므로 번호를 ID로 쓴다
			const std::string label = _state.scene[static_cast<std::size_t>(i)].name + "###" + std::to_string(i);
			const bool leaf = std::ranges::find(_state.scene, i, &SceneItem::parent) == _state.scene.end();
			const TreeScope node(_context, label, { .selected = i == _state.selected, .leaf = leaf, .defaultOpen = true });
			if (node.IsClicked())
				_state.selected = i;
			if (node.IsDoubleClicked() && !leaf)
				_context.SetExpanded(node.GetId(), !_context.IsExpanded(node.GetId(), true));
			if (node)
				DrawSceneTree(_context, _state, i);
		}
	}

	void DrawScene(Reverie::Context& _context, DemoState& _state)
	{
		using namespace Reverie;

		constexpr std::array<std::string_view, 2> TabNames = { "계층", "속성" };
		const Theme& theme = _context.GetTheme();

		const WindowScope window(_context, "장면", { .rect = { 510, 12, 420, 330 }, .minSize = { 240, 160 } });
		Tabs(_context, "Views", _state.sceneTab, TabNames);
		if (_state.sceneTab == 0)
		{
			const ScrollScope list(_context, "Tree", { .padding = Padding::All(4), .style = { .background = theme.field, .border = theme.border, .rounding = theme.rounding } });
			DrawSceneTree(_context, _state, -1);
			return;
		}

		SceneItem& item = _state.scene[static_cast<std::size_t>(_state.selected)];
		const ScrollScope list(_context, "Properties", { .gap = 6 });
		InputText(_context, "이름", item.name);
		if (const SectionScope section(_context, "위치"); section)
		{
			DragFloat(_context, "X", item.position[0]);
			DragFloat(_context, "Y", item.position[1]);
			DragFloat(_context, "Z", item.position[2]);
		}
		if (const SectionScope section(_context, "표시", { .defaultOpen = false }); section)
			Checkbox(_context, "보이기", item.visible);
	}

	void DrawDemo(Reverie::Context& _context, DemoState& _state)
	{
		using namespace Reverie;

		constexpr std::array<std::string_view, 4> LampNames = { "전구색", "주광색", "파란색", "분홍색" };
		constexpr std::array<Color, 4> LampColors = { Color::FromBytes(255, 200, 90), Color::FromBytes(235, 242, 255), Color::FromBytes(90, 160, 255), Color::FromBytes(255, 130, 180) };
		constexpr Color Bar = Color::FromBytes(90, 200, 130);
		constexpr int   MaxCount = 10;

		const auto addLog = [&](std::string_view _text) { _state.log.push_back(std::to_string(_state.log.size() + 1) + ". " + std::string(_text)); };

		Theme& theme = _context.GetTheme();
		theme = _state.lightTheme ? Theme::Light() : Theme::Dark();
		theme.rounding = _state.rounding;

		// 창 밖에 그린 것은 모든 창의 아래에 깔린다
		_context.BeginLayout("Background", _context.GetDisplayRect(), { .padding = Padding::All(16), .alignY = Align::End, .style = { .background = theme.background } });
		Text(_context, "제목 줄을 끌면 움직이고 테두리를 끌면 크기가 바뀝니다", theme.textDim);
		_context.EndLayout();

		{
			const WindowScope window(_context, "램프", { .rect = { 16, 12, 480, 520 }, .minSize = { 340, 160 }, .padding = Padding::All(20), .gap = 12 });

			{
				const BoxScope row(_context, { .width = Size::Grow(), .gap = 12, .alignY = Align::Center });
				Checkbox(_context, "밝은 테마", _state.lightTheme);
				Checkbox(_context, "기록", _state.showLog);
				Spacer(_context);
				{
					const BoxScope lamp(_context,
					{
						.width = Size::Fixed(28),
						.height = Size::Fixed(28),
						.style =
						{
							.background = _state.lampOn ? Mix(theme.panel, LampColors[static_cast<std::size_t>(_state.lampColor)], _state.brightness / 100.0f) : Transparent,
							.border = theme.border,
							.borderThickness = 2,
							.rounding = 14,
						},
					});
				}
				// ### 뒤가 ID라서 보이는 글자가 바뀌어도 같은 버튼이다
				if (Button(_context, _state.name + (_state.lampOn ? " 끄기###Lamp" : " 켜기###Lamp")))
				{
					_state.lampOn = !_state.lampOn;
					addLog(_state.lampOn ? "켰습니다" : "껐습니다");
				}
			}

			InputText(_context, "이름", _state.name, { .maxLength = 20 });
			InputText(_context, "메모", _state.memo, { .hint = "여기를 눌러 입력하세요" });
			if (Combo(_context, "램프 색", _state.lampColor, LampNames))
				addLog("색을 " + std::string(LampNames[static_cast<std::size_t>(_state.lampColor)]) + "으로 바꿨습니다");
			Slider(_context, "램프 밝기", _state.brightness, { .max = 100, .decimals = 0 });
			Slider(_context, "모서리", _state.rounding, { .max = 16, .decimals = 1 });

			{
				// 같은 크기를 바라는 칸 세 개. 숫자의 길이가 달라도 폭이 같다.
				const BoxScope row(_context, { .width = Size::Grow(), .gap = theme.gap, .alignY = Align::Center });
				{
					const BoxScope label(_context, { .width = Size::Fixed(theme.labelWidth) });
					Text(_context, "위치");
				}
				DragFloat(_context, "##X", _state.position[0]);
				DragFloat(_context, "##Y", _state.position[1]);
				DragFloat(_context, "##Z", _state.position[2]);
			}

			{
				const BoxScope row(_context, { .width = Size::Grow(), .gap = 8 });
				if (Button(_context, "추가", Size::Grow()))
				{
					_state.count = std::min(_state.count + 1, MaxCount);
					addLog("막대를 추가했습니다");
				}
				if (Button(_context, "제거", Size::Grow()))
				{
					_state.count = std::max(_state.count - 1, 0);
					addLog("막대를 제거했습니다");
				}
				if (Button(_context, "모두 지우기", Size::Grow()))
					_state.count = 0;
				Tooltip(_context, "초록 막대를 모두 지웁니다. 기록은 남습니다.");
			}
			{
				const BoxScope bars(_context, { .width = Size::Grow(), .height = Size::Fixed(24), .gap = 6 });
				for (int i = 0; i < _state.count; ++i)
					const BoxScope bar(_context, { .width = Size::Grow(1, 0, 24), .height = Size::Grow(), .style = { .background = Bar, .rounding = 3 } });
			}
			TextWrapped(_context, "이름을 바꾸면 위의 버튼도 바뀝니다. 위치 칸은 좌우로 끌거나 더블클릭해 숫자를 치면 바뀝니다.", theme.textDim);
		}

		DrawScene(_context, _state);

		if (_state.showLog)
		{
			const WindowScope window(_context, "기록 (" + std::to_string(_state.log.size()) + ")###Log", { .rect = { 510, 354, 420, 178 }, .open = &_state.showLog });
			// 목록을 우클릭하면 메뉴가 열린다
			if (_context.IsRightClicked(_context.GetId("List")))
				_context.OpenPopup(_context.GetId("Menu"));
			if (const PopupScope menu(_context, "Menu"); menu)
			{
				if (MenuItem(_context, "비우기", { .enabled = !_state.log.empty() }))
					_state.log.clear();
				if (MenuItem(_context, "새 기록 따라가기", { .checked = _state.followLog }))
					_state.followLog = !_state.followLog;
				Separator(_context);
				if (MenuItem(_context, "창 닫기"))
					_state.showLog = false;
			}

			// 창의 남은 자리를 채운다
			const ScrollScope list(_context, "List",
			{
				.padding = Padding::All(8),
				.gap = 2,
				.style = { .background = theme.field, .border = theme.border, .rounding = theme.rounding },
				.stickToEnd = _state.followLog,
			});
			if (_state.log.empty())
				TextWrapped(_context, "버튼을 누르면 여기에 기록됩니다. 우클릭하면 메뉴가 열립니다", theme.textDim);
			for (const std::string& line : _state.log)
				Text(_context, line);
		}
	}
}

int main()
{
	Reverie::Context context;
	AppWindow window;
	Graphics graphics;
	if (!window.Create(context) || !graphics.Create(window.GetHandle()))
	{
		std::printf("창이나 DX11 디바이스를 만들지 못했다\n");
		return 1;
	}

	Reverie::DX11Renderer renderer;
	if (!renderer.Initialize(graphics.device.Get(), graphics.context.Get()))
	{
		std::printf("DX11 렌더러를 초기화하지 못했다\n");
		return 1;
	}

	if (context.AddFont(ReadSystemFont(), 20.0f) == nullptr)
		std::printf("맑은 고딕을 읽지 못해 글자 없이 실행한다\n");

	window.Show();
	DemoState demo;

	auto previous = std::chrono::steady_clock::now();
	while (window.HandleEvents())
	{
		const SIZE size = window.GetSize();
		if (size.cx <= 0 || size.cy <= 0)   // 최소화됨. 메시지가 올 때까지 쉰다
		{
			window.Wait();
			continue;
		}
		if (!graphics.Resize(static_cast<UINT>(size.cx), static_cast<UINT>(size.cy)))
		{
			std::printf("스왑체인 크기를 바꾸지 못했다\n");
			return 1;
		}

		const auto now = std::chrono::steady_clock::now();
		const float deltaTime = std::chrono::duration<float>(now - previous).count();
		previous = now;

		context.BeginFrame(deltaTime, { static_cast<float>(size.cx), static_cast<float>(size.cy) });
		DrawDemo(context, demo);
		context.EndFrame();
		window.Update();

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
