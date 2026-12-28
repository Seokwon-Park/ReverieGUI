// 숨긴 Liminal 창에 이벤트를 직접 넣어 Context에 전달되는 입력을 본다. 실제 마우스는 쓰지 않는다.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <Liminal/Liminal.h>
#ifdef _WIN32
#include <Windows.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

#include "ReverieGUI/ReverieGUI.h"
#include "ReverieLiminal.h"
#include "TestFramework.h"

using namespace Reverie;

namespace
{
	struct LiminalRuntime
	{
		bool started = Liminal::Initialize();
		~LiminalRuntime() { Liminal::Shutdown(); }
	};

	struct HiddenWindow
	{
		Liminal::Window* window = Create();

		~HiddenWindow() { Liminal::Window::Destroy(window); }

		static Liminal::Window* Create();
	};

	Liminal::Window* HiddenWindow::Create()
	{
		static const LiminalRuntime runtime;
		Liminal::WindowDesc desc;
		desc.title = "ReverieGUI.Tests";
		desc.width = 200;
		desc.height = 200;
		desc.visible = false;
		desc.systemImeUI = false;
		Liminal::Window* result = runtime.started ? Liminal::Window::Create(desc) : nullptr;
		if (result == nullptr)
		{
			std::fprintf(stderr, "Liminal 창을 만들지 못했다\n");
			std::abort();
		}
		return result;
	}

	struct TestWindow
	{
		Context          context;
		HiddenWindow     hidden;
		Liminal::Window* window = hidden.window;
		LiminalPlatform  platform;

		explicit TestWindow(bool _takesInput = false) : platform(context, *window, _takesInput) {}

		Liminal::Event Make(Liminal::EventType _type) const
		{
			Liminal::Event event;
			event.type = _type;
			event.window = window->GetID();
			event.text = {};    // 가장 큰 멤버라 나머지도 0이 된다
			return event;
		}

		// 아래 함수들은 UI가 가져갔는지를 돌려준다
		bool Send(Liminal::EventType _type) { return platform.HandleEvent(Make(_type)); }

		// 픽셀 좌표. Liminal처럼 논리 좌표로 바꿔 보낸다
		bool Move(float _x, float _y)
		{
			Liminal::Event event = Make(Liminal::EventType::MouseMove);
			event.motion.x = _x / window->GetContentScale();
			event.motion.y = _y / window->GetContentScale();
			return platform.HandleEvent(event);
		}

		bool Press(Liminal::MouseButton _button, bool _down, bool _canceled = false, Liminal::Modifiers _modifiers = Liminal::Mod::None)
		{
			Liminal::Event event = Make(_down ? Liminal::EventType::MouseButtonDown : Liminal::EventType::MouseButtonUp);
			event.button = { _button, _modifiers, _canceled };
			return platform.HandleEvent(event);
		}

		bool Wheel(float _steps)
		{
			Liminal::Event event = Make(Liminal::EventType::MouseWheel);
			event.wheel = { 0.0f, _steps, false };
			return platform.HandleEvent(event);
		}

		bool SendKey(Liminal::Key _key, Liminal::Modifiers _modifiers = Liminal::Mod::None, bool _usedByIme = false)
		{
			Liminal::Event event = Make(Liminal::EventType::KeyDown);
			event.key = { _key, 1, _modifiers, false, _usedByIme };
			return platform.HandleEvent(event);
		}

		bool SendText(char32_t _codepoint)
		{
			Liminal::Event event = Make(Liminal::EventType::TextInput);
			event.text.codepoint = _codepoint;
			return platform.HandleEvent(event);
		}

		bool Compose(const char* _text, int _cursor)
		{
			Liminal::Event event = Make(Liminal::EventType::TextComposition);
			std::snprintf(event.text.utf8, sizeof(event.text.utf8), "%s", _text);
			event.text.cursor = _cursor;
			return platform.HandleEvent(event);
		}

		const InputState& Frame()
		{
			context.BeginFrame(0.0f, { 200, 200 });
			context.EndFrame();
			return context.GetInput();
		}
	};
}

