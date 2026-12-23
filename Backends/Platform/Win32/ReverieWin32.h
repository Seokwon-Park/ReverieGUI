#pragma once
#include <cstdint>
#include <optional>

struct HWND__;   // Windows.h를 공개 헤더에 넣지 않는다. HWND는 HWND__*다

namespace Reverie
{
	class Context;
	enum class MouseCursor : std::uint8_t;

	// Win32 창 메시지를 Context의 입력으로 바꾸고 클립보드와 한글 입력기를 연결한다.
	// 창은 만들지 않고 앱의 것을 쓴다. 한글을 받으려면 RegisterClassW로 만든 유니코드 창이어야 한다.
	//
	//   LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
	//   {
	//       if (const auto result = platform.HandleMessage(window, message, wParam, lParam))
	//           return *result;
	//       ... 앱의 처리와 DefWindowProcW
	//   }
	//   ...
	//   context.EndFrame();
	//   platform.Update(window);
	class Win32Platform
	{
	public:
		// _context가 이 객체보다 오래 살아야 한다.
		// _takesInput이면 UI가 쓰는 마우스와 키를 앱에 넘기지 않는다. 게임 화면이나 다른 UI 위에 겹쳐 그릴 때 쓴다.
		// 앱이 가져간 버튼은 SetCapture도 앱이 부른다.
		explicit Win32Platform(Context& _context, bool _takesInput = false);
		~Win32Platform();

		Win32Platform(const Win32Platform&) = delete;
		Win32Platform& operator=(const Win32Platform&) = delete;

		// 값이 있으면 앱은 더 처리하지 말고 그 값을 WindowProc에서 돌려준다. 조합 중인 글자를 InputText가
		// 직접 그리므로 Windows가 또 그리지 않게 막는 것이다. 위젯이 커서 모양을 정했을 때의 WM_SETCURSOR도 그렇다.
		// 나머지 메시지는 읽기만 하고 가로채지 않는다. _takesInput이면 UI가 쓰는 입력도 값이 있다.
		// 마우스 버튼이 눌려 있는 동안 SetCapture로 창 밖의 움직임도 받는다.
		// WM_CHAR를 받으려면 메시지 루프에서 TranslateMessage를 불러야 한다.
		[[nodiscard]] std::optional<std::intptr_t> HandleMessage(HWND__* _window, unsigned int _message, std::uintptr_t _wParam, std::intptr_t _lParam);

		// EndFrame 뒤에 매 프레임 부른다. 위젯이 바라는 모양으로 마우스 커서를 바꾸고, 글자를 입력받는 위젯이 있을 때만 한글 입력기를 켠다.
		// 켜 두기만 하면 한글 상태에서 누른 단축키를 입력기가 가져간다.
		// 한 창을 다른 UI와 함께 쓰면 그 UI가 글자를 입력받는지를 _appWantsText로 알린다. 그동안에도 입력기를 켜 둔다.
		void Update(HWND__* _window, bool _appWantsText = false);

		// 지금 마우스를 UI가 쓰고 있다. 누르고 있는 동안에는 누른 순간의 주인이 바뀌지 않는다.
		[[nodiscard]] bool OwnsMouse() const { return mouseOwned; }

	private:
		[[nodiscard]] std::optional<std::intptr_t> ReadMessage(HWND__* _window, unsigned int _message, std::uintptr_t _wParam, std::intptr_t _lParam);
		void SetMouseOwned(HWND__* _window, bool _owned);
		void OnButton(HWND__* _window, int _button, bool _down, std::uintptr_t _wParam, std::intptr_t _lParam);
		void OnCharacter(wchar_t _unit);
		void OnComposition(HWND__* _window, std::intptr_t _lParam);
		void EndComposition(HWND__* _window, bool _keepText);
		void MoveCandidateWindow(HWND__* _window);
		void TrackLeave(HWND__* _window);
		void ApplyCursor(HWND__* _window) const;

		Context&      context;
		bool          takesInput = false;
		bool          mouseOwned = false;
		std::uint32_t buttonsDown = 0;    // 버튼마다 비트 하나
		bool          trackingLeave = false;
		MouseCursor   shownCursor = {};

		HWND__*       window = nullptr;         // 마지막으로 메시지를 받은 창. 클립보드의 주인이 된다
		wchar_t       highSurrogate = 0;        // 이모지는 WM_CHAR 두 번에 나뉘어 온다
		bool          composing = false;
		bool          inputMethodOn = true;     // 창은 켜진 채로 만들어진다
		std::uint64_t composingId = 0;          // 조합을 시작한 위젯
	};
}
