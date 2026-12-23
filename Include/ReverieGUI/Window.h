#pragma once
#include <optional>
#include <string_view>

#include "ReverieGUI/Layout.h"
#include "ReverieGUI/Types.h"
#include "ReverieGUI/WidgetId.h"
#include "ReverieGUI/Widgets.h"

namespace Reverie
{
	struct WindowDesc
	{
		Rect    rect = { 60, 60, 320, 240 };    // 처음 열 때의 위치와 크기. 그 뒤로는 사용자가 정한다
		Vec2    minSize = { 160, 100 };
		Padding padding = Padding::All(8);
		float   gap = 4.0f;                     // 위젯 사이 간격
		bool*   open = nullptr;                 // 주면 닫기 버튼이 생기고, 누르면 false가 된다
		bool    resizable = true;
	};

	// 화면 안에 떠 있는 창. 제목 줄을 끌면 움직이고 테두리나 모서리를 끌면 크기가 바뀐다.
	// 누른 창이 맨 앞으로 온다. 만든 뒤부터 범위가 끝날 때까지의 위젯이 창 안에 세로로 놓이고, 넘치면 스크롤된다.
	//
	//   if (showStats)
	//   {
	//       WindowScope window(context, "Stats", { .rect = { 20, 20, 300, 200 }, .open = &showStats });
	//       Text(context, "...");
	//   }
	//
	// DockSpace가 있으면 창을 끌어서 붙이고 뗄 수 있다. 붙은 창의 크기는 칸 사이를 끌어서 바꾼다.
	// 옮기는 중에 Esc를 누르면 옮기기 전으로 돌아간다.
	//
	// Context::SetDesktop을 부르는 앱에서는 앱의 창 밖으로도 끌어낼 수 있다. 그러면 별도의 OS 창이 된다.
	//
	// 다른 창과 탭으로 겹쳐서 뒤에 있는 창도 내용은 실행된다. 값비싼 내용은 앞에 있을 때만 만들면 된다.
	//
	//   if (const WindowScope window(context, "통계"); window)
	//       DrawExpensiveGraph();
	//
	// 자기만의 레이아웃을 쓰므로 BeginLayout과 EndLayout 사이나 다른 창 안에서는 만들 수 없다.
	// 창끼리는 같은 라벨을 써도 된다. 제목이 바뀌는 창은 "이름###Id"로 써야 같은 창으로 남는다.
	class WindowScope
	{
	public:
		WindowScope(Context& _context, std::string_view _title, const WindowDesc& _desc = {});
		~WindowScope();
		WindowScope(const WindowScope&) = delete;
		WindowScope& operator=(const WindowScope&) = delete;

		[[nodiscard]] explicit operator bool() const { return !behindTab; }    // 다른 탭에 가려졌으면 false

	private:
		void AddTitleBar(std::string_view _title, float _height, bool* _open);
		void AddTabBar(float _height, bool* _open);
		void AddCloseButton(float _height, bool& _open);
		void HandleResize();

		Context&                   context;
		WidgetId                   id;
		WidgetId                   titleId;
		WidgetId                   resizeId;
		bool                       resizable;
		bool                       behindTab = false;
		Rect                       rect;    // 이번 프레임에 보이는 위치
		std::optional<ScrollScope> body;
	};
}
