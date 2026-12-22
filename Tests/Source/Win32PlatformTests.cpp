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
	LRESULT CALLBACK TestWindowProc(HWND _window, UINT _message, WPARAM _wParam, LPARAM _lParam)
	{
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
		Win32Platform platform{ context };
		HWND          window = nullptr;

		TestWindow()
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
	// 글자는 그대로, 키는 "<번호>"로 적는다
	std::string Describe(const InputState& _input)
	{
		std::string result;
		for (const KeyboardEvent& event : _input.keyboard)
		{
			if (const auto* character = std::get_if<CharacterEvent>(&event))
				AppendUtf8(result, character->codepoint);
			else
				result += "<" + std::to_string(static_cast<int>(std::get<KeyEvent>(event).key)) + ">";
		}
		return result;
	}
}

TEST(Win32Keyboard, CharactersAndKeysKeepOrder)
{
	TestWindow test;
	REQUIRE(test.window != nullptr);
	test.SendKey(WM_CHAR, L'a');
	test.SendKey(WM_KEYDOWN, VK_LEFT);
	test.SendKey(WM_CHAR, 0xD55C);          // 한
	test.SendKey(WM_CHAR, 0xD83D);          // 이모지는 두 번에 나뉘어 온다
	test.SendKey(WM_CHAR, 0xDE00);
	test.SendKey(WM_KEYDOWN, VK_F5);        // 쓰지 않는 키
	test.SendKey(WM_CHAR, 0xDE00);          // 짝이 없는 뒤쪽 절반
	test.SendKey(WM_KEYDOWN, VK_BACK);
	test.SendKey(WM_CHAR, 8);               // TranslateMessage가 만드는 제어 문자
	CHECK(Describe(test.Frame()) == "a<0>\xED\x95\x9C\xF0\x9F\x98\x80<6>");
	CHECK(test.Frame().keyboard.empty());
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
