#include "ReverieGUI/Widgets.h"

#include "ReverieGUI/Context.h"

namespace Reverie
{
	namespace
	{
		// 스타일 시스템이 생기기 전까지 쓰는 고정 값
		constexpr Color ButtonNormal = Color::FromBytes(70, 76, 96);
		constexpr Color ButtonHovered = Color::FromBytes(92, 100, 128);
		constexpr Color ButtonHeld = Color::FromBytes(112, 130, 240);
		constexpr float ButtonRounding = 6.0f;
	}

	bool Button(Context& _context, std::string_view _label, const Rect& _rect)
	{
		const ButtonState state = _context.ButtonBehavior(_context.GetId(_label), _rect);

		// 누른 채 밖으로 나가면 떼도 클릭이 아니므로 눌린 색을 풀어 알려 준다
		Color color = ButtonNormal;
		if (state.held && state.hovered)
			color = ButtonHeld;
		else if (state.held || state.hovered)
			color = ButtonHovered;

		_context.GetDrawList().AddRectFilled(_rect, color, ButtonRounding);
		return state.clicked;
	}
}
