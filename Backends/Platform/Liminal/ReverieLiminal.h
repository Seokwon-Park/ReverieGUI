#pragma once
#include <cstdint>

namespace Liminal
{
	class Window;
	struct Event;
}

namespace Reverie
{
	class Context;
	enum class MouseCursor : std::uint8_t;

	// Liminal 창의 이벤트를 Context의 입력으로 바꾸고 클립보드와 한글 입력기를 연결한다.
	// 창은 만들지 않고 앱의 것을 쓴다. 조합 중인 글자를 InputText가 직접 그리므로 WindowDesc::systemImeUI를 false로 만든다.
	//
	//   Liminal::PollEvents();
	//   Liminal::Event event;
	//   while (Liminal::NextEvent(event))
	//   {
	//       platform.HandleEvent(event);
	//       ... 앱의 처리
	//   }
	//
	//   const Liminal::Extent size = window->GetFramebufferSize();    // Context의 좌표는 픽셀이다
	//   context.BeginFrame(deltaTime, { static_cast<float>(size.width), static_cast<float>(size.height) });
	//   ...
	//   context.EndFrame();
	//   platform.Update();
	class LiminalPlatform
	{
	public:
		// _context와 _window가 이 객체보다 오래 살아야 한다
		LiminalPlatform(Context& _context, Liminal::Window& _window);
		~LiminalPlatform();

		LiminalPlatform(const LiminalPlatform&) = delete;
		LiminalPlatform& operator=(const LiminalPlatform&) = delete;

		// 이벤트를 읽기만 하고 가로채지 않는다. 다른 창의 이벤트는 무시하므로 받은 것을 모두 넘겨도 된다.
		void HandleEvent(const Liminal::Event& _event);

		// EndFrame 뒤에 매 프레임 부른다. 위젯이 바라는 모양으로 마우스 커서를 바꾸고, 글자를 입력받는 위젯이 있을 때만 한글 입력기를 켠다.
		// 켜 두기만 하면 한글 상태에서 누른 단축키를 입력기가 가져간다.
		void Update();

	private:
		void OnButton(const Liminal::Event& _event, bool _down);
		void OnKey(const Liminal::Event& _event);
		void OnComposition(const Liminal::Event& _event);
		void UpdateTextInput();

		Context&         context;
		Liminal::Window& window;

		std::uint32_t buttonsDown = 0;    // 버튼마다 비트 하나
		bool          mouseInside = true;
		MouseCursor   shownCursor = {};

		bool          composing = false;
		std::uint32_t composingId = 0;    // 조합을 시작한 위젯
		std::int32_t  caret[4] = {};      // 마지막으로 알려 준 커서의 위치. x, y, 폭, 높이
	};
}