TEST(Liminal, MoveAndButtons)
{
	TestWindow test;
	test.Move(31, 47);
	const float scale = test.context.GetScale();
	CHECK((test.Frame().mousePosition == Vec2{ 31 / scale, 47 / scale }));
	CHECK(test.context.GetInput().mouseInside);

	test.Press(Liminal::MouseButton::Right, true, false, Liminal::Mod::Control);
	CHECK(test.Frame().IsPressed(MouseButton::Right));
	CHECK(test.context.GetInput().mouseModifiers.ctrl && !test.context.GetInput().mouseModifiers.shift);
	test.Press(Liminal::MouseButton::X1, true);               // 위젯이 쓰지 않는 버튼
	CHECK(!test.Frame().IsDown(MouseButton::Left));
	test.Press(Liminal::MouseButton::Right, false);
	CHECK(test.Frame().IsReleased(MouseButton::Right));
}

TEST(Liminal, IgnoresOtherWindows)
{
	TestWindow test;
	Liminal::Event event = test.Make(Liminal::EventType::TextInput);
	event.text.codepoint = U'a';
	event.window += 1;
	test.platform.HandleEvent(event);
	CHECK(test.Frame().keyboard.empty());
}

TEST(Liminal, LeaveWaitsForRelease)
{
	TestWindow test;
	test.Send(Liminal::EventType::MouseEnter);
	test.Move(10, 10);
	test.Press(Liminal::MouseButton::Left, true);
	test.Frame();
	test.Frame();
	test.Send(Liminal::EventType::MouseLeave);
	test.Move(-15, -20);
	CHECK(test.Frame().mouseInside);
	CHECK((test.context.GetInput().mousePosition == Vec2{ -15, -20 }));

	test.Press(Liminal::MouseButton::Left, false);
	test.Frame();
	CHECK(!test.Frame().mouseInside);
}

TEST(Liminal, CanceledReleaseIsNotClick)
{
	TestWindow test;
	test.Move(10, 10);
	test.Frame();
	test.Press(Liminal::MouseButton::Left, true);
	test.Press(Liminal::MouseButton::Right, true);
	CHECK(test.Frame().IsDown(MouseButton::Left));
	test.Press(Liminal::MouseButton::Left, false, true);
	test.Press(Liminal::MouseButton::Right, false, true);
	const InputState& input = test.Frame();
	CHECK(!input.IsDown(MouseButton::Left) && !input.IsDown(MouseButton::Right));
	CHECK(!input.IsReleased(MouseButton::Left) && !input.IsReleased(MouseButton::Right));
}

TEST(Liminal, WheelAndFocus)
{
	TestWindow test;
	Liminal::Event event = test.Make(Liminal::EventType::MouseWheel);
	event.wheel = { 3.0f, -1.5f, false };
	test.platform.HandleEvent(event);
	CHECK(test.Frame().mouseWheel == -1.5f);

	test.Send(Liminal::EventType::WindowBlur);
	CHECK(!test.Frame().windowFocused);
	test.Send(Liminal::EventType::WindowFocus);
	CHECK(test.Frame().windowFocused);
}

// ---------------------------------------------------------------- 키보드

namespace
{
	// 글자는 그대로, 키는 "<이름>"으로 적는다
	std::string Describe(const InputState& _input)
	{
		std::string result;
		for (const KeyboardEvent& event : _input.keyboard)
		{
			if (const auto* character = std::get_if<CharacterEvent>(&event))
				AppendUtf8(result, character->codepoint);
			else
				result += "<" + std::string(KeyNames[static_cast<std::size_t>(std::get<KeyEvent>(event).key)]) + ">";
		}
		return result;
	}
}

TEST(LiminalKeyboard, CharactersAndKeysKeepOrder)
{
	TestWindow test;
	test.context.SetFocus(1);    // 글자를 치는 중이면 한 프레임에 모두 처리한다
	test.SendText(U'a');
	test.SendKey(Liminal::Key::Left);
	test.SendText(U'한');
	test.SendKey(Liminal::Key::F5);
	test.SendKey(Liminal::Key::F13);                                             // 쓰지 않는 키
	test.SendKey(Liminal::Key::Backspace, Liminal::Mod::None, true);             // 입력기가 조합을 지우는 데 썼다
	test.SendKey(Liminal::Key::Backspace);
	test.SendKey(Liminal::Key::KP4, Liminal::Mod::NumLock);                      // 숫자 4는 글자로 따로 온다
	test.SendKey(Liminal::Key::KP4);
	CHECK(Describe(test.Frame()) == "a<Left>한<F5><Backspace><Left>");
}

