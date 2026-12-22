#include "ReverieGUI/Widgets.h"

#include <algorithm>

#include "ReverieGUI/Context.h"

namespace Reverie
{
	namespace
	{
		// 스타일 시스템이 생기기 전까지 쓰는 고정 값
		constexpr Color ButtonNormal = Color::FromBytes(70, 76, 96);
		constexpr Color ButtonHovered = Color::FromBytes(92, 100, 128);
		constexpr Color ButtonHeld = Color::FromBytes(112, 130, 240);
		constexpr Color ButtonText = Color::FromBytes(235, 238, 245);
		constexpr float ButtonRounding = 6.0f;
		constexpr float ButtonPadding = 8.0f;

		void DrawLabel(DrawList& _draw, Font& _font, std::string_view _text, const Rect& _rect)
		{
			if (_text.empty())
				return;

			// 클립을 걸면 드로우 콜이 나뉘므로 글자가 넘칠 때만 건다
			const Vec2 size = _font.MeasureText(_text);
			const Rect inner = { _rect.x + ButtonPadding, _rect.y, std::max(0.0f, _rect.w - ButtonPadding * 2.0f), _rect.h };
			const bool overflows = size.x > inner.w || size.y > inner.h;
			const float x = inner.x + std::max(0.0f, (inner.w - size.x) * 0.5f);
			const float y = inner.y + (inner.h - size.y) * 0.5f;

			if (overflows)
				_draw.PushClipRect(inner);
			_draw.AddText(_font, { x, y }, ButtonText, _text);
			if (overflows)
				_draw.PopClipRect();
		}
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
		if (Font* font = _context.GetDefaultFont())
			DrawLabel(_context.GetDrawList(), *font, GetVisiblePart(_label), _rect);
		return state.clicked;
	}
}
