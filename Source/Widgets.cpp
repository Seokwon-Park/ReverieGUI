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
		constexpr float ButtonRounding = 6.0f;
		constexpr float ButtonPadding = 8.0f;
		constexpr float ButtonPaddingY = 6.0f;

		// 누른 채 밖으로 나가면 떼도 클릭이 아니므로 눌린 색을 풀어 알려 준다
		Color GetButtonColor(const ButtonState& _state)
		{
			if (_state.held && _state.hovered)
				return ButtonHeld;
			return _state.held || _state.hovered ? ButtonHovered : ButtonNormal;
		}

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
			_draw.AddText(_font, { x, y }, DefaultTextColor, _text);
			if (overflows)
				_draw.PopClipRect();
		}
	}

	// ---------------------------------------------------------------- 레이아웃 안에서 쓰는 것

	BoxScope::BoxScope(Context& _context, const BoxDesc& _desc, WidgetId _id)
		: context(_context)
	{
		context.OpenBox(_desc, _id);
	}

	BoxScope::~BoxScope()
	{
		context.CloseBox();
	}

	void Text(Context& _context, std::string_view _text, Color _color)
	{
		_context.AddTextBox(_text, _color);
	}

	void TextWrapped(Context& _context, std::string_view _text, Color _color)
	{
		_context.AddTextBox(_text, _color, true);
	}

	void Spacer(Context& _context, float _weight)
	{
		// 부모가 Row든 Column이든 늘어나도록 두 축 모두 Grow다
		_context.OpenBox({ .width = Size::Grow(_weight), .height = Size::Grow(_weight) });
		_context.CloseBox();
	}

	bool Button(Context& _context, std::string_view _label, Size _width)
	{
		const WidgetId id = _context.GetId(_label);
		const ButtonState state = _context.ButtonBehavior(id);

		BoxDesc desc;
		desc.width = _width;
		desc.padding = Padding::Symmetric(ButtonPadding, ButtonPaddingY);
		desc.alignX = Align::Center;
		desc.alignY = Align::Center;
		desc.style.background = GetButtonColor(state);
		desc.style.rounding = ButtonRounding;
		desc.style.clip = true;

		const BoxScope box(_context, desc, id);
		_context.AddTextBox(GetVisiblePart(_label), DefaultTextColor);
		return state.clicked;
	}

	// ---------------------------------------------------------------- 위치를 직접 정하는 것

	bool Button(Context& _context, std::string_view _label, const Rect& _rect)
	{
		const ButtonState state = _context.ButtonBehavior(_context.GetId(_label), _rect);

		_context.GetDrawList().AddRectFilled(_rect, GetButtonColor(state), ButtonRounding);
		if (Font* font = _context.GetDefaultFont())
			DrawLabel(_context.GetDrawList(), *font, GetVisiblePart(_label), _rect);
		return state.clicked;
	}
}