TEST(LiminalKeyboard, EveryKeyIsMapped)
{
	using enum Liminal::Key;
	constexpr Liminal::Key Keys[] =
	{
		Left, Right, Up, Down, Home, End, PageUp, PageDown, Insert, Backspace, Delete, Enter, Escape, Tab, Space,
		A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z, D0, D1, D2, D3, D4, D5, D6, D7, D8, D9,
		F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
		Minus, Equal, LeftBracket, RightBracket, Backslash, Semicolon, Apostrophe, Grave, Comma, Period, Slash,
	};
	static_assert(std::size(Keys) == static_cast<std::size_t>(Key::Count));
	TestWindow test;
	for (std::size_t i = 0; i < std::size(Keys); ++i)
	{
		test.SendKey(Keys[i]);
		const InputState& input = test.Frame();
		REQUIRE(input.keyboard.size() == 1);
		CHECK(std::get<KeyEvent>(input.keyboard[0]).key == static_cast<Key>(i));
	}
}

TEST(LiminalKeyboard, ReadsModifiers)
{
	TestWindow test;
	test.SendKey(Liminal::Key::C, Liminal::Mod::Control | Liminal::Mod::CapsLock);
	const InputState& input = test.Frame();
	REQUIRE(input.keyboard.size() == 1);
	const KeyEvent key = std::get<KeyEvent>(input.keyboard[0]);
	CHECK(key.key == Key::C && key.modifiers.ctrl && !key.modifiers.shift && !key.modifiers.alt);
}

TEST(LiminalKeyboard, CompositionCursorIsInBytes)
{
	TestWindow test;
	test.context.SetFocus(1);
	test.Compose("にほん", 2);
	CHECK(test.Frame().composition == "にほん");
	CHECK(test.context.GetInput().compositionCursor == 6);
	test.Compose("", 0);
	CHECK(test.Frame().composition.empty());
}

TEST(LiminalKeyboard, TextInputFollowsFocus)
{
	TestWindow test;
	test.Frame();
	test.platform.Update();
	CHECK(!test.window->IsTextInputActive());
	test.context.SetFocus(1);
	test.platform.Update();
	CHECK(test.window->IsTextInputActive());
	test.context.SetFocus(InvalidWidgetId);
	test.platform.Update();
	CHECK(!test.window->IsTextInputActive());
}

TEST(LiminalKeyboard, MovingFocusDropsComposition)
{
	TestWindow test;
	test.context.SetFocus(1);
	test.platform.Update();
	test.Compose("하", 1);
	test.platform.Update();
	test.context.BeginFrame(0.0f, { 200, 200 });
	CHECK(test.context.GetInput().composition == "하");
	test.context.EndFrame();

	test.context.SetFocus(2);
	test.platform.Update();
	CHECK(test.Frame().composition.empty());
}

// ---------------------------------------------------------------- 앱과 입력을 나눌 때

namespace
{
	// (20, 20)부터 100x100인 창 하나와 그 안의 입력칸
	struct SharedWindow : TestWindow
	{
		std::string text;
		WidgetId    field = InvalidWidgetId;
		bool        popup = false;
		MouseCursor cursor = MouseCursor::Arrow;

		SharedWindow() : TestWindow(true) { Draw(); }

		void Draw(bool _appWantsText = false)
		{
			context.BeginFrame(0.0f, { 200, 200 });
			context.SetMouseCursor(cursor);
			if (const WindowScope scope(context, "Panel", { .rect = { 20, 20, 100, 100 }, .minSize = { 50, 50 } }); scope)
			{
				field = context.GetId("Field");
				(void)InputText(context, "Field", text);
				if (popup)
					context.OpenPopup(context.GetId("Menu"));
				popup = false;
				if (const PopupScope menu(context, "Menu"); menu)
					(void)Button(context, "Item");
			}
			context.EndFrame();
			platform.Update(_appWantsText);
		}

		bool Click(Liminal::MouseButton _button)
		{
			const bool down = Press(_button, true);
			CHECK(Press(_button, false) == down);
			return down;
		}
	};
}

