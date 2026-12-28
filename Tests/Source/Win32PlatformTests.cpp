// 숨긴 창에 메시지를 직접 넣어 Context에 전달되는 입력을 본다. 실제 마우스는 쓰지 않는다.
#include <string>
#include <variant>

#include <Windows.h>
#include <imm.h>

#include "ReverieGUI/ReverieGUI.h"
#include "ReverieWin32.h"
#include "TestFramework.h"

using namespace Reverie;

namespace
{
	int contextMenus = 0;    // 창이 받은 WM_CONTEXTMENU의 수

	LRESULT CALLBACK TestWindowProc(HWND _window, UINT _message, WPARAM _wParam, LPARAM _lParam)
	{
		contextMenus += _message == WM_CONTEXTMENU;
		if (auto* platform = reinterpret_cast<Win32Platform*>(GetWindowLongPtrW(_window, GWLP_USERDATA)))
		{
			if (const auto result = platform->HandleMessage(_window, _message, _wParam, _lParam))
				return *result;
		}
		return DefWindowProcW(_window, _message, _wParam, _lParam);
	}

	struct TestWindow
	{
		Context       context;
		Win32Platform platform;
		HWND          window = nullptr;

		explicit TestWindow(bool _takesInput = false)
			: platform(context, _takesInput)
		{
			WNDCLASSW windowClass = {};
			windowClass.lpfnWndProc = TestWindowProc;
			windowClass.hInstance = GetModuleHandleW(nullptr);
			windowClass.lpszClassName = L"ReverieGUI.Tests";
			RegisterClassW(&windowClass);
			window = CreateWindowExW(0, windowClass.lpszClassName, L"", WS_POPUP, 0, 0, 200, 200, nullptr, nullptr, windowClass.hInstance, nullptr);
			if (window != nullptr)
				SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&platform));
		}

		~TestWindow()
		{
			if (window != nullptr)
				DestroyWindow(window);
		}

		void Send(UINT _message, int _x = 0, int _y = 0) { SendMessageW(window, _message, 0, MAKELPARAM(_x, _y)); }

		void SendKey(UINT _message, WPARAM _key) { SendMessageW(window, _message, _key, 0); }

		const InputState& Frame()
		{
			context.BeginFrame(0.0f, { 200, 200 });
			context.EndFrame();
			return context.GetInput();
		}
	};
}

TEST(Win32, MoveAndButtons)
{
	TestWindow test;
	REQUIRE(test.window != nullptr);
	test.Send(WM_MOUSEMOVE, 30, 40);
	CHECK((test.Frame().mousePosition == Vec2{ 30, 40 }));
	CHECK(test.context.GetInput().mouseInside);

	test.Send(WM_RBUTTONDOWN, 30, 40);
	CHECK(test.Frame().IsPressed(MouseButton::Right));
	CHECK(!test.context.GetInput().IsDown(MouseButton::Left));
	test.Send(WM_RBUTTONUP, 30, 40);
	CHECK(test.Frame().IsReleased(MouseButton::Right));
}

TEST(Win32, WheelAddsUpInSteps)
{
	TestWindow test;
	REQUIRE(test.window != nullptr);
	SendMessageW(test.window, WM_MOUSEWHEEL, MAKEWPARAM(0, 120), 0);
	SendMessageW(test.window, WM_MOUSEWHEEL, MAKEWPARAM(0, 60), 0);
	CHECK(test.Frame().mouseWheel == 1.5f);
	SendMessageW(test.window, WM_MOUSEWHEEL, MAKEWPARAM(MK_SHIFT, static_cast<WORD>(-240)), 0);
	CHECK(test.Frame().mouseWheel == -2.0f);
	CHECK(test.Frame().mouseWheel == 0.0f);
}

