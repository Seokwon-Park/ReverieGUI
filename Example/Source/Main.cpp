// 창과 DX11 디바이스를 만들고 ReverieGUI로 그린다.
// 창, 디바이스, 스왑체인은 앱의 것이고 ReverieGUI는 받아서 쓰기만 한다.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <format>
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
		// 배율이 100%가 아닌 모니터에서 Windows가 화면을 늘리지 않고 UI가 직접 크게 그리게 한다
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
			platform->UpdateScale(window);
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
		bool        selected = false;
		bool        visible = true;
		float       position[3] = {};
	};

	// 장면의 항목을 끌 때 넘기는 값
	struct SceneDrag
	{
		int index = -1;
	};

	struct DemoState
	{
		bool  lampOn = false;
		bool  lightTheme = false;
		bool  showLog = true;
		bool  showStyle = false;
		bool  followLog = true;
		int   count = 0;
		int   lampColor = 0;
		float brightness = 80.0f;
		float position[3] = {};
		std::string name = "램프";
		std::string memo;
		std::vector<std::string> log;

		std::vector<SceneItem> scene = { { "방" }, { "책상", 0 }, { "램프", 1, true }, { "컵", 1 }, { "창문", 0 }, { "마당" }, { "나무", 5 } };
		int selected = 2;                          // 마지막으로 누른 항목. 속성에 보이고, Shift로 고를 때 여기부터 고른다
		int sceneTab = 0;

		Reverie::Theme theme;
		int styleTab = 0;
	};

	Reverie::Color Mix(Reverie::Color _from, Reverie::Color _to, float _ratio)
	{
		const auto mix = [&](int _a, int _b) { return static_cast<std::uint8_t>(_a + (_b - _a) * _ratio); };
		return Reverie::Color::FromBytes(mix(_from.R(), _to.R()), mix(_from.G(), _to.G()), mix(_from.B(), _to.B()));
	}

	struct SceneMove
	{
		int index = -1;
		int parent = -1;
	};

	// _index가 _ancestor이거나 그 아래에 있다
	bool IsInside(const std::vector<SceneItem>& _scene, int _index, int _ancestor)
	{
		while (_index >= 0 && _index != _ancestor)
			_index = _scene[static_cast<std::size_t>(_index)].parent;
		return _index == _ancestor;
	}

	// 이번 프레임에 그린 줄과 일어난 일
	struct SceneTree
	{
		std::vector<int>         rows;            // 위에서부터 보이는 항목. 접힌 것은 없다
		int                      clicked = -1;    // rows의 번호
		std::optional<SceneMove> move;            // 끌어서 놓은 것
	};

	// _parent의 자식을 모두 그린다. 펼친 자식 안에서는 다시 자신을 부른다.
	void DrawSceneTree(Reverie::Context& _context, DemoState& _state, int _parent, SceneTree& _tree)
	{
		using namespace Reverie;

		for (int i = 0; i < static_cast<int>(_state.scene.size()); ++i)
		{
			if (_state.scene[static_cast<std::size_t>(i)].parent != _parent)
				continue;

			// 이름은 겹칠 수 있고 바뀌기도 하므로 번호를 ID로 쓴다
			const std::string label = _state.scene[static_cast<std::size_t>(i)].name + "###" + std::to_string(i);
			const bool leaf = std::ranges::find(_state.scene, i, &SceneItem::parent) == _state.scene.end();
			const TreeScope node(_context, label, { .selected = _state.scene[static_cast<std::size_t>(i)].selected, .leaf = leaf, .defaultOpen = true });
			DragSource(_context, SceneDrag{ i }, label);

			// 자기 자식 아래로는 들어갈 수 없다. 이미 이 줄의 자식이면 옮길 것이 없다.
			const auto accepts = [&](const SceneDrag& _drag) { return !IsInside(_state.scene, i, _drag.index) && _state.scene[static_cast<std::size_t>(_drag.index)].parent != i; };
			if (const auto dropped = DropTarget<SceneDrag>(_context, accepts))
			{
				_tree.move = { dropped->index, i };
				_context.SetExpanded(node.GetId(), true);    // 접힌 줄에 놓아도 어디로 갔는지 보인다
			}

			if (node.IsClicked())
				_tree.clicked = static_cast<int>(_tree.rows.size());
			_tree.rows.push_back(i);
			if (node.IsDoubleClicked() && !leaf)
				_context.SetExpanded(node.GetId(), !_context.IsExpanded(node.GetId(), true));
			if (node)
				DrawSceneTree(_context, _state, i, _tree);
		}
	}

	void DrawScene(Reverie::Context& _context, DemoState& _state)
	{
		using namespace Reverie;

		constexpr std::array<std::string_view, 2> TabNames = { "계층", "속성" };
		const Theme& theme = _context.GetTheme();

		const WindowScope window(_context, "장면", { .rect = { 510, 38, 420, 330 }, .minSize = { 240, 160 } });
		Tabs(_context, "Views", _state.sceneTab, TabNames);
		if (_state.sceneTab == 0)
		{
			const WidgetId listId = _context.GetId("Tree");
			const ScrollScope list(_context, "Tree", { .padding = Padding::All(1), .style = { .background = theme.field, .border = theme.border, .rounding = theme.rounding } });

			// 줄이 없는 빈 곳에 놓으면 맨 바깥으로 나온다. 줄보다 먼저 불러야 줄이 위에 있다.
			SceneTree tree;
			const auto isChild = [&](const SceneDrag& _drag) { return _state.scene[static_cast<std::size_t>(_drag.index)].parent >= 0; };
			if (const auto dropped = DropTarget<SceneDrag>(_context, listId, isChild))
				tree.move = { dropped->index, -1 };
			DrawSceneTree(_context, _state, -1, tree);

			// Ctrl과 Shift로 여러 줄을 고른다. 접혀서 보이지 않는 항목은 어느 범위에도 들지 않는다
			if (tree.clicked >= 0)
			{
				const auto anchor = std::ranges::find(tree.rows, _state.selected);
				const int anchorRow = anchor != tree.rows.end() ? static_cast<int>(anchor - tree.rows.begin()) : -1;
				const int clicked = tree.rows[static_cast<std::size_t>(tree.clicked)];
				const SelectionChange change = GetSelectionChange(_context, tree.clicked, _state.scene[static_cast<std::size_t>(clicked)].selected, anchorRow);
				for (int i = 0; i < static_cast<int>(_state.scene.size()); ++i)
				{
					const auto row = std::ranges::find(tree.rows, i);
					SceneItem& item = _state.scene[static_cast<std::size_t>(i)];
					item.selected = change.Contains(row != tree.rows.end() ? static_cast<int>(row - tree.rows.begin()) : -1, item.selected);
				}
				_state.selected = tree.rows[static_cast<std::size_t>(change.anchor)];
			}

			// 그리는 중에 부모를 바꾸면 한 항목이 두 번 그려지거나 빠질 수 있어서 다 그린 뒤에 옮긴다
			if (const std::optional<SceneMove>& move = tree.move)
			{
				SceneItem& item = _state.scene[static_cast<std::size_t>(move->index)];
				item.parent = move->parent;
				const std::string parent = move->parent >= 0 ? _state.scene[static_cast<std::size_t>(move->parent)].name : "맨 바깥";
				_state.log.push_back(std::to_string(_state.log.size() + 1) + ". 옮김: " + item.name + " → " + parent);
			}
			return;
		}

		SceneItem& item = _state.scene[static_cast<std::size_t>(_state.selected)];
		const ScrollScope list(_context, "Properties", { .gap = theme.gap });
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

	// ---------------------------------------------------------------- 스타일 편집 창

	struct ThemeColor
	{
		std::string_view name;
		Reverie::Color Reverie::Theme::* value;
	};

	struct ThemeSize
	{
		std::string_view name;
		float Reverie::Theme::* value;
		float max;
		int   decimals = 0;
	};

	// 코드로 옮기기 쉽도록 Theme의 이름을 그대로 보인다
	#define THEME_MEMBER(name) #name, &Reverie::Theme::name
	constexpr ThemeColor ThemeColors[] =
	{
		{ THEME_MEMBER(background) }, { THEME_MEMBER(panel) }, { THEME_MEMBER(border) },
		{ THEME_MEMBER(textDim) }, { THEME_MEMBER(text) }, { THEME_MEMBER(accent) }, { THEME_MEMBER(selection) }, { THEME_MEMBER(rowHovered) },
		{ THEME_MEMBER(control) }, { THEME_MEMBER(controlHovered) }, { THEME_MEMBER(controlHeld) },
		{ THEME_MEMBER(field) }, { THEME_MEMBER(fieldHovered) }, { THEME_MEMBER(fieldHeld) },
		{ THEME_MEMBER(titleBar) }, { THEME_MEMBER(titleBarActive) }, { THEME_MEMBER(header) },
	};
	constexpr ThemeSize ThemeSizes[] =
	{
		{ THEME_MEMBER(rounding), 16 }, { THEME_MEMBER(rowRounding), 16 }, { THEME_MEMBER(borderThickness), 4 },
		{ THEME_MEMBER(paddingX), 20 }, { THEME_MEMBER(paddingY), 20 }, { THEME_MEMBER(gap), 20 }, { THEME_MEMBER(labelWidth), 240 }, { THEME_MEMBER(indent), 40 },
		{ THEME_MEMBER(sliderTrackHeight), 24 }, { THEME_MEMBER(sliderHandleWidth), 24 }, { THEME_MEMBER(sliderHandleHeight), 32 }, { THEME_MEMBER(scrollbarWidth), 24 }, { THEME_MEMBER(splitterSize), 16 }, { THEME_MEMBER(splitterGrabSize), 16 },
		{ THEME_MEMBER(tooltipDelay), 2, 2 }, { THEME_MEMBER(submenuDelay), 2, 2 },
	};
	#undef THEME_MEMBER

	// _from과 다른 값만 대입하는 C++ 코드
	std::string WriteThemeCode(const Reverie::Theme& _theme, const Reverie::Theme& _from)
	{
		std::string code;
		for (const ThemeColor& item : ThemeColors)
			if (const Reverie::Color color = _theme.*item.value; color != _from.*item.value)
				code += std::format("theme.{} = Color::FromBytes({}, {}, {});\n", item.name, color.R(), color.G(), color.B());
		for (const ThemeSize& item : ThemeSizes)
			if (const float size = _theme.*item.value; size != _from.*item.value)
				code += std::format("theme.{} = {:.{}f}f;\n", item.name, size, std::max(item.decimals, 1));
		return code;
	}

	void EditColor(Reverie::Context& _context, std::string_view _name, Reverie::Color& _color)
	{
		float rgb[3] = { static_cast<float>(_color.R()) / 255.0f, static_cast<float>(_color.G()) / 255.0f, static_cast<float>(_color.B()) / 255.0f };
		if (Reverie::ColorEdit(_context, _name, rgb))
			_color = Reverie::Color::FromFloats(rgb[0], rgb[1], rgb[2], static_cast<float>(_color.A()) / 255.0f);
	}

	// _state.theme을 고친다. 다음 프레임부터 이 창을 포함한 모든 창에 적용된다.
	void DrawStyle(Reverie::Context& _context, DemoState& _state)
	{
		using namespace Reverie;

		constexpr std::array<std::string_view, 2> TabNames = { "색", "크기" };
		const Theme preset = _state.lightTheme ? Theme::Light() : Theme::Dark();

		const WindowScope window(_context, "스타일", { .rect = { 240, 60, 460, 460 }, .minSize = { 340, 200 }, .open = &_state.showStyle });
		{
			const BoxScope row(_context, { .width = Size::Grow(), .gap = _context.GetTheme().gap });
			if (Button(_context, "처음 값으로", Size::Grow()))
				_state.theme = preset;
			if (Button(_context, "바꾼 값을 코드로 복사", Size::Grow()))
				_context.SetClipboardText(WriteThemeCode(_state.theme, preset));
		}
		Tabs(_context, "Views", _state.styleTab, TabNames);

		const ScrollScope list(_context, _state.styleTab == 0 ? "Colors" : "Sizes", { .gap = 4 });
		ThemeScope theme(_context);
		theme->labelWidth = 130;    // 이름이 길어서 이 목록만 넓힌다
		if (_state.styleTab == 0)
		{
			for (const ThemeColor& item : ThemeColors)
				EditColor(_context, item.name, _state.theme.*item.value);
		}
		else
		{
			for (const ThemeSize& item : ThemeSizes)
				Slider(_context, item.name, _state.theme.*item.value, { .max = item.max, .decimals = item.decimals });
		}
	}

	// 처음의 창 배치. 스타일 창은 닫혀 있다가 열면 장면 창과 탭으로 겹친다.
	Reverie::DockNode GetDefaultLayout()
	{
		using Reverie::DockNode;
		return DockNode::Column(
		{
			DockNode::Row({ DockNode::Window("램프"), DockNode::Tabs({ "장면", "스타일" }) }, 3),
			DockNode::Window("###Log", 1),
		});
	}

	// 화면 맨 위의 메뉴 바
	void DrawMenuBar(Reverie::Context& _context, DemoState& _state)
	{
		using namespace Reverie;

		const MenuBarScope bar(_context);
		if (const MenuScope edit(_context, "편집"); edit)
		{
			if (const MenuScope add(_context, "추가"); add)
			{
				constexpr std::array<std::string_view, 4> Names = { "방", "책상", "컵", "나무" };
				for (const std::string_view name : Names)
					if (MenuItem(_context, name))
						_state.scene.push_back({ std::string(name) });
			}
			if (MenuItem(_context, "맨 바깥으로", { .enabled = _state.scene[static_cast<std::size_t>(_state.selected)].parent >= 0 }))
				_state.scene[static_cast<std::size_t>(_state.selected)].parent = -1;
			Separator(_context);
			if (MenuItem(_context, "기록 비우기", { .enabled = !_state.log.empty() }))
				_state.log.clear();
		}
		if (const MenuScope view(_context, "보기"); view)
		{
			if (const MenuScope windows(_context, "창"); windows)
			{
				if (MenuItem(_context, "기록", { .checked = _state.showLog }))
					_state.showLog = !_state.showLog;
				if (MenuItem(_context, "스타일", { .checked = _state.showStyle }))
					_state.showStyle = !_state.showStyle;
			}
			if (const MenuScope themes(_context, "테마"); themes)
			{
				for (const bool light : { false, true })
				{
					if (MenuItem(_context, light ? "밝게" : "어둡게", { .checked = light == _state.lightTheme }))
					{
						_state.lightTheme = light;
						_state.theme = light ? Theme::Light() : Theme::Dark();
					}
				}
			}
			Separator(_context);
			if (MenuItem(_context, "배치를 처음으로"))
				_context.SetDockLayout(GetDefaultLayout());
			if (MenuItem(_context, "창을 모두 띄우기"))
				_context.SetDockLayout({});
		}
	}

	void DrawDemo(Reverie::Context& _context, DemoState& _state)
	{
		using namespace Reverie;

		constexpr std::array<std::string_view, 4> LampNames = { "전구색", "주광색", "파란색", "분홍색" };
		constexpr std::array<Color, 4> LampColors = { Color::FromBytes(255, 200, 90), Color::FromBytes(235, 242, 255), Color::FromBytes(90, 160, 255), Color::FromBytes(255, 130, 180) };
		constexpr Color Bar = Color::FromBytes(104, 146, 92);
		constexpr int   MaxCount = 10;

		const auto addLog = [&](std::string_view _text) { _state.log.push_back(std::to_string(_state.log.size() + 1) + ". " + std::string(_text)); };

		_context.GetTheme() = _state.theme;
		const Theme& theme = _context.GetTheme();

		// 창 밖에 그린 것은 모든 창의 아래에 깔린다
		_context.BeginLayout("Background", _context.GetDisplayRect(), { .direction = Direction::Column, .style = { .background = theme.background } });
		DrawMenuBar(_context, _state);
		DockSpace(_context);
		_context.EndLayout();

		{
			const WindowScope window(_context, "램프", { .rect = { 16, 38, 480, 330 }, .minSize = { 340, 160 } });

			{
				const BoxScope row(_context, { .width = Size::Grow(), .gap = 12, .alignY = Align::Center });
				if (Checkbox(_context, "밝은 테마", _state.lightTheme))
					_state.theme = _state.lightTheme ? Theme::Light() : Theme::Dark();
				Spacer(_context);
				{
					const BoxScope lamp(_context,
					{
						.width = Size::Fixed(22),
						.height = Size::Fixed(22),
						.style =
						{
							.background = _state.lampOn ? Mix(theme.panel, LampColors[static_cast<std::size_t>(_state.lampColor)], _state.brightness / 100.0f) : Transparent,
							.border = theme.border,
							.rounding = 11,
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
			InputText(_context, "메모", _state.memo, { .hint = "입력하거나 장면의 항목을 끌어 놓으세요" });
			if (const auto dropped = DropTarget<SceneDrag>(_context))
				_state.memo = _state.scene[static_cast<std::size_t>(dropped->index)].name;
			if (Combo(_context, "램프 색", _state.lampColor, LampNames))
				addLog("색을 " + std::string(LampNames[static_cast<std::size_t>(_state.lampColor)]) + "으로 바꿨습니다");
			Slider(_context, "램프 밝기", _state.brightness, { .max = 100, .decimals = 0 });
			Slider(_context, "모서리", _state.theme.rounding, { .max = 16, .decimals = 0 });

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
				const BoxScope row(_context, { .width = Size::Grow(), .gap = theme.gap });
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
				{
					// 되돌릴 수 없는 버튼만 다른 색으로 그린다
					ThemeScope danger(_context);
					danger->text = Color::FromBytes(240, 240, 240);
					danger->control = Color::FromBytes(132, 58, 54);
					danger->controlHovered = Color::FromBytes(152, 68, 62);
					danger->controlHeld = Color::FromBytes(110, 48, 45);
					if (Button(_context, "모두 지우기", Size::Grow()))
						_state.count = 0;
				}
				Tooltip(_context, "초록 막대를 모두 지웁니다. 기록은 남습니다.");
			}
			{
				const BoxScope bars(_context, { .width = Size::Grow(), .height = Size::Fixed(16), .gap = 2 });
				for (int i = 0; i < _state.count; ++i)
					const BoxScope bar(_context, { .width = Size::Grow(1, 0, 24), .height = Size::Grow(), .style = { .background = Bar } });
			}
			TextWrapped(_context, "이름을 바꾸면 위의 버튼도 바뀝니다. 위치 칸은 좌우로 끌거나 더블클릭해 숫자를 치면 바뀝니다.", theme.textDim);
		}

		DrawScene(_context, _state);
		if (_state.showStyle)
			DrawStyle(_context, _state);

		if (_state.showLog)
		{
			const WindowScope window(_context, "기록 (" + std::to_string(_state.log.size()) + ")###Log", { .rect = { 16, 380, 914, 120 }, .open = &_state.showLog });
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

	if (context.AddFont(ReadSystemFont(), 18.0f) == nullptr)
		std::printf("맑은 고딕을 읽지 못해 글자 없이 실행한다\n");

	window.Show();
	DemoState demo;
	context.SetDockLayout(GetDefaultLayout());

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

		constexpr float Background[4] = { 0.11f, 0.11f, 0.11f, 1.0f };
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