TEST(LiminalShared, MouseGoesToWhatIsUnderIt)
{
	SharedWindow test;
	CHECK(!test.Move(5, 5) && !test.platform.OwnsMouse());
	CHECK(!test.Wheel(1.0f));
	CHECK(!test.Click(Liminal::MouseButton::Left));
	CHECK(test.Move(60, 60) && test.platform.OwnsMouse());    // 프레임을 기다리지 않고 바로 안다
	CHECK(test.Wheel(1.0f));
	CHECK(test.Click(Liminal::MouseButton::Left));
	CHECK(test.Press(Liminal::MouseButton::X1, true));
	CHECK(!test.Press(Liminal::MouseButton::X1, false));

	test.Send(Liminal::EventType::MouseLeave);
	CHECK(!test.platform.OwnsMouse());
}

TEST(LiminalShared, PressKeepsItsOwnerUntilRelease)
{
	SharedWindow test;
	// UI에서 시작한 끌기
	test.Move(60, 60);
	CHECK(test.Press(Liminal::MouseButton::Left, true));
	CHECK(test.Move(190, 190));
	CHECK(test.Click(Liminal::MouseButton::Right));
	test.Draw();
	CHECK(test.Press(Liminal::MouseButton::Left, false));
	CHECK(!test.platform.OwnsMouse());

	// 앱에서 시작한 끌기
	CHECK(!test.Press(Liminal::MouseButton::Left, true));
	CHECK(!test.Move(60, 60));
	CHECK(!test.Click(Liminal::MouseButton::Right));
	test.Draw();
	CHECK(!test.platform.OwnsMouse());
	CHECK(!test.Press(Liminal::MouseButton::Left, false));
	CHECK(test.platform.OwnsMouse());

	// 빼앗긴 뗌도 누름을 가져간 쪽으로 간다
	CHECK(test.Press(Liminal::MouseButton::Left, true));
	CHECK(test.Press(Liminal::MouseButton::Right, true));
	CHECK(test.Press(Liminal::MouseButton::Left, false, true));
	CHECK(test.Press(Liminal::MouseButton::Right, false, true));
}

TEST(LiminalShared, KeysGoToFocusedField)
{
	SharedWindow test;
	CHECK(!test.SendKey(Liminal::Key::W) && !test.SendText(U'w') && !test.SendKey(Liminal::Key::Escape));
	test.Draw();
	test.context.SetFocus(test.field);
	test.Draw();
	REQUIRE(test.context.WantsTextInput());
	CHECK(test.SendKey(Liminal::Key::W) && test.SendText(U'w') && test.SendKey(Liminal::Key::Escape));
	CHECK(!test.Send(Liminal::EventType::KeyUp));

	// 앱을 오른쪽 버튼으로 눌러도 키보드가 앱으로 간다
	for (int i = 0; i < 3; ++i)
		test.Draw();
	test.context.SetFocus(test.field);    // Esc가 포커스를 놓았다
	test.Draw();
	REQUIRE(test.context.WantsTextInput());
	test.Move(5, 5);
	CHECK(!test.Click(Liminal::MouseButton::Right));
	for (int i = 0; i < 4; ++i)
		test.Draw();
	CHECK(!test.context.WantsTextInput() && !test.SendKey(Liminal::Key::W));
}

TEST(LiminalShared, OpenPopupTakesEverythingAndEscape)
{
	SharedWindow test;
	test.popup = true;
	test.Draw();
	test.Draw();
	CHECK(test.SendKey(Liminal::Key::Escape) && !test.SendKey(Liminal::Key::W));
	test.Draw();                                       // Esc가 닫았다
	CHECK(!test.SendKey(Liminal::Key::Escape));

	test.popup = true;
	test.Draw();
	test.Draw();
	test.Move(190, 190);
	CHECK(test.Press(Liminal::MouseButton::Left, true));    // 닫는 데 쓴 누름은 뒤로 전하지 않는다
	for (int i = 0; i < 3; ++i)
		test.Draw();
	CHECK(test.Press(Liminal::MouseButton::Left, false));
	CHECK(!test.Click(Liminal::MouseButton::Left));
}

