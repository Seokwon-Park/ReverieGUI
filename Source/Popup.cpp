#include "ReverieGUI/Popup.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "ReverieGUI/Context.h"
#include "ReverieGUI/Core.h"
#include "WidgetStyle.h"

namespace Reverie
{
	namespace
	{
		constexpr float BorderThickness = 1.0f;
		constexpr float AnchorGap = 2.0f;

		// 아래, 위 순서로 들어가는 곳을 찾는다. 둘 다 모자라면 화면 안으로 당긴다.
		Vec2 PlaceNextTo(const Rect& _anchor, Vec2 _size, Vec2 _displaySize)
		{
			const float below = _anchor.Bottom() + AnchorGap;
			const float above = _anchor.y - AnchorGap - _size.y;
			const float y = below + _size.y <= _displaySize.y || above < 0.0f ? below : above;
			return
			{
				std::max(0.0f, std::min(_anchor.x, _displaySize.x - _size.x)),
				std::max(0.0f, std::min(y, _displaySize.y - _size.y)),
			};
		}

		BoxStyle GetPopupStyle(const Theme& _theme)
		{
			return { .background = _theme.panel, .border = _theme.border, .borderThickness = BorderThickness, .rounding = _theme.rounding };
		}

		// 목록의 줄은 위젯보다 낮아서 더 많이 보인다
		Padding GetRowPadding(const Theme& _theme) { return Padding::Symmetric(_theme.paddingX, _theme.paddingY * 0.5f); }

		float GetRowHeight(const Context& _context)
		{
			const Font* font = _context.GetDefaultFont();
			return (font != nullptr ? font->GetHeight() : 0.0f) + _context.GetTheme().paddingY;
		}

		// 아래로 뾰족한 삼각형. 글꼴에 없을 수 있어서 직접 그린다
		void DrawArrow(DrawList& _draw, const Rect& _rect, Color _color)
		{
			constexpr int Rows = 5;
			const float x = _rect.x + _rect.w * 0.5f;
			const float y = std::floor(_rect.y + (_rect.h - Rows) * 0.5f);
			for (int i = 0; i < Rows; ++i)
			{
				const float half = static_cast<float>(Rows - i);
				_draw.AddRectFilled({ x - half, y + static_cast<float>(i), half * 2.0f, 1.0f }, _color);
			}
		}
	}

	// ---------------------------------------------------------------- 팝업

	PopupScope::PopupScope(Context& _context, std::string_view _name, const PopupDesc& _desc)
		: context(_context)
		, ownerWidget(_context.GetLastWidgetId())
	{
		const WidgetId id = context.GetId(_name);
		const auto popup = std::ranges::find(context.popups, id, &Context::PopupState::id);
		if (popup == context.popups.end())
			return;

		// 위나 아래 중 넓은 쪽에 들어가야 연 위젯을 가리지 않는다. 마우스 위치에 연 것은 가릴 것이 없다.
		const Rect anchor = popup->anchor;
		const Vec2 display = context.GetDisplaySize();
		const float space = anchor.IsEmpty() ? display.y : std::max(anchor.y, display.y - anchor.Bottom()) - AnchorGap;
		const float maxHeight = std::max(0.0f, std::min(_desc.maxHeight, space) - BorderThickness * 2.0f);

		context.BeginFloating(id,
		{
			.width = Size::Fit(std::min(_desc.minWidth, display.x), display.x),
			.direction = Direction::Column,
			.padding = Padding::All(BorderThickness),
			.style = GetPopupStyle(context.GetTheme()),
		}, [anchor, display](Vec2 _size) { return PlaceNextTo(anchor, _size, display); });
		body.emplace(context, "##Body", ScrollDesc{ .height = Size::Fit(0.0f, maxHeight), .padding = _desc.padding, .gap = _desc.gap, .style = { .rounding = context.GetTheme().rounding } });
	}

	PopupScope::~PopupScope()
	{
		if (!body)
			return;
		body.reset();
		context.EndFloating();
		context.lastWidgetId = ownerWidget;
	}

	// ---------------------------------------------------------------- 목록과 메뉴

	bool Selectable(Context& _context, std::string_view _label, bool _selected)
	{
		const Theme& theme = _context.GetTheme();
		const WidgetId id = _context.GetId(_label);
		const ButtonState state = _context.ButtonBehavior(id);

		const Color background = state.hovered || state.held ? theme.controlHovered : _selected ? theme.selection : Transparent;
		const BoxScope row(_context,
		{
			.width = Size::Grow(),
			.height = Size::Fixed(GetRowHeight(_context)),
			.padding = GetRowPadding(theme),
			.style = { .background = background, .rounding = std::min(theme.rounding, 4.0f), .clip = true },
		}, id);
		Text(_context, GetVisiblePart(_label));
		return state.clicked;
	}