TEST(Win32, CursorFollowsWidget)
{
	TestWindow test;
	REQUIRE(test.window != nullptr);
	const auto frame = [&](MouseCursor _cursor)
	{
		test.context.BeginFrame(0.0f, { 200, 200 });
		test.context.SetMouseCursor(_cursor);
		test.context.EndFrame();
		test.platform.Update(test.window);
	};
	const LPARAM client = MAKELPARAM(HTCLIENT, WM_MOUSEMOVE);
	test.context.AddMousePosition({ 10, 10 });

	frame(MouseCursor::ResizeDiagonalDown);     // 메시지 없이도 바뀐다
	CHECK(GetCursor() == LoadCursorW(nullptr, IDC_SIZENWSE));
	CHECK(test.platform.HandleMessage(test.window, WM_SETCURSOR, 0, client) == 1);
	CHECK(!test.platform.HandleMessage(test.window, WM_SETCURSOR, 0, MAKELPARAM(HTCAPTION, WM_MOUSEMOVE)));

	frame(MouseCursor::Arrow);
	CHECK(GetCursor() == nullptr);              // 이 테스트의 창 클래스에는 커서가 없다
	CHECK(!test.platform.HandleMessage(test.window, WM_SETCURSOR, 0, client));
}

TEST(Win32, DetachedWindowFollowsContent)
{
	TestWindow test;
	REQUIRE(test.window != nullptr);
	test.platform.EnableDetaching();
	bool open = true;
	int clicks = 0;
	const auto frame = [&]
	{
		test.context.BeginFrame(0.0f, { 200, 200 });
		if (open)
		{
			const WindowScope window(test.context, "Panel", { .rect = { 300, 50, 120, 80 }, .minSize = { 50, 50 }, .padding = Padding::All(12) });
			clicks += Button(test.context, "Hit", Size::Grow());
		}
		test.context.EndFrame();
		test.platform.Update(test.window);
	};
	SetWindowPos(test.window, nullptr, 40, 30, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	frame();                                // 앱의 창과 모니터의 자리를 알린다
	frame();
	REQUIRE(test.platform.GetDetachedWindows().size() == 1);
	const HWND handle = test.platform.GetDetachedWindows()[0].handle;
	CHECK(test.platform.GetDetachedWindows()[0].content != nullptr);
	CHECK(IsWindowVisible(handle));
	CHECK(GetWindow(handle, GW_OWNER) == test.window);
	RECT actual = {};
	GetWindowRect(handle, &actual);
	CHECK(actual.left == 340 && actual.top == 80 && actual.right == 460 && actual.bottom == 160);

	// 마우스의 위치는 앱의 창 기준으로 바뀌고, 누르는 동안에는 앱의 창이 붙잡는다
	SendMessageW(handle, WM_MOUSEMOVE, 0, MAKELPARAM(50, 22));
	frame();
	CHECK((test.context.GetInput().mousePosition == Vec2{ 350, 72 }));
	frame();
	SendMessageW(handle, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(50, 22));
	CHECK(GetCapture() == test.window);
	frame();
	test.Send(WM_LBUTTONUP, 350, 72);
	CHECK(GetCapture() == nullptr);
	frame();
	CHECK(clicks == 1);

	// 앱의 창이 움직여도 화면의 제자리에 있다
	SetWindowPos(test.window, nullptr, 60, 50, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	frame();
	frame();
	CHECK((*test.context.GetWindowRect(test.context.GetId("Panel")) == Rect{ 280, 30, 120, 80 }));
	GetWindowRect(handle, &actual);
	CHECK(actual.left == 340 && actual.top == 80);

	// 닫히면 잠시 뒤에 숨고, 다시 열리면 같은 OS 창을 쓴다
	open = false;
	frame();
	CHECK(test.platform.GetDetachedWindows()[0].content == nullptr);
	for (int i = 0; i < 5; ++i)
		frame();
	CHECK(!IsWindowVisible(handle));
	open = true;
	frame();
	CHECK(test.platform.GetDetachedWindows().size() == 1);
	CHECK(IsWindowVisible(handle));
}

TEST(Win32, LeavingToOwnWindowKeepsMouse)
{
	TestWindow test;
	REQUIRE(test.window != nullptr);
	test.platform.EnableDetaching();
	const auto frame = [&]
	{
		test.context.BeginFrame(0.0f, { 200, 200 });
		{
			const WindowScope window(test.context, "Panel", { .rect = { 300, 50, 120, 80 } });
		}
		test.context.EndFrame();
		test.platform.Update(test.window);
	};
	frame();
	test.context.SetWindowRect(test.context.GetId("Panel"), { 300, 50, 120, 80 });
	frame();
	REQUIRE(test.platform.GetDetachedWindows().size() == 1);
	const HWND handle = test.platform.GetDetachedWindows()[0].handle;

	test.Send(WM_MOUSEMOVE, 190, 60);
	SendMessageW(handle, WM_MOUSEMOVE, 0, MAKELPARAM(10, 10));
	test.Send(WM_MOUSELEAVE);               // 새 창의 이동보다 늦게 올 수 있다
	frame();
	CHECK(test.context.GetInput().mouseInside);
	SendMessageW(handle, WM_MOUSELEAVE, 0, 0);
	frame();
	CHECK(!test.context.GetInput().mouseInside);
}

TEST(Win32, DoubleClickMessageCountsAsPress)
{
	TestWindow test;
	REQUIRE(test.window != nullptr);
	test.Send(WM_MOUSEMOVE, 5, 5);
	test.Frame();
	test.Send(WM_LBUTTONDBLCLK, 5, 5);
	CHECK(test.Frame().IsPressed(MouseButton::Left));
	test.Send(WM_LBUTTONUP, 5, 5);
}

TEST(Win32, CaptureLastsUntilAllButtonsAreUp)
{
	TestWindow test;
	REQUIRE(test.window != nullptr);
	test.Send(WM_LBUTTONDOWN, 10, 10);
	CHECK(GetCapture() == test.window);
	test.Send(WM_RBUTTONDOWN, 10, 10);
	test.Send(WM_LBUTTONUP, 10, 10);
	CHECK(GetCapture() == test.window);
	test.Send(WM_RBUTTONUP, 10, 10);
	CHECK(GetCapture() == nullptr);
}

TEST(Win32, DragOutsideGivesNegativePosition)
{
	TestWindow test;
	REQUIRE(test.window != nullptr);
	test.Send(WM_LBUTTONDOWN, 10, 10);
	test.Frame();
	test.Frame();
	test.Send(WM_MOUSELEAVE);
	test.Send(WM_MOUSEMOVE, -15, -20);
	const InputState& input = test.Frame();
	CHECK(input.mouseInside);
	CHECK((input.mousePosition == Vec2{ -15, -20 }));
	test.Send(WM_LBUTTONUP, -15, -20);
}

TEST(Win32, LosingCaptureOrFocusCancelsPress)
{
	for (const UINT message : { static_cast<UINT>(WM_KILLFOCUS), static_cast<UINT>(WM_CANCELMODE), 0u })
	{
		TestWindow test;
		REQUIRE(test.window != nullptr);
		test.Send(WM_MOUSEMOVE, 10, 10);
		test.Frame();
		test.Send(WM_LBUTTONDOWN, 10, 10);
		CHECK(test.Frame().IsDown(MouseButton::Left));
		if (message != 0)
			test.Send(message);
		else
			ReleaseCapture();    // 다른 코드가 캡처를 놓아 버린 경우
		CHECK(!test.Frame().IsDown(MouseButton::Left));
		CHECK(!test.context.GetInput().IsReleased(MouseButton::Left));    // 클릭으로 이어지면 안 된다
		CHECK(GetCapture() == nullptr);
	}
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

TEST(Win32Keyboard, CharactersAndKeysKeepOrder)
{
	TestWindow test;
	REQUIRE(test.window != nullptr);
	test.context.SetFocus(1);               // 글자를 치는 중이면 한 프레임에 모두 처리한다
	test.SendKey(WM_CHAR, L'a');
	test.SendKey(WM_KEYDOWN, VK_LEFT);
	test.SendKey(WM_CHAR, 0xD55C);          // 한
	test.SendKey(WM_CHAR, 0xD83D);          // 이모지는 두 번에 나뉘어 온다
	test.SendKey(WM_CHAR, 0xDE00);
	test.SendKey(WM_KEYDOWN, VK_F5);
	test.SendKey(WM_KEYDOWN, VK_F13);       // 쓰지 않는 키
	test.SendKey(WM_CHAR, 0xDE00);          // 짝이 없는 뒤쪽 절반
	test.SendKey(WM_KEYDOWN, VK_BACK);
	test.SendKey(WM_CHAR, 8);               // TranslateMessage가 만드는 제어 문자
	CHECK(Describe(test.Frame()) == "a<Left>\xED\x95\x9C\xF0\x9F\x98\x80<F5><Backspace>");
	CHECK(test.Frame().keyboard.empty());
}

TEST(Win32Keyboard, EveryKeyIsMapped)
{
	constexpr WPARAM Keys[] =
	{
		VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_HOME, VK_END, VK_PRIOR, VK_NEXT, VK_INSERT, VK_BACK, VK_DELETE, VK_RETURN, VK_ESCAPE, VK_TAB, VK_SPACE,
		'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z',
		'0', '1', '2', '3', '4', '5', '6', '7', '8', '9',
		VK_F1, VK_F2, VK_F3, VK_F4, VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10, VK_F11, VK_F12,
		VK_OEM_MINUS, VK_OEM_PLUS, VK_OEM_4, VK_OEM_6, VK_OEM_5, VK_OEM_1, VK_OEM_7, VK_OEM_3, VK_OEM_COMMA, VK_OEM_PERIOD, VK_OEM_2,
	};
	static_assert(std::size(Keys) == static_cast<std::size_t>(Key::Count));
	TestWindow test;
	REQUIRE(test.window != nullptr);
	for (std::size_t i = 0; i < std::size(Keys); ++i)
	{
		(void)test.platform.HandleMessage(test.window, i % 2 == 0 ? WM_KEYDOWN : WM_SYSKEYDOWN, Keys[i], i % 3 == 0 ? 1 << 30 : 0);
		const InputState& input = test.Frame();
		REQUIRE(input.keyboard.size() == 1);
		const KeyEvent event = std::get<KeyEvent>(input.keyboard[0]);
		CHECK(event.key == static_cast<Key>(i) && event.repeated == (i % 3 == 0));
	}
}

TEST(Win32Keyboard, ReadsModifiers)
{
	TestWindow test;
	REQUIRE(test.window != nullptr);
	BYTE before[256] = {};
	GetKeyboardState(before);
	BYTE state[256] = {};
	state[VK_CONTROL] = 0x80;
	SetKeyboardState(state);                // 이 스레드가 보는 상태만 바뀐다
	test.SendKey(WM_KEYDOWN, 'C');
	SetKeyboardState(before);
	const InputState& input = test.Frame();
	REQUIRE(input.keyboard.size() == 1);
	const KeyEvent key = std::get<KeyEvent>(input.keyboard[0]);
	CHECK(key.key == Key::C && key.modifiers.ctrl && !key.modifiers.shift);

	SendMessageW(test.window, WM_LBUTTONDOWN, MK_LBUTTON | MK_SHIFT, 0);
	test.Frame();
	CHECK(test.Frame().mouseModifiers.shift);
	test.Send(WM_LBUTTONUP);
}

TEST(Win32Keyboard, InputMethodFollowsFocus)
{
	TestWindow test;
	REQUIRE(test.window != nullptr);
	const auto isOn = [&]
	{
		const HIMC method = ImmGetContext(test.window);
		if (method != nullptr)
			ImmReleaseContext(test.window, method);
		return method != nullptr;
	};
	if (!isOn())
		return;    // 입력기가 없는 Windows

	test.Frame();
	test.platform.Update(test.window);
	CHECK(!isOn());
	test.context.SetFocus(1);
	test.platform.Update(test.window);
	CHECK(isOn());
	test.context.SetFocus(InvalidWidgetId);
	test.platform.Update(test.window);
	CHECK(!isOn());
}

TEST(Win32Keyboard, CompositionMessagesAreTakenOnlyWhileTyping)
{
	TestWindow test;
	REQUIRE(test.window != nullptr);
	CHECK(!test.platform.HandleMessage(test.window, WM_IME_STARTCOMPOSITION, 0, 0));
	test.context.SetFocus(1);
	CHECK(test.platform.HandleMessage(test.window, WM_IME_STARTCOMPOSITION, 0, 0) == 0);
	CHECK(test.platform.HandleMessage(test.window, WM_IME_COMPOSITION, 0, 0) == 0);
	(void)test.platform.HandleMessage(test.window, WM_IME_ENDCOMPOSITION, 0, 0);
	CHECK(test.Frame().composition.empty());
}

// ---------------------------------------------------------------- 다른 UI와 함께 쓰기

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
			platform.Update(window, _appWantsText);
		}

		// UI가 가져갔는지
		bool Takes(UINT _message, int _x, int _y) { return platform.HandleMessage(window, _message, 0, MAKELPARAM(_x, _y)).has_value(); }
		bool TakesKey(UINT _message, WPARAM _key) { return platform.HandleMessage(window, _message, _key, 0).has_value(); }
	};
}

