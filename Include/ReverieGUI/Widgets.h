#pragma once
#include <string_view>

#include "ReverieGUI/Types.h"

namespace Reverie
{
	class Context;

	// 이번 프레임에 클릭됐으면 true. 버튼 안에서 누르고 안에서 떼야 클릭이다.
	// _label은 기본 글꼴로 가운데에 나온다. 버튼보다 길면 앞부분부터 보이고 나머지는 잘린다.
	[[nodiscard]] bool Button(Context& _context, std::string_view _label, const Rect& _rect);
}
