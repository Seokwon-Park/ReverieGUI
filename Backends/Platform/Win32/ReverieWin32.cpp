#include "ReverieWin32.h"

#include <type_traits>

#include <Windows.h>
#include <windowsx.h>

#include "ReverieGUI/Context.h"

#pragma comment(lib, "user32.lib")

static_assert(std::is_same_v<HWND, HWND__*> && sizeof(WPARAM) == sizeof(std::uintptr_t) && sizeof(LPARAM) == sizeof(std::intptr_t));

namespace Reverie
{
	namespace
	{
		// 캡처 중에는 창 왼쪽이나 위로 나가 음수가 될 수 있어서 LOWORD/HIWORD를 쓰면 안 된다
		Vec2 GetPosition(LPARAM _lParam)
		{
			return { static_cast<float>(GET_X_LPARAM(_lParam)), static_cast<float>(GET_Y_LPARAM(_lParam)) };
		}
	}

	void Win32Platform::HandleMessage(HWND__* _window, unsigned int _message, std::uintptr_t _wParam, std::intptr_t _lParam)
	{
		constexpr int Left = static_cast<int>(MouseButton::Left);
		constexpr int Right = static_cast<int>(MouseButton::Right);
		constexpr int Middle = static_cast<int>(MouseButton::Middle);
		(void)_wParam;

		switch (_message)
		{
		case WM_MOUSEMOVE:
			context.AddMousePosition(GetPosition(_lParam));
			TrackLeave(_window);
			break;

		case WM_MOUSELEAVE:
			trackingLeave = false;
			if (buttonsDown == 0)   // 끌고 있는 중에는 밖에서도 위치를 계속 받는다
				context.AddMouseLeave();
			break;

		// CS_DBLCLKS가 있는 창은 두 번째 누름을 DBLCLK로 보낸다
		case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: OnButton(_window, Left, true, _lParam); break;
		case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: OnButton(_window, Right, true, _lParam); break;
		case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: OnButton(_window, Middle, true, _lParam); break;
		case WM_LBUTTONUP: OnButton(_window, Left, false, _lParam); break;
		case WM_RBUTTONUP: OnButton(_window, Right, false, _lParam); break;
		case WM_MBUTTONUP: OnButton(_window, Middle, false, _lParam); break;

		case WM_KILLFOCUS:
		case WM_CANCELMODE:
			if (buttonsDown != 0 && GetCapture() == _window)
				ReleaseCapture();   // 바로 아래 WM_CAPTURECHANGED로 이어진다
			break;

		case WM_CAPTURECHANGED:
			// 우리가 놓은 것이면 buttonsDown이 이미 0이다. 남아 있으면 빼앗겼으므로 뗌이 오지 않는다.
			if (buttonsDown != 0 && reinterpret_cast<HWND>(_lParam) != _window)
			{
				buttonsDown = 0;
				context.AddMouseCancel();
				trackingLeave = false;
				TrackLeave(_window);
			}
			break;
		}
	}

	void Win32Platform::OnButton(HWND__* _window, int _button, bool _down, std::intptr_t _lParam)
	{
		context.AddMousePosition(GetPosition(_lParam));
		context.AddMouseButton(static_cast<MouseButton>(_button), _down);

		const std::uint32_t before = buttonsDown;
		const std::uint32_t bit = 1u << _button;
		buttonsDown = _down ? (buttonsDown | bit) : (buttonsDown & ~bit);

		if (before == 0 && buttonsDown != 0)
		{
			SetCapture(_window);
		}
		else if (before != 0 && buttonsDown == 0)
		{
			if (GetCapture() == _window)
				ReleaseCapture();

			// 창 밖에서 뗐으면 다시 요청하는 즉시 WM_MOUSELEAVE가 온다
			trackingLeave = false;
			TrackLeave(_window);
		}
	}

	void Win32Platform::TrackLeave(HWND__* _window)
	{
		if (trackingLeave)
			return;

		TRACKMOUSEEVENT track = {};
		track.cbSize = sizeof(track);
		track.dwFlags = TME_LEAVE;
		track.hwndTrack = _window;
		trackingLeave = TrackMouseEvent(&track) != FALSE;
	}
}
