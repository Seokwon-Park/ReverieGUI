#include "ReverieGUI/Popup.h"

#include <algorithm>
#include <cstdint>

#include "ReverieGUI/Context.h"
#include "ReverieGUI/Core.h"
#include "WidgetStyle.h"

namespace Reverie
{
	namespace
	{
		constexpr float AnchorGap = 2.0f;

		// 아래, 위 순서로 들어가는 곳을 찾는다. 둘 다 모자라면 _area 안으로 당긴다.
		Vec2 PlaceNextTo(const Rect& _anchor, Vec2 _size, const Rect& _area)
		{
			const float below = _anchor.Bottom() + AnchorGap;
			const float above = _anchor.y - AnchorGap - _size.y;
			const float y = below + _size.y <= _area.Bottom() || above < _area.y ? below : above;
			return
			{
				std::max(_area.x, std::min(_anchor.x, _area.Right() - _size.x)),
				std::max(_area.y, std::min(y, _area.Bottom() - _size.y)),
			};
		}

		// 오른쪽, 왼쪽 순서로 들어가는 곳을 찾는다. _overlap만큼 겹쳐서 테두리가 두 겹으로 보이지 않게 한다.
		// _rise만큼 올려서 첫 줄이 연 줄과 나란하게 한다.
		Vec2 PlaceBeside(const Rect& _anchor, Vec2 _size, const Rect& _area, float _overlap, float _rise)
		{
			const float right = _anchor.Right() - _overlap;
			const float left = _anchor.x + _overlap - _size.x;
			const float x = right + _size.x <= _area.Right() || left < _area.x ? right : left;
			return
			{
				std::max(_area.x, std::min(x, _area.Right() - _size.x)),
				std::max(_area.y, std::min(_anchor.y - _rise, _area.Bottom() - _size.y)),
			};
		}