TEST(Win32Shared, MouseGoesToWhatIsUnderIt)
{
	SharedWindow test;
	REQUIRE(test.window != nullptr);
	CHECK(!test.Takes(WM_MOUSEMOVE, 5, 5));
	CHECK(!test.platform.OwnsMouse());
	CHECK(!test.Takes(WM_MOUSEWHEEL, 0, 0));
	CHECK(test.Takes(WM_MOUSEMOVE, 60, 60));     // 프레임을 기다리지 않고 바로 안다
	CHECK(test.platform.OwnsMouse());
	CHECK(test.Takes(WM_MOUSEWHEEL, 0, 0));
	CHECK(test.Takes(WM_XBUTTONDOWN, 60, 60));
	CHECK(!test.Takes(WM_XBUTTONUP, 60, 60));

	// 움직임 없이 바로 눌러도 그 자리로 판정한다
	CHECK(!test.Takes(WM_LBUTTONDOWN, 5, 5));
	CHECK(!test.Takes(WM_LBUTTONUP, 5, 5));
	CHECK(test.Takes(WM_LBUTTONDOWN, 60, 60));
	CHECK(test.Takes(WM_LBUTTONUP, 60, 60));

	(void)test.Takes(WM_MOUSELEAVE, 0, 0);
	CHECK(!test.platform.OwnsMouse());
}

