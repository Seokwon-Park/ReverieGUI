#include "ReverieGUI/Tabs.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "ReverieGUI/Context.h"
#include "WidgetStyle.h"

namespace Reverie
{
	bool Tabs(Context& _context, std::string_view _label, int& _index, std::span<const std::string_view> _names, const TabsDesc& _desc)
	{
		const Theme& theme = _context.GetTheme();
		const float tabPadding = _context.GetPixelGrid().SnapLength(theme.paddingX * 2.0f);
		const int count = static_cast<int>(_names.size());
		const int before = _index;
		int highlighted = -1;
		_context.PushId(_label);

		// 뒤의 탭을 눌렀을 때 앞의 탭이 아직 고른 모양으로 그려지지 않도록 입력을 먼저 처리한다
		for (int i = 0; i < count; ++i)
		{
			const WidgetId id = _context.GetId(static_cast<std::uint64_t>(i));
			const ButtonState state = i == before ? _context.ControlBehavior(id) : _context.ButtonBehavior(id);    // Tab은 고른 탭에만 멈춘다
			if (state.hovered || state.held)
				highlighted = i;
			if (_context.GetActiveId() == id && _context.GetInput().IsPressed(MouseButton::Left))
				_index = i;
			for (const auto& [key, next] : { std::pair{ Key::Left, i - 1 }, std::pair{ Key::Right, i + 1 } })
			{
				if (i != before || next < 0 || next >= count || !_context.TakeKey(id, key))
					continue;
				_index = next;
				_context.MoveFocus({ _context.GetId(static_cast<std::uint64_t>(next)) });
			}
		}

		{
			// 어두운 띠 위에서 고른 탭만 본문과 같은 색이라 아래의 내용과 이어져 보인다
			const BoxScope row(_context, { .width = _desc.width, .style = { .background = theme.titleBar } });
			for (int i = 0; i < count; ++i)
			{
				const std::string_view name = GetVisiblePart(_names[static_cast<std::size_t>(i)]);
				Font* font = _context.GetDefaultFont();
				const float width = (font != nullptr ? font->MeasureText(name).x : 0.0f) + tabPadding * 2.0f;
				const bool selected = i == _index;

				// 제목의 폭까지만 커지고, 모자라면 함께 줄어든다
				const BoxScope tab(_context,
				{
					.width = Size::Grow(1.0f, 0.0f, width),
					.height = Size::Fixed(GetControlHeight(_context)),
					.padding = Padding::Symmetric(tabPadding, 0.0f),
					.alignY = Align::Center,
					.style = { .background = selected ? theme.panel : Transparent, .clip = true },
				}, _context.GetId(static_cast<std::uint64_t>(i)));
				Text(_context, name, selected || i == highlighted ? theme.text : theme.textDim);
			}
		}
		_context.PopId();
		return _index != before;
	}
}