TEST(LiminalShared, CursorOfAppComesBack)
{
	using Shape = Liminal::CursorShape;
	SharedWindow test;
	test.Move(5, 5);
	test.window->SetCursorShape(Shape::ResizeEW);
	test.Draw();
	CHECK(test.window->GetCursorShape() == Shape::ResizeEW);
	test.Move(60, 100);
	CHECK(test.window->GetCursorShape() == Shape::Arrow);
	test.cursor = MouseCursor::Text;
	test.Draw();
	CHECK(test.window->GetCursorShape() == Shape::IBeam);
	test.Move(5, 5);
	CHECK(test.window->GetCursorShape() == Shape::ResizeEW);

	// UI가 쓰는 동안 앱이 새로 정한 모양은 나갈 때 보인다
	test.Move(60, 100);
	test.window->SetCursorShape(Shape::Hand);
	test.Draw();
	CHECK(test.window->GetCursorShape() == Shape::IBeam);
	test.Move(5, 5);
	CHECK(test.window->GetCursorShape() == Shape::Hand);
}

TEST(LiminalShared, InputMethodStaysOnForApp)
{
	SharedWindow test;
	test.Draw(true);
	CHECK(test.window->IsTextInputActive());
	CHECK(!test.Compose("하", 1));
	test.Draw(true);
	CHECK(test.context.GetInput().composition.empty());
	CHECK(!test.Compose("", 0));
	test.Draw(false);
	CHECK(!test.window->IsTextInputActive());
}

// ---------------------------------------------------------------- 앱의 창 밖으로 나간 창

#ifdef _WIN32
namespace
{
	HWND ToHwnd(const Liminal::Window* _window) { return static_cast<HWND>(_window->GetNativeHandle().win32.hwnd); }
	bool IsShown(const Liminal::Window* _window) { return (GetWindowLongW(ToHwnd(_window), GWL_STYLE) & WS_VISIBLE) != 0; }

	bool IsInFront(const Liminal::Window* _front, const Liminal::Window* _back)
	{
		HWND current = ToHwnd(_front);
		while (current != nullptr && current != ToHwnd(_back))
			current = GetWindow(current, GW_HWNDNEXT);
		return current != nullptr;
	}

	// 앱의 창 오른쪽에 꺼내 둔 창들. 첫 그림을 낸 뒤에야 보이므로 테스트 중에는 화면에 나타나지 않는다
	struct DetachingWindow : TestWindow
	{
		std::vector<std::string> open;
		int                      clicks = 0;
		bool                     tooltip = false;

		explicit DetachingWindow(std::vector<std::string> _open, bool _takesInput = false)
			: TestWindow(_takesInput), open(std::move(_open))
		{
			window->SetContentPosition(40, 30);
			platform.EnableDetaching();
			Draw();    // 앱의 창과 모니터의 자리를 알린다
			Draw();
		}

		void Draw(float _deltaTime = 0.0f)
		{
			context.BeginFrame(_deltaTime, { 200, 200 });
			for (const std::string& name : open)
			{
				const WindowScope scope(context, name, { .rect = { 300, 50, 120, 80 }, .minSize = { 50, 50 }, .padding = Padding::All(12) });
				clicks += Button(context, "Hit", Size::Grow());
				if (tooltip)
					Tooltip(context, "Help");
			}
			context.EndFrame();
			platform.Update();
		}

		Liminal::Window* Find(const std::string& _name) const
		{
			for (const LiminalDetachedWindow& detached : platform.GetDetachedWindows())
			{
				if (detached.content != nullptr && detached.content->id == context.GetId(_name))
					return detached.window;
			}
			return nullptr;
		}

		// _source의 왼쪽 위 기준 픽셀
		bool SendFrom(const Liminal::Window* _source, Liminal::EventType _type, float _x = 0, float _y = 0)
		{
			Liminal::Event event = Make(_type);
			event.window = _source->GetID();
			if (_type == Liminal::EventType::MouseMove)
			{
				event.motion.x = _x / _source->GetContentScale();
				event.motion.y = _y / _source->GetContentScale();
			}
			else if (_type == Liminal::EventType::MouseButtonDown || _type == Liminal::EventType::MouseButtonUp)
				event.button = { Liminal::MouseButton::Left, Liminal::Mod::None, false };
			return platform.HandleEvent(event);
		}
	};
}