TEST(Win32Shared, PressKeepsItsOwnerUntilRelease)
{
	SharedWindow test;
	REQUIRE(test.window != nullptr);
	// UI에서 시작한 끌기
	CHECK(test.Takes(WM_LBUTTONDOWN, 60, 60));
	CHECK(GetCapture() == test.window);
	CHECK(test.Takes(WM_MOUSEMOVE, 190, 190));
	CHECK(test.Takes(WM_RBUTTONDOWN, 190, 190));
	CHECK(test.Takes(WM_RBUTTONUP, 190, 190));
	test.Draw();
	CHECK(test.Takes(WM_LBUTTONUP, 190, 190));
	CHECK(GetCapture() == nullptr);
	CHECK(!test.platform.OwnsMouse());

	// 앱에서 시작한 끌기. 캡처는 앱의 일이다
	CHECK(!test.Takes(WM_LBUTTONDOWN, 190, 190));
	CHECK(GetCapture() == nullptr);
	SetCapture(test.window);
	CHECK(!test.Takes(WM_MOUSEMOVE, 60, 60));
	CHECK(!test.Takes(WM_RBUTTONDOWN, 60, 60));
	CHECK(!test.Takes(WM_RBUTTONUP, 60, 60));
	test.Draw();
	CHECK(!test.platform.OwnsMouse());
	test.Send(WM_KILLFOCUS);                      // 다른 UI가 끌면서 새 창을 열 때도 온다
	CHECK(GetCapture() == test.window);
	CHECK(!test.Takes(WM_LBUTTONUP, 60, 60));
	CHECK(GetCapture() == test.window);
	CHECK(test.platform.OwnsMouse());
	ReleaseCapture();
}

