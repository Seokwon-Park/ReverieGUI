#pragma once
#include <cstdint>

struct HWND__;   // Windows.h를 공개 헤더에 넣지 않는다. HWND는 HWND__*다

namespace Reverie
{
	class Context;

	// Win32 창 메시지를 Context의 입력으로 바꾼다. 창은 만들지 않고 앱의 것을 쓴다.
	//
	//   LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
	//   {
	//       platform.HandleMessage(window, message, wParam, lParam);
	//       ... 앱의 처리
	//   }
	class Win32Platform
	{
	public:
		// _context가 이 객체보다 오래 살아야 한다
		explicit Win32Platform(Context& _context) : context(_context) {}

		Win32Platform(const Win32Platform&) = delete;
		Win32Platform& operator=(const Win32Platform&) = delete;

		// 메시지를 읽기만 하고 가로채지 않는다. 앱은 평소처럼 DefWindowProc까지 처리한다.
		// 마우스 버튼이 눌려 있는 동안 SetCapture로 창 밖의 움직임도 받는다.
		void HandleMessage(HWND__* _window, unsigned int _message, std::uintptr_t _wParam, std::intptr_t _lParam);

	private:
		void OnButton(HWND__* _window, int _button, bool _down, std::intptr_t _lParam);
		void TrackLeave(HWND__* _window);

		Context&      context;
		std::uint32_t buttonsDown = 0;    // 버튼마다 비트 하나
		bool          trackingLeave = false;
	};
}
