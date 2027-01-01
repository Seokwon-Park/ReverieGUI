#pragma once
#include <string_view>

#include "ReverieGUI/Types.h"

namespace Reverie
{
	class Context;

	struct DebugWindowDesc
	{
		std::string_view title = "GUI Debug";
		Rect             rect = { 80, 80, 420, 560 };    // 처음 열 때의 위치와 크기
		bool*            open = nullptr;                 // 주면 닫기 버튼이 생기고, 누르면 false가 된다
	};

	// UI가 어떻게 만들어졌는지 보여 주는 창. 모든 상자를 트리로 늘어놓고, 고른 것의 이름, ID, 위치, 크기, 레이아웃 규칙을 적는다.
	// 트리의 줄에 마우스를 올리면 그 상자가 화면에서 테두리로 보인다.
	//
	// "Pick"을 누르거나 Ctrl+Shift+C를 누르면 화면에서 바로 고른다. 그동안 다른 위젯은 마우스에 반응하지 않고, 떠 있던 메뉴도 닫히지 않는다.
	// 그래서 메뉴와 팝업의 안은 메뉴를 먼저 열고 Ctrl+Shift+C로 고른다. Esc나 빈 곳을 누르면 그만둔다.
	//
	// 부르는 동안에만 정보를 모으므로 부르지 않으면 느려지지 않는다. 보이는 것은 지난 프레임의 것이고, 이 창 자신은 나오지 않는다.
	// WindowScope와 같은 자리에서 부른다.
	//   if (showDebug)
	//       DebugWindow(context, { .open = &showDebug });
	void DebugWindow(Context& _context, const DebugWindowDesc& _desc = {});
}
