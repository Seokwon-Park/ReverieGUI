#pragma once
#include <span>
#include <string_view>

#include "ReverieGUI/Layout.h"

namespace Reverie
{
	class Context;

	struct ColorEditDesc
	{
		Size width = Size::Grow();
		bool mixed = false;    // 이 칸이 대신하는 색들이 서로 다르다. 숫자와 색 대신 —를 보인다
	};

	// [라벨 | R G B | 색]으로 그린다. 숫자는 DragFloat처럼 끌거나 직접 치고, 색을 누르면 고르는 상자가 열린다.
	// 상자의 네모에서 채도와 밝기를, 옆의 띠에서 색상을 고른다. 이번 프레임에 값을 바꿨으면 true.
	// 값은 0~1이다. 건드리지 않은 값은 범위를 벗어나 있어도 그대로 둔다.
	//   float color[3] = { 1.0f, 0.5f, 0.0f };
	//   ColorEdit(context, "색", color);
	bool ColorEdit(Context& _context, std::string_view _label, std::span<float, 3> _rgb, const ColorEditDesc& _desc = {});
}