	bool MenuItem(Context& _context, std::string_view _label, const MenuItemDesc& _desc)
	{
		constexpr float CheckSize = 8.0f;

		const Theme& theme = _context.GetTheme();
		const WidgetId id = _context.GetId(_label);
		const ButtonState state = _desc.enabled ? _context.ButtonBehavior(id) : ButtonState{};
		if (state.clicked)
			_context.CloseAllPopups();

		const BoxScope row(_context,
		{
			.width = Size::Grow(),
			.height = Size::Fixed(GetRowHeight(_context)),
			.padding = GetRowPadding(theme),
			.gap = theme.gap,
			.alignY = Align::Center,
			.style = { .background = state.hovered || state.held ? theme.controlHovered : Transparent, .rounding = std::min(theme.rounding, 4.0f) },
		}, id);
		{
			// 체크가 없어도 자리를 비워 두어야 글자가 세로로 맞는다
			const BoxScope check(_context,
			{
				.width = Size::Fixed(CheckSize),
				.height = Size::Fixed(CheckSize),
				.style = { .background = _desc.checked ? theme.accent : Transparent, .rounding = std::min(theme.rounding, 2.0f) },
			});
		}
		Text(_context, GetVisiblePart(_label), _desc.enabled ? theme.text : theme.textDim);
		if (!_desc.shortcut.empty())
		{
			{
				const BoxScope space(_context, { .width = Size::Grow(1.0f, theme.gap * 2.0f) });
			}
			Text(_context, _desc.shortcut, theme.textDim);
		}
		return state.clicked;
	}

	void Separator(Context& _context)
	{
		const BoxScope space(_context, { .width = Size::Grow(), .padding = Padding::Symmetric(0.0f, 4.0f) });
		const BoxScope line(_context, { .width = Size::Grow(), .height = Size::Fixed(1.0f), .style = { .background = _context.GetTheme().border } });
	}

	// ---------------------------------------------------------------- 콤보 박스

	bool Combo(Context& _context, std::string_view _label, int& _index, std::span<const std::string_view> _items, const ComboDesc& _desc)
	{
		return Combo(_context, _label, _index, static_cast<int>(_items.size()), [_items](int _i) { return _items[static_cast<std::size_t>(_i)]; }, _desc);
	}

	bool Combo(Context& _context, std::string_view _label, int& _index, int _count, const std::function<std::string_view(int)>& _getItem, const ComboDesc& _desc)
	{
		constexpr std::string_view PopupName = "##Popup";

		const Theme& theme = _context.GetTheme();
		const WidgetId id = _context.GetId(_label);
		const WidgetId popupId = HashId(PopupName, id);
		const ButtonState state = _context.ButtonBehavior(id);
		const std::optional<LayoutRect> last = _context.GetLayoutRect(id);
		bool changed = false;

		if (last && _context.GetActiveId() == id && _context.GetInput().IsPressed(MouseButton::Left))
		{
			_context.OpenPopup(popupId, last->rect);

			// 고른 것이 목록의 가운데쯤 보이게 연다. 끝을 넘으면 레이아웃이 자른다
			const float middle = (static_cast<float>(_index) + 0.5f) * GetRowHeight(_context) - _desc.maxHeight * 0.5f;
			_context.SetScroll(HashId("##Body", popupId), std::max(0.0f, middle));
		}

		// 고른 것이 바로 이번 프레임에 칸에 보이도록 목록을 먼저 처리한다
		_context.PushId(_label);
		if (const PopupScope popup(_context, PopupName, { .minWidth = last ? last->rect.w : 0.0f, .maxHeight = _desc.maxHeight }); popup)
		{
			for (int i = 0; i < _count; ++i)
			{
				_context.PushId(static_cast<std::uint64_t>(i));
				if (Selectable(_context, _getItem(i), i == _index))
				{
					changed = i != _index;
					_index = i;
					_context.ClosePopup(popupId);
				}
				_context.PopId();
			}
		}
		_context.PopId();

		const bool open = _context.IsPopupOpen(popupId);
		const BoxScope row(_context, { .width = _desc.width, .gap = theme.gap, .alignY = Align::Center });
		AddFieldLabel(_context, _label);
		const BoxScope field(_context,
		{
			.width = Size::Grow(),
			.height = Size::Fixed(GetControlHeight(_context)),
			.padding = Padding::Symmetric(theme.paddingX, theme.paddingY),
			.gap = theme.gap,
			.style = { .background = GetFieldColor(theme, state), .border = open ? theme.accent : theme.border, .rounding = theme.rounding },
		}, id);
		{
			const BoxScope content(_context, { .width = Size::Grow(), .height = Size::Grow(), .style = { .clip = true } });
			if (_index >= 0 && _index < _count)
				Text(_context, _getItem(_index));
			else
				Text(_context, _desc.hint, theme.textDim);
		}
		const BoxScope arrow(_context, { .width = Size::Fixed(10.0f), .height = Size::Grow() });
		_context.SetBoxDrawing([color = theme.textDim](DrawList& _draw, const Rect& _rect) { DrawArrow(_draw, _rect, color); });
		return changed;
	}

	// ---------------------------------------------------------------- 툴팁

	void Tooltip(Context& _context, std::string_view _text)
	{
		constexpr float Delay = 0.5f;           // 초
		constexpr float MaxWidth = 360.0f;
		constexpr float CursorHeight = 20.0f;

		const WidgetId widget = _context.GetLastWidgetId();
		if (widget == InvalidWidgetId || _context.hotId != widget || _context.hotTime < Delay || _context.tooltipShown)
			return;

		const Vec2 mouse = _context.GetInput().mousePosition;
		const Vec2 display = _context.GetDisplaySize();
		const Theme& theme = _context.GetTheme();
		_context.tooltipShown = true;
		_context.BeginFloating(Context::TooltipId,
		{
			.width = Size::Fit(0.0f, std::min(MaxWidth, display.x)),
			.padding = Padding::Symmetric(theme.paddingX, theme.paddingY),
			.style = GetPopupStyle(theme),
		}, [mouse, display](Vec2 _size) { return PlaceNextTo({ mouse.x, mouse.y, 0.0f, CursorHeight }, _size, display); });
		TextWrapped(_context, _text);
		_context.EndFloating();
	}
}