		// 메뉴의 한 줄. 오른쪽 끝에는 단축키나 하위 메뉴의 화살표가 온다.
		void AddMenuRow(Context& _context, WidgetId _id, std::string_view _label, const MenuItemDesc& _desc, bool _highlighted, bool _arrow)
		{
			constexpr float CheckSize = 9.0f;

			const Theme& theme = _context.GetTheme();
			const BoxScope row(_context,
			{
				.width = Size::Grow(),
				.height = Size::Fixed(GetRowHeight(_context)),
				.padding = GetRowPadding(theme),
				.gap = theme.gap,
				.alignY = Align::Center,
				.style = { .background = _highlighted ? theme.rowHovered : Transparent, .rounding = theme.rowRounding },
			}, _id);
			{
				// 체크가 없어도 자리를 비워 두어야 글자가 세로로 맞는다
				const BoxScope check(_context,
				{
					.width = Size::Fixed(CheckSize),
					.height = Size::Fixed(CheckSize),
				});
				if (_desc.checked)
					_context.SetBoxDrawing([color = theme.text](DrawList& _draw, const Rect& _rect) { DrawCheck(_draw, _rect, color); });
			}
			Text(_context, GetVisiblePart(_label), _desc.enabled ? theme.text : theme.textDim);
			if (_desc.shortcut.IsEmpty() && !_arrow)
				return;

			{
				const BoxScope space(_context, { .width = Size::Grow(1.0f, theme.gap * 2.0f) });
			}
			if (!_desc.shortcut.IsEmpty())
				Text(_context, ToText(_desc.shortcut), theme.textDim);
			if (_arrow)
			{
				const BoxScope arrow(_context, { .width = Size::Fixed(4.0f), .height = Size::Grow() });
				_context.SetBoxDrawing([color = _desc.enabled ? theme.text : theme.textDim](DrawList& _draw, const Rect& _rect) { DrawArrow(_draw, _rect, Direction::Row, color); });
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
		if (popup == context.popups.end() || context.IsDisabled())
			return;    // 열려 있는 동안 누를 수 없게 됐으면 불리지 않은 팝업이 되어 닫힌다

		// 위나 아래 중 넓은 쪽에 들어가야 연 위젯을 가리지 않는다. 마우스 위치에 연 것은 가릴 것이 없다.
		// 하위 메뉴는 옆에 뜨므로 화면 높이를 다 써도 된다.
		const Rect anchor = popup->anchor;
		const bool submenu = popup->submenu;
		const Rect area = context.GetFloatingArea({ anchor.x, anchor.y });
		const float border = context.GetTheme().borderThickness;
		const float space = submenu || anchor.IsEmpty() ? area.h : std::max(anchor.y - area.y, area.Bottom() - anchor.Bottom()) - AnchorGap;
		const float maxHeight = std::max(0.0f, std::min(_desc.maxHeight, space) - border * 2.0f);

		context.BeginFloating(id,
		{
			.width = Size::Fit(std::min(_desc.minWidth, area.w), area.w),
			.direction = Direction::Column,
			.padding = Padding::All(border),
			.style = GetPopupStyle(context.GetTheme()),
		}, [=, rise = border + _desc.padding.top](Vec2 _size)
		{
			return submenu ? PlaceBeside(anchor, _size, area, border, rise) : PlaceNextTo(anchor, _size, area);
		});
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
		const ButtonState state = _context.ControlBehavior(id, { .row = true, .selected = _selected });

		const bool isLit = state.hovered || state.held || state.focused;
		const Color background = _selected ? (isLit ? Mix(theme.selection, theme.text, 0.15f) : theme.selection) : isLit ? theme.rowHovered : Transparent;    // 마우스가 위에 있어도 고른 줄인지 보인다
		const BoxScope row(_context,
		{
			.width = Size::Grow(),
			.height = Size::Fixed(GetRowHeight(_context)),
			.padding = GetRowPadding(theme),
			.style = { .background = background, .rounding = theme.rowRounding, .clip = true },
		}, id);
		Text(_context, GetVisiblePart(_label));
		return state.clicked;
	}

	bool MenuItem(Context& _context, std::string_view _label, const MenuItemDesc& _desc)
	{
		const WidgetId id = _context.GetId(_label);
		const ButtonState state = _desc.enabled ? _context.ControlBehavior(id, { .row = true }) : ButtonState{};
		if (state.hovered && _context.hoveredTime >= _context.GetTheme().submenuDelay)
			_context.CloseSubmenu();
		if (state.clicked)
			_context.CloseAllPopups();

		AddMenuRow(_context, id, _label, _desc, state.hovered || state.held || state.focused, false);
		return state.clicked;
	}

	void Separator(Context& _context)
	{
		const BoxScope space(_context, { .width = Size::Grow(), .padding = Padding::Symmetric(0.0f, 4.0f) });
		const BoxScope line(_context, { .width = Size::Grow(), .height = Size::Fixed(1.0f), .style = { .background = _context.GetTheme().border } });
	}

	// ---------------------------------------------------------------- 메뉴 바와 하위 메뉴

	MenuBarScope::MenuBarScope(Context& _context, std::string_view _name)
		: context(_context)
	{
		RV_ASSERT(context.currentMenuBar == InvalidWidgetId && "MenuBarScope는 겹쳐 쓸 수 없다");
		const Theme& theme = context.GetTheme();
		const WidgetId id = context.GetId(_name);
		context.currentMenuBar = id;
		context.OpenBox({ .width = Size::Grow(), .alignY = Align::Center, .style = { .background = theme.titleBar } }, id);
		context.PushId(_name);
	}

	MenuBarScope::~MenuBarScope()
	{
		context.PopId();
		context.CloseBox();
		context.currentMenuBar = InvalidWidgetId;
	}

	MenuScope::MenuScope(Context& _context, std::string_view _label, const MenuDesc& _desc)
		: context(_context)
		, id(_context.GetId(_label))
		, popupId(HashId("##Popup", id))
	{
		const bool inPopup = context.IsMenuWindow(context.currentWindow);
		RV_ASSERT((inPopup || context.currentMenuBar != InvalidWidgetId) && "MenuScope는 MenuBarScope나 팝업 안에서 부른다");
		if (inPopup)
			AddRow(_label, _desc.enabled);
		else
			AddTitle(_label, _desc.enabled);

		context.PushId(_label);
		popup.emplace(context, "##Popup", PopupDesc{ .minWidth = _desc.minWidth });
	}

	MenuScope::~MenuScope()
	{
		popup.reset();
		context.PopId();
	}

	void MenuScope::AddTitle(std::string_view _label, bool _enabled)
	{
		const InputState& input = context.GetInput();
		const ButtonState state = _enabled ? context.ControlBehavior(id, { .row = true }) : ButtonState{};
		const std::optional<LayoutRect> last = context.GetLayoutRect(id);

		// 열려 있는 메뉴가 밖의 입력을 막으므로 ButtonBehavior는 다른 제목에 올라온 마우스를 모른다
		const bool barOpen = context.GetOpenMenuBar() == context.currentMenuBar;
		const bool mouseOver = _enabled && !context.IsDisabled() && last && input.mouseInside && context.mouseTarget.blocked && !context.mouseIgnored && !context.IsPicking()
			&& context.FindWindowAt(input.mousePosition, context.frameCount - 1) == context.currentWindow && last->visible.Contains(input.mousePosition);
		const bool pressed = context.GetActiveId() == id && input.IsPressed(MouseButton::Left);
		if (last && (pressed || (barOpen && mouseOver) || state.activated || context.TakeKey(id, Key::Down)))
			Open(last->rect, false);

		const Theme& theme = context.GetTheme();
		const bool highlighted = state.hovered || state.focused || context.IsPopupOpen(popupId);
		const BoxScope title(context,
		{
			.height = Size::Fixed(GetControlHeight(context)),
			.padding = Padding::Symmetric(theme.paddingX + 2.0f, 0.0f),
			.alignY = Align::Center,
			.style = { .background = highlighted ? theme.rowHovered : Transparent },
		}, id);
		Text(context, GetVisiblePart(_label), _enabled ? theme.text : theme.textDim);
	}

	void MenuScope::AddRow(std::string_view _label, bool _enabled)
	{
		const ButtonState state = _enabled ? context.ControlBehavior(id, { .row = true }) : ButtonState{};
		const bool pressed = context.GetActiveId() == id && context.GetInput().IsPressed(MouseButton::Left);
		const bool rested = state.hovered && context.hoveredTime >= context.GetTheme().submenuDelay;
		if (const std::optional<LayoutRect> last = context.GetLayoutRect(id); last && (pressed || rested || state.activated || context.TakeKey(id, Key::Right)))
		{
			// 줄이 아니라 부모 메뉴의 옆에 붙인다
			const Rect& parent = context.windows.at(context.currentWindow).shown;
			Open({ parent.x, last->rect.y, parent.w, last->rect.h }, true);
		}
		AddMenuRow(context, id, _label, { .enabled = _enabled }, state.hovered || state.held || state.focused || context.IsPopupOpen(popupId), true);
	}

	void MenuScope::Open(const Rect& _anchor, bool _submenu)
	{
		if (context.IsPopupOpen(popupId))
		{
			if (context.keyTaken)
				context.FocusPopup(popupId);    // 마우스로 이미 열린 메뉴에 키보드로 들어간다
			return;
		}
		context.OpenPopup(popupId, _anchor);
		context.popups.back().menuBar = _submenu ? InvalidWidgetId : context.currentMenuBar;
		context.popups.back().submenu = _submenu;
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
		const ButtonState state = _context.ControlBehavior(id);
		const std::optional<LayoutRect> last = _context.GetLayoutRect(id);
		bool changed = false;

		if (last && (state.activated || (_context.GetActiveId() == id && _context.GetInput().IsPressed(MouseButton::Left))))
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
			.style = { .background = GetFieldColor(theme, state), .border = open ? theme.accent : theme.border, .borderThickness = theme.borderThickness, .rounding = theme.rounding },
		}, id);
		{
			const BoxScope content(_context, { .width = Size::Grow(), .height = Size::Grow(), .style = { .clip = true } });
			if (_index >= 0 && _index < _count)
				Text(_context, _getItem(_index));
			else
				Text(_context, _desc.hint, theme.textDim);
		}
		const BoxScope arrow(_context, { .width = Size::Fixed(10.0f), .height = Size::Grow() });
		_context.SetBoxDrawing([color = theme.textDim](DrawList& _draw, const Rect& _rect) { DrawArrow(_draw, _rect, Direction::Column, color); });
		return changed;
	}

	// ---------------------------------------------------------------- 툴팁

	void Tooltip(Context& _context, std::string_view _text)
	{
		constexpr float MaxWidth = 360.0f;
		constexpr float CursorHeight = 20.0f;

		const WidgetId widget = _context.GetLastWidgetId();
		if (widget == InvalidWidgetId || _context.hoveredId != widget || _context.hoveredTime < _context.GetTheme().tooltipDelay || _context.tooltipShown)
			return;

		const Vec2 mouse = _context.GetInput().mousePosition;
		const Rect area = _context.GetFloatingArea(mouse);
		const Theme& theme = _context.GetTheme();
		_context.tooltipShown = true;
		_context.BeginFloating(Context::TooltipId,
		{
			.width = Size::Fit(0.0f, std::min(MaxWidth, area.w)),
			.padding = Padding::Symmetric(theme.paddingX, theme.paddingY),
			.style = GetPopupStyle(theme),
		}, [mouse, area](Vec2 _size) { return PlaceNextTo({ mouse.x, mouse.y, 0.0f, CursorHeight }, _size, area); });
		TextWrapped(_context, _text);
		_context.EndFloating();
	}
}
