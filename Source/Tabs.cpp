#include "ReverieGUI/Tabs.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "ReverieGUI/Context.h"
#include "WidgetStyle.h"

namespace Reverie
{
	bool Tabs(Context& _context, std::string_view _label, int& _index, std::span<const std::string_view> _names, const TabsDesc& _desc)
	{
		constexpr float MarkHeight = 2.0f;

		const Theme& theme = _context.GetTheme();
		const int count = static_cast<int>(_names.size());
		const int before = _index;
		int highlighted = -1;
		_context.PushId(_label);

		// 뒤의 탭을 눌렀을 때 앞의 탭이 아직 고른 모양으로 그려지지 않도록 입력을 먼저 처리한다
		for (int i = 0; i < count; ++i)
		{
			const WidgetId id = _context.GetId(static_cast<std::uint64_t>(i));
			const ButtonState state = _context.ButtonBehavior(id);
			if (state.hovered || state.held)
				highlighted = i;
			if (_context.GetActiveId() == id && _context.GetInput().IsPressed(MouseButton::Left))
				_index = i;
		}

		{
			const BoxScope bar(_context, { .width = _desc.width, .direction = Direction::Column });
			{
				const BoxScope row(_context, { .width = Size::Grow(), .gap = 2.0f });
				for (int i = 0; i < count; ++i)
				{
					const std::string_view name = GetVisiblePart(_names[static_cast<std::size_t>(i)]);
					Font* font = _context.GetDefaultFont();
					const float width = std::ceil(font != nullptr ? font->MeasureText(name).x : 0.0f) + theme.paddingX * 2.0f;
					const bool selected = i == _index;

					// 제목의 폭까지만 커지고, 모자라면 함께 줄어든다
					const BoxScope tab(_context,
					{
						.width = Size::Grow(1.0f, 0.0f, width),
						.height = Size::Fixed(GetControlHeight(_context)),
						.padding = Padding::Symmetric(theme.paddingX, 0.0f),
						.alignY = Align::Center,
						.style = { .background = i == highlighted && !selected ? theme.controlHovered : Transparent, .rounding = std::min(theme.rounding, 4.0f), .clip = true },
					}, _context.GetId(static_cast<std::uint64_t>(i)));
					if (selected)
						_context.SetBoxDrawing([color = theme.accent](DrawList& _draw, const Rect& _rect) { _draw.AddRectFilled({ _rect.x, _rect.Bottom() - MarkHeight, _rect.w, MarkHeight }, color); });
					Text(_context, name, selected || i == highlighted ? theme.text : theme.textDim);
				}
			}
			const BoxScope line(_context, { .width = Size::Grow(), .height = Size::Fixed(1.0f), .style = { .background = theme.border } });
		}
		_context.PopId();
		return _index != before;
	}
}
