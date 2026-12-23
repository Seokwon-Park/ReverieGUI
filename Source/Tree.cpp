#include "ReverieGUI/Tree.h"

#include <algorithm>
#include <optional>

#include "ReverieGUI/Context.h"
#include "WidgetStyle.h"

namespace Reverie
{
	namespace
	{
		constexpr float ArrowWidth = 16.0f;    // 한 단계를 들여 쓰는 폭이기도 해서 자식의 화살표가 부모의 글자 아래에 온다

		void AddArrow(Context& _context, bool _open, Color _color)
		{
			const BoxScope arrow(_context, { .width = Size::Fixed(ArrowWidth), .height = Size::Grow() });
			_context.SetBoxDrawing([_open, _color](DrawList& _draw, const Rect& _rect) { DrawArrow(_draw, _rect, _open ? Direction::Column : Direction::Row, _color); });
		}
	}

	// ---------------------------------------------------------------- 트리

	TreeScope::TreeScope(Context& _context, std::string_view _label, const TreeDesc& _desc)
		: context(_context)
		, id(_context.GetId(_label))
	{
		const Theme& theme = context.GetTheme();
		const InputState& input = context.GetInput();
		const ButtonState state = context.ButtonBehavior(id);
		const float left = theme.paddingX * 0.5f + ArrowWidth * static_cast<float>(context.treeDepth);
		open = !_desc.leaf && context.IsExpanded(id, _desc.defaultOpen);

		// 화살표도 같은 줄이라서 따로 위젯을 만들지 않고 누른 곳으로 가른다
		const std::optional<LayoutRect> last = context.GetLayoutRect(id);
		const bool onArrow = !_desc.leaf && last && Rect{ last->rect.x + left, last->rect.y, ArrowWidth, last->rect.h }.Contains(input.mousePosition);
		if (onArrow && context.GetActiveId() == id && input.IsPressed(MouseButton::Left))
		{
			open = !open;
			context.SetExpanded(id, open);
			context.GetActiveValue() = 1.0;    // 떼도 고른 것으로 치지 않는다
		}
		clicked = state.clicked && context.GetActiveValue() == 0.0;
		doubleClicked = clicked && input.mouseClickCount == 2;

		{
			const Padding padding = GetRowPadding(theme);
			const Color background = _desc.selected ? theme.selection : state.hovered || state.held ? theme.rowHovered : Transparent;
			const BoxScope row(context,
			{
				.width = Size::Grow(),
				.height = Size::Fixed(GetRowHeight(context)),
				.padding = { left, 0.0f, padding.right, 0.0f },
				.alignY = Align::Center,
				.style = { .background = background, .rounding = std::min(theme.rounding, 4.0f), .clip = true },
			}, id);
			if (_desc.leaf)
			{
				const BoxScope space(context, { .width = Size::Fixed(ArrowWidth) });
			}
			else
			{
				AddArrow(context, open, state.hovered && onArrow ? theme.text : theme.textDim);
			}
			Text(context, GetVisiblePart(_label));
		}

		context.PushId(_label);
		++context.treeDepth;
	}

	TreeScope::~TreeScope()
	{
		--context.treeDepth;
		context.PopId();
	}

	// ---------------------------------------------------------------- 접는 구역

	SectionScope::SectionScope(Context& _context, std::string_view _label, const SectionDesc& _desc)
		: context(_context)
		, id(_context.GetId(_label))
	{
		const Theme& theme = context.GetTheme();
		const ButtonState state = context.ButtonBehavior(id);
		open = context.IsExpanded(id, _desc.defaultOpen);
		if (state.clicked)
		{
			open = !open;
			context.SetExpanded(id, open);
		}

		// 제목과 내용을 한 상자에 넣어서 바깥의 간격이 둘 사이에 끼지 않게 한다
		context.OpenBox({ .width = Size::Grow(), .direction = Direction::Column });
		{
			const BoxScope header(context,
			{
				.width = Size::Grow(),
				.height = Size::Fixed(GetControlHeight(context)),
				.padding = Padding::Symmetric(theme.paddingX * 0.5f, 0.0f),
				.gap = theme.gap * 0.5f,
				.alignY = Align::Center,
				.style = { .background = state.hovered || state.held ? theme.rowHovered : theme.header, .clip = true },
			}, id);
			AddArrow(context, open, theme.text);
			Text(context, GetVisiblePart(_label));
		}

		context.PushId(_label);
		if (open)
			context.OpenBox({ .width = Size::Grow(), .direction = Direction::Column, .padding = _desc.padding, .gap = _desc.gap });
	}

	SectionScope::~SectionScope()
	{
		if (open)
			context.CloseBox();
		context.PopId();
		context.CloseBox();
	}
}
