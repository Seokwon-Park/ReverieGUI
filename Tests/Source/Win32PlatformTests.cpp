// 숨긴 창에 메시지를 직접 넣어 Context에 전달되는 입력을 본다. 실제 마우스는 쓰지 않는다.
#include <Windows.h>

#include "ReverieGUI/ReverieGUI.h"
#include "ReverieWin32.h"
#include "TestFramework.h"

using namespace Reverie;

namespace
{
	LRESULT CALLBACK TestWindowProc(HWND _window, UINT _message, WPARAM _wParam, LPARAM _lParam)
	{
		if (auto* platform = reinterpret_cast<Win32Platform*>(GetWindowLongPtrW(_window, GWLP_USERDATA)))
			platform->HandleMessage(_window, _message, _wParam, _lParam);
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
