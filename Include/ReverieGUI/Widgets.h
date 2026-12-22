#pragma once
#include <string_view>

#include "ReverieGUI/Types.h"

namespace Reverie
{
	class Context;

	// 이번 프레임에 클릭됐으면 true. 버튼 안에서 누르고 안에서 떼야 클릭이다.
	// 텍스트 렌더링이 생기기 전까지 _label은 화면에 나오지 않고 ID로만 쓰인다.
	[[nodiscard]] bool Button(Context& _context, std::string_view _label, const Rect& _rect);
}
