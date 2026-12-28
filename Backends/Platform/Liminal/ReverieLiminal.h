#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Liminal
{
	class Window;
	struct Event;
	enum class CursorShape : std::uint8_t;
}

namespace Reverie
{
	class Context;
	struct DetachedWindow;

	// 앱의 창 밖으로 나간 창이 쓰는 OS 창 하나
	struct LiminalDetachedWindow
	{
		Liminal::Window*      window = nullptr;     // LiminalPlatform이 지워질 때까지 그대로다. 닫히면 숨겼다가 다음 창에 다시 쓴다
		const DetachedWindow* content = nullptr;    // 이번 프레임에 그릴 것. 없으면 닫혔다
	};

	// Liminal 창의 이벤트를 Context의 입력으로 바꾸고 클립보드와 한글 입력기를 연결한다.
	// 창은 만들지 않고 앱의 것을 쓴다. 조합 중인 글자를 InputText가 직접 그리므로 WindowDesc::systemImeUI를 false로 만든다.
	//
	//   Liminal::PollEvents();
	//   Liminal::Event event;
	//   while (Liminal::NextEvent(event))
	//   {
	//       if (platform.HandleEvent(event))
	//           continue;
	//       ... 앱의 처리
	//   }
	//
	//   const Liminal::Extent size = window->GetFramebufferSize();    // 화면 픽셀이다
	//   context.BeginFrame(deltaTime, { static_cast<float>(size.width), static_cast<float>(size.height) });
	//   ...
	//   context.EndFrame();
	//   platform.Update();
	class LiminalPlatform
	{
	public:
		// _context와 _window가 이 객체보다 오래 살아야 한다. 프레임 밖에서 만든다.
		// _takesInput이면 UI가 쓰는 마우스와 키를 앱에 넘기지 않는다. 게임 화면이나 다른 UI 위에 겹쳐 그릴 때 쓴다.
		// Window::IsKeyDown처럼 지금 상태를 바로 읽는 함수는 UI가 쓰는 입력도 보이므로 OwnsMouse와 Context::WantsTextInput을 함께 본다.
		LiminalPlatform(Context& _context, Liminal::Window& _window, bool _takesInput = false);
		~LiminalPlatform();

		LiminalPlatform(const LiminalPlatform&) = delete;
		LiminalPlatform& operator=(const LiminalPlatform&) = delete;

		// true면 앱은 이 이벤트를 처리하지 않는다. 밖으로 끌어낸 창의 이벤트는 언제나 true이고,
		// 앱의 창의 것은 _takesInput일 때 UI가 쓰는 입력만 true다. 키를 떼는 것은 늘 앱에도 알린다.
		// 모르는 창의 이벤트는 무시하므로 받은 것을 모두 넘겨도 된다.
		bool HandleEvent(const Liminal::Event& _event);

		// EndFrame 뒤에 매 프레임 부른다. 화면 배율을 Context에 알린다. 위젯이 바라는 모양으로 마우스 커서를 바꾸고, 글자를 입력받는 위젯이 있을 때만 한글 입력기를 켠다.
		// 켜 두기만 하면 한글 상태에서 누른 단축키를 입력기가 가져간다.
		// 한 창을 다른 UI와 함께 쓰면 그 UI가 글자를 입력받는지를 _appWantsText로 알린다. 그동안에도 입력기를 켜 둔다.
		void Update(bool _appWantsText = false);

		// 떠 있는 창을 앱의 창 밖으로 끌어낼 수 있게 한다. OS 창은 Update가 만들고 옮긴다.
		// 앱의 창에 딸린 창이라 언제나 그보다 앞에 있고 함께 최소화되며, 눌러도 키보드 포커스는 앱의 창에 남는다.
		// 그리는 것은 앱이 한다. Update 뒤에 GetDetachedWindows의 순서마다 스왑체인을 하나씩 두고 content를 그린다.
		// 이 객체는 그 스왑체인을 모두 지운 뒤, 앱의 창보다 먼저 지운다.
		// Liminal이 딸린 창을 Windows에서만 지원하므로 다른 OS에서는 아무 일도 하지 않고 창이 앱의 창 안에 머문다.
		void EnableDetaching();

		// 순서는 바뀌지 않고 뒤에 늘어나기만 한다. Update 뒤부터 다음 BeginFrame 전까지 유효하다.
		// OS 창은 가려진 채로 나타난다. 앱이 첫 그림을 화면에 낸 뒤 window->SetCloaked(false)를 불러야 보인다.
		// 닫힌 창은 앱의 창을 그려서 화면에 낸 뒤 SetCloaked(true)를 부르면 깜빡이지 않는다. 부르지 않아도 몇 프레임 뒤에 숨는다.
		[[nodiscard]] std::span<const LiminalDetachedWindow> GetDetachedWindows() const { return detachedWindows; }

		// 지금 마우스를 UI가 쓰고 있다. 누르고 있는 동안에는 누른 순간의 주인이 바뀌지 않는다.
		[[nodiscard]] bool OwnsMouse() const { return mouseOwned; }

	private:
		struct DetachedState
		{
			std::uint64_t id = 0;               // 마지막으로 보여 준 것
			bool          visible = false;
			bool          takesMouse = true;
			int           idleFrames = 0;       // 그릴 것이 없어진 뒤로 지난 프레임
		};

		[[nodiscard]] Liminal::Window* FindWindow(std::uint32_t _id) const;
		void UpdateDetachedWindows();
		void UpdateDesktop();
		[[nodiscard]] std::size_t CreateDetachedWindow();
		void ShowDetachedWindow(std::size_t _index, const DetachedWindow& _content);

		void ReadEvent(const Liminal::Window& _source, const Liminal::Event& _event);
		void SetMouseOwned(bool _owned);
		void UpdateCursor();
		void OnMouseMove(const Liminal::Window& _source, const Liminal::Event& _event);
		void OnButton(const Liminal::Event& _event, bool _down);
		void OnKey(const Liminal::Event& _event);
		void OnComposition(const Liminal::Event& _event);
		void UpdateTextInput(bool _appWantsText);

		Context&         context;
		Liminal::Window& window;

		bool          takesInput = false;
		bool          mouseOwned = false;
		std::uint32_t buttonsDown = 0;       // 버튼마다 비트 하나
		std::uint32_t mouseWindow = 0;       // 마우스가 들어가 있는 창. 우리 창이 아니면 0
		float         mouseX = 0.0f;         // 마지막 위치. 앱의 창 기준 픽셀
		float         mouseY = 0.0f;

		Liminal::CursorShape shownCursor = {};      // 앱의 창에 마지막으로 정한 모양
		Liminal::CursorShape appCursor = {};        // UI가 바꾸기 전에 앱이 정해 둔 모양
		bool                 cursorReplaced = false;

		int                                desktopX = 0;       // Context에 알려 준 앱 창의 자리
		int                                desktopY = 0;
		bool                               detaching = false;
		std::vector<LiminalDetachedWindow> detachedWindows;
		std::vector<DetachedState>         detachedStates;     // detachedWindows와 같은 순서
		std::vector<Liminal::Window*>      detachedOrder;      // 지금의 앞뒤 순서. 뒤에서 앞으로

		bool          composing = false;
		std::uint32_t composingId = 0;    // 조합을 시작한 위젯
		std::int32_t  caret[4] = {};      // 마지막으로 알려 준 커서의 위치. x, y, 폭, 높이
	};
}