TEST(Win32Shared, RightReleaseOpensNoSystemMenu)
{
	SharedWindow test;
	REQUIRE(test.window != nullptr);
	contextMenus = 0;
	CHECK(test.Takes(WM_RBUTTONDOWN, 60, 60));
	CHECK(test.Takes(WM_RBUTTONUP, 60, 60));
	CHECK(contextMenus == 0);
	test.Send(WM_RBUTTONDOWN, 190, 190);          // 앱의 것은 그대로다
	test.Send(WM_RBUTTONUP, 190, 190);
	CHECK(contextMenus == 1);
}

TEST(Win32Shared, ReleaseWithoutPressGoesToApp)
{
	SharedWindow test;
	REQUIRE(test.window != nullptr);
	CHECK(test.Takes(WM_MOUSEMOVE, 60, 60));
	CHECK(!test.Takes(WM_LBUTTONUP, 60, 60));
	CHECK(!test.TakesKey(WM_KEYUP, 'W'));
}

TEST(Win32Shared, KeysGoToFocusedField)
{
	SharedWindow test;
	REQUIRE(test.window != nullptr);
	CHECK(!test.TakesKey(WM_KEYDOWN, 'W'));
	CHECK(!test.TakesKey(WM_CHAR, 'w'));
	CHECK(!test.TakesKey(WM_KEYDOWN, VK_ESCAPE));
	test.Draw();
	test.context.SetFocus(test.field);
	test.Draw();
	REQUIRE(test.context.WantsTextInput());
	CHECK(test.TakesKey(WM_KEYDOWN, 'W'));
	CHECK(test.TakesKey(WM_CHAR, 'w'));
	CHECK(test.TakesKey(WM_KEYDOWN, VK_ESCAPE));
	CHECK(!test.TakesKey(WM_KEYUP, 'W'));

	// 앱을 오른쪽 버튼으로 눌러도 키보드가 앱으로 간다. 그 전에 친 글자는 칸에 남는다
	CHECK(!test.Takes(WM_RBUTTONDOWN, 5, 5));
	CHECK(!test.Takes(WM_RBUTTONUP, 5, 5));
	for (int i = 0; i < 4; ++i)
		test.Draw();
	CHECK(!test.context.WantsTextInput());
	CHECK(!test.TakesKey(WM_KEYDOWN, 'W'));
}

