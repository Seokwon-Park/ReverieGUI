#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

struct HWND__;   // Windows.h를 공개 헤더에 넣지 않는다. HWND는 HWND__*다

namespace Reverie
{
	class Context;
	struct DetachedWindow;
	enum class MouseCursor : std::uint8_t;

	// 앱의 창 밖으로 나간 창이 쓰는 OS 창 하나
	struct Win32DetachedWindow
	{
		HWND__*               handle = nullptr;     // Win32Platform이 지워질 때까지 그대로다. 닫히면 숨겼다가 다음 창에 다시 쓴다
		const DetachedWindow* content = nullptr;    // 이번 프레임에 그릴 것. 없으면 닫혔다
	};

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

		// 창이 있는 모니터의 배율을 Context에 알린다. Update가 매 프레임 부르므로, 첫 프레임부터 맞추고 싶을 때만 BeginFrame 전에 한 번 부른다.
		// 앱이 배율을 다룬다고 Windows에 알리지 않았으면 언제나 100%다. 그때는 Windows가 화면을 늘려서 흐리게 보인다.
		void UpdateScale(HWND__* _window);

		// 떠 있는 창을 앱의 창 밖으로 끌어낼 수 있게 한다. OS 창은 Update가 만들고 옮긴다. 메시지도 스스로 받으므로 HandleMessage에 넘기지 않는다.
		// 앱의 창에 딸린 창이라 언제나 그보다 앞에 있고 함께 최소화되며, 눌러도 키보드 포커스는 앱의 창에 남는다.
		// 그리는 것은 앱이 한다. Update 뒤에 GetDetachedWindows의 순서마다 스왑체인을 하나씩 두고 content를 그린다.
		// 이 객체는 그 스왑체인을 모두 지운 뒤, 앱의 창보다 먼저 지운다.
		void EnableDetaching() { detaching = true; }

		// 순서는 바뀌지 않고 뒤에 늘어나기만 한다. Update 뒤부터 다음 BeginFrame 전까지 유효하다.
		[[nodiscard]] std::span<const Win32DetachedWindow> GetDetachedWindows() const { return detachedWindows; }

		// OS 창은 투명한 채로 나타난다. 앱이 첫 그림을 화면에 낸 뒤 true로 불러야 빈 창이 보이지 않는다.
		// 닫힌 창은 앱의 창을 그려서 화면에 낸 뒤 false로 부르면 깜빡이지 않는다. 부르지 않아도 몇 프레임 뒤에 숨는다.
		// 어느 스레드에서 불러도 된다.
		static void SetRevealed(HWND__* _window, bool _revealed);

		// 지금 마우스를 UI가 쓰고 있다. 누르고 있는 동안에는 누른 순간의 주인이 바뀌지 않는다.
		[[nodiscard]] bool OwnsMouse() const { return mouseOwned; }

	private:
		struct DetachedState
		{
			std::uint64_t id = 0;               // 마지막으로 보여 준 것
			int           x = 0;                // 화면 좌표
			int           y = 0;
			int           width = 0;
			int           height = 0;
			bool          visible = false;
			bool          takesMouse = true;
			int           idleFrames = 0;       // 그릴 것이 없어진 뒤로 지난 프레임
		};

		static std::intptr_t __stdcall DetachedWindowProc(HWND__* _window, unsigned int _message, std::uintptr_t _wParam, std::intptr_t _lParam);
		[[nodiscard]] std::intptr_t HandleDetachedMessage(HWND__* _window, unsigned int _message, std::uintptr_t _wParam, std::intptr_t _lParam);
		[[nodiscard]] bool IsDetached(HWND__* _window) const;
		void UpdateDetachedWindows();
		void UpdateDesktop();
		[[nodiscard]] std::size_t CreateDetachedWindow();
		void ShowDetachedWindow(std::size_t _index, const DetachedWindow& _content);

		[[nodiscard]] std::optional<std::intptr_t> ReadMessage(HWND__* _window, unsigned int _message, std::uintptr_t _wParam, std::intptr_t _lParam);
		void SetMouseOwned(bool _owned);
		void OnMouseMove(HWND__* _window, float _x, float _y);
		void OnMouseLeave(HWND__* _window);
		void OnButton(HWND__* _window, int _button, bool _down, std::uintptr_t _wParam, float _x, float _y);
		void OnCharacter(wchar_t _unit);
		void OnComposition(HWND__* _window, std::intptr_t _lParam);
		void EndComposition(HWND__* _window, bool _keepText);
		void MoveCandidateWindow(HWND__* _window);
		void TrackLeave(HWND__* _window);
		void ApplyCursor(HWND__* _window) const;

		Context&      context;
		bool          takesInput = false;
		bool          mouseOwned = false;
		std::uint32_t buttonsDown = 0;          // 버튼마다 비트 하나
		HWND__*       mouseWindow = nullptr;    // 마우스가 마지막으로 움직인 창
		HWND__*       leaveWindow = nullptr;    // 마우스가 나가면 알려 달라고 해 둔 창
		MouseCursor   shownCursor = {};

		HWND__*       window = nullptr;         // 앱의 창. 클립보드의 주인이 된다
		wchar_t       highSurrogate = 0;        // 이모지는 WM_CHAR 두 번에 나뉘어 온다
		bool          composing = false;
		bool          inputMethodOn = true;     // 창은 켜진 채로 만들어진다
		std::uint64_t composingId = 0;          // 조합을 시작한 위젯

		bool                             detaching = false;
		int                              desktopX = 0;       // Context에 알려 준 앱 창의 자리
		int                              desktopY = 0;
		std::vector<Win32DetachedWindow> detachedWindows;
		std::vector<DetachedState>       detachedStates;     // detachedWindows와 같은 순서
		std::vector<HWND__*>             detachedOrder;      // 지금의 앞뒤 순서. 뒤에서 앞으로
	};
}