TEST(LiminalDetached, FollowsContent)
{
	DetachingWindow test({ "Panel" });
	REQUIRE(test.platform.GetDetachedWindows().size() == 1);
	Liminal::Window* panel = test.Find("Panel");
	REQUIRE(panel != nullptr);
	CHECK(GetWindow(ToHwnd(panel), GW_OWNER) == ToHwnd(test.window) && IsShown(panel));
	CHECK(SendMessageW(ToHwnd(panel), WM_MOUSEACTIVATE, 0, MAKELPARAM(HTCLIENT, WM_LBUTTONDOWN)) == MA_NOACTIVATE);
	DWORD cloaked = 0;                        // 앱이 첫 그림을 낼 때까지 가려져 있다
	DwmGetWindowAttribute(ToHwnd(panel), DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
	CHECK(cloaked != 0);
	const auto isAt = [&](int _x, int _y)
	{
		RECT rect = {};
		GetWindowRect(ToHwnd(panel), &rect);
		return rect.left == _x && rect.top == _y && rect.right == _x + 120 && rect.bottom == _y + 80;
	};
	CHECK(isAt(340, 80));

	// 위치는 앱의 창 기준으로 바뀐다. 끌어낸 창의 이벤트는 앱이 볼 것이 아니다
	CHECK(test.SendFrom(panel, Liminal::EventType::MouseEnter));
	CHECK(test.SendFrom(panel, Liminal::EventType::MouseMove, 50, 22));
	CHECK(test.SendFrom(panel, Liminal::EventType::WindowClose));
	test.Draw();
	CHECK((test.context.GetInput().mousePosition == Vec2{ 350, 72 }));
	test.Draw();
	CHECK(test.SendFrom(panel, Liminal::EventType::MouseButtonDown));
	test.Draw();
	CHECK(test.SendFrom(panel, Liminal::EventType::MouseButtonUp));
	test.Draw();
	CHECK(test.clicks == 1);

	// 앱의 창이 움직여도 화면의 제자리에 있다
	test.window->SetContentPosition(60, 50);
	test.Draw();
	test.Draw();
	CHECK((*test.context.GetWindowRect(test.context.GetId("Panel")) == Rect{ 280, 30, 120, 80 }));
	CHECK(isAt(340, 80));

	// 모니터의 배율이 바뀌어 OS가 크기를 바꿔도 정한 픽셀 크기로 돌아온다
	panel->SetFramebufferSize({ 240, 160 });
	test.Draw();
	CHECK(isAt(340, 80));

	// 닫히면 잠시 뒤에 숨고, 다시 열리면 같은 OS 창을 쓴다
	test.open.clear();
	test.Draw();
	CHECK(test.platform.GetDetachedWindows()[0].content == nullptr && IsShown(panel));
	for (int i = 0; i < 5; ++i)
		test.Draw();
	CHECK(!IsShown(panel));
	test.open = { "Panel" };
	test.Draw();
	CHECK(test.platform.GetDetachedWindows().size() == 1 && IsShown(panel));
}

TEST(LiminalDetached, LeavingToOwnWindowKeepsMouse)
{
	DetachingWindow test({ "Panel" });
	Liminal::Window* panel = test.Find("Panel");
	REQUIRE(panel != nullptr);

	test.Send(Liminal::EventType::MouseEnter);
	test.Move(190, 60);
	test.SendFrom(panel, Liminal::EventType::MouseEnter);
	test.SendFrom(panel, Liminal::EventType::MouseMove, 10, 10);
	test.Send(Liminal::EventType::MouseLeave);    // 새 창의 이동보다 늦게 올 수 있다
	test.Draw();
	CHECK(test.context.GetInput().mouseInside);
	test.SendFrom(panel, Liminal::EventType::MouseLeave);
	test.Draw();
	CHECK(!test.context.GetInput().mouseInside);
}

TEST(LiminalDetached, OwnsMouseOutsideAppWindow)
{
	DetachingWindow test({ "Panel" }, true);
	Liminal::Window* panel = test.Find("Panel");
	REQUIRE(panel != nullptr);
	CHECK(!test.Move(5, 5) && !test.platform.OwnsMouse());
	test.SendFrom(panel, Liminal::EventType::MouseEnter);
	test.SendFrom(panel, Liminal::EventType::MouseMove, 50, 22);
	CHECK(test.platform.OwnsMouse());
	test.Draw();
	CHECK(test.platform.OwnsMouse());
	test.SendFrom(panel, Liminal::EventType::MouseLeave);
	CHECK(!test.platform.OwnsMouse());
}

TEST(LiminalDetached, TooltipLetsMouseThrough)
{
	DetachingWindow test({ "Panel" });
	Liminal::Window* panel = test.Find("Panel");
	REQUIRE(panel != nullptr);
	test.tooltip = true;
	test.SendFrom(panel, Liminal::EventType::MouseEnter);
	test.SendFrom(panel, Liminal::EventType::MouseMove, 50, 22);
	test.Draw();
	test.Draw();
	test.Draw(10.0f);
	test.Draw();
	const auto windows = test.platform.GetDetachedWindows();
	REQUIRE(windows.size() == 2);
	REQUIRE(windows[1].content != nullptr && !windows[1].content->takesMouse);
	const auto hitTest = [](const Liminal::Window* _window)
	{
		RECT rect = {};
		GetWindowRect(ToHwnd(_window), &rect);
		return SendMessageW(ToHwnd(_window), WM_NCHITTEST, 0, MAKELPARAM(rect.left + 5, rect.top + 5));
	};
	CHECK(hitTest(panel) == HTCLIENT && hitTest(windows[1].window) == HTTRANSPARENT);
	CHECK(IsInFront(windows[1].window, panel));
}

// 제목 줄을 누르면 앞으로 나온다. OS 창의 순서도 따라야 한다
TEST(LiminalDetached, OrderFollowsContext)
{
	DetachingWindow test({ "A", "B", "C" });
	Liminal::Window* a = test.Find("A");
	Liminal::Window* b = test.Find("B");
	Liminal::Window* c = test.Find("C");
	REQUIRE(a != nullptr && b != nullptr && c != nullptr);
	CHECK(IsInFront(c, b) && IsInFront(b, a) && IsInFront(a, test.window));

	test.context.SetWindowRect(test.context.GetId("A"), { 250, 50, 120, 80 });    // A만 왼쪽으로 튀어나온다
	test.Draw();
	test.Draw();
	test.SendFrom(a, Liminal::EventType::MouseEnter);
	test.SendFrom(a, Liminal::EventType::MouseMove, 10, 5);
	test.Draw();
	test.Draw();
	test.SendFrom(a, Liminal::EventType::MouseButtonDown);
	for (int i = 0; i < 3; ++i)
		test.Draw();
	CHECK(IsInFront(a, c) && IsInFront(c, b) && IsInFront(b, test.window));
}

// Liminal이 실제로 보내는 이벤트로 끝까지 이어지는지
TEST(LiminalDetached, PressCapturesPanelAndKeepsFocus)
{
	DetachingWindow test({ "Panel" });
	Liminal::Window* panel = test.Find("Panel");
	REQUIRE(panel != nullptr);
	const HWND handle = ToHwnd(panel);
	const HWND focused = GetFocus();
	Liminal::Event event;
	const auto drain = [&]
	{
		while (Liminal::NextEvent(event))
			test.platform.HandleEvent(event);
		test.Draw();
	};
	drain();
	SendMessageW(handle, WM_MOUSEMOVE, 0, MAKELPARAM(50, 22));
	drain();
	drain();
	CHECK((test.context.GetInput().mousePosition == Vec2{ 350, 72 }));
	SendMessageW(handle, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(50, 22));
	CHECK(GetCapture() == handle && GetFocus() == focused);
	drain();

	// 누르고 있는 동안 창이 닫혀 숨어도 뗌을 받는다
	test.open.clear();
	for (int i = 0; i < 6; ++i)
		drain();
	CHECK(!IsShown(panel) && GetCapture() == handle && test.context.GetInput().IsDown(MouseButton::Left));
	SendMessageW(handle, WM_LBUTTONUP, 0, MAKELPARAM(50, 22));
	drain();
	CHECK(GetCapture() == nullptr && !test.context.GetInput().IsDown(MouseButton::Left));
}
#endif