TEST(Win32Shared, OpenPopupTakesEverythingAndEscape)
{
	SharedWindow test;
	REQUIRE(test.window != nullptr);
	test.popup = true;
	test.Draw();
	test.Draw();
	CHECK(test.TakesKey(WM_KEYDOWN, VK_ESCAPE));
	CHECK(!test.TakesKey(WM_KEYDOWN, 'W'));
	test.Draw();                                 // Esc가 닫았다
	CHECK(!test.TakesKey(WM_KEYDOWN, VK_ESCAPE));

	test.popup = true;
	test.Draw();
	test.Draw();
	CHECK(test.Takes(WM_LBUTTONDOWN, 190, 190)); // 닫는 데 쓴 누름은 뒤로 전하지 않는다
	for (int i = 0; i < 3; ++i)                  // 화면이 막 바뀌었으면 누름을 한 프레임 미룬다
		test.Draw();
	CHECK(test.Takes(WM_LBUTTONUP, 190, 190));
	CHECK(!test.platform.OwnsMouse());
	CHECK(!test.Takes(WM_LBUTTONDOWN, 190, 190));
	CHECK(!test.Takes(WM_LBUTTONUP, 190, 190));
}

TEST(Win32Shared, CursorOfAppIsReplaced)
{
	SharedWindow test;
	REQUIRE(test.window != nullptr);
	const LPARAM client = MAKELPARAM(HTCLIENT, WM_MOUSEMOVE);
	const HCURSOR appCursor = LoadCursorW(nullptr, IDC_SIZEWE);
	const auto takesCursor = [&] { return test.platform.HandleMessage(test.window, WM_SETCURSOR, 0, client).has_value(); };

	SetCursor(appCursor);
	(void)test.Takes(WM_MOUSEMOVE, 5, 5);
	test.Draw();
	CHECK(!takesCursor());
	CHECK(GetCursor() == appCursor);
	(void)test.Takes(WM_MOUSEMOVE, 60, 100);
	CHECK(GetCursor() == nullptr);               // 이 테스트의 창 클래스에는 커서가 없다
	CHECK(takesCursor());

	// UI가 바꾼 커서를 되돌리느라 앱이 새로 정한 것을 덮지 않는다
	test.cursor = MouseCursor::Text;
	test.Draw();
	CHECK(GetCursor() == LoadCursorW(nullptr, IDC_IBEAM));
	test.cursor = MouseCursor::Arrow;
	(void)test.Takes(WM_MOUSEMOVE, 5, 5);
	SetCursor(appCursor);
	test.Draw();
	CHECK(GetCursor() == appCursor);
}

TEST(Win32Shared, InputMethodStaysOnForApp)
{
	SharedWindow test;
	REQUIRE(test.window != nullptr);
	const auto isOn = [&]
	{
		const HIMC method = ImmGetContext(test.window);
		if (method != nullptr)
			ImmReleaseContext(test.window, method);
		return method != nullptr;
	};
	test.Draw(true);
	if (!isOn())
		return;    // 입력기가 없는 Windows
	CHECK(!test.TakesKey(WM_IME_STARTCOMPOSITION, 0));
	CHECK(!test.TakesKey(WM_IME_COMPOSITION, 0));
	CHECK(!test.TakesKey(WM_IME_SETCONTEXT, TRUE));    // 앱이 조합 중인 글자를 Windows에 맡길 수 있다
	test.Draw(false);
	CHECK(!isOn());
	test.Draw(true);
	CHECK(isOn());
}
