#include "ReverieGUI/Modal.h"

#include <algorithm>

#include "ReverieGUI/Context.h"
#include "ReverieGUI/Core.h"
#include "WidgetStyle.h"

namespace Reverie
{
	ModalScope::ModalScope(Context& _context, std::string_view _name, const ModalDesc& _desc)
		: context(_context)
		, id(_context.GetId(_name))
		, ownerWidget(_context.GetLastWidgetId())
	{
		if (!context.IsPopupOpen(id))
			return;

		const Theme& theme = context.GetTheme();
		const Rect area = context.GetDisplayRect();
		context.BeginFloating(id,
		{
			.width = Size::Fit(std::min(_desc.minWidth, area.w), std::min(_desc.maxWidth, area.w)),
			.height = Size::Fit(std::min(_desc.minHeight, area.h), std::min(_desc.maxHeight, area.h)),
			.direction = Direction::Column,
			.padding = Padding::All(theme.borderThickness),
			.style = GetPopupStyle(theme),
		}, [area](Vec2 _size)
		{
			return Vec2{ area.x + (area.w - _size.x) * 0.5f, area.y + (area.h - _size.y) * 0.5f };
		});
		if (!_desc.title.empty())
		{
			const BoxScope bar(context,
			{
				.width = Size::Grow(),
				.height = Size::Fixed(GetControlHeight(context)),
				.padding = Padding::Symmetric(theme.paddingX + 4.0f, 0.0f),
				.alignY = Align::Center,
				.style = { .clip = true },
			});
			context.SetBoxDrawing([color = theme.titleBarActive, rounding = theme.rounding](DrawList& _draw, const Rect& _rect) { DrawTitleBackground(_draw, _rect, color, rounding, true); });
			Text(context, _desc.title);
		}
		body.emplace(context, BoxDesc{ .width = Size::Grow(), .height = Size::Grow(), .direction = Direction::Column, .padding = Padding::All(theme.modalPadding), .gap = theme.modalGap });
	}

	ModalScope::~ModalScope()
	{
		if (!body)
			return;
		body.reset();
		context.EndFloating();
		context.lastWidgetId = ownerWidget;
	}

	void ModalScope::Close() const { context.ClosePopup(id); }

	bool ModalButton(Context& _context, std::string_view _label, ModalKey _key)
	{
		const bool isDefault = _key == ModalKey::Enter || _key == ModalKey::EnterOrEscape;
		const bool cancels = _key == ModalKey::Escape || _key == ModalKey::EnterOrEscape;

		const Theme& theme = _context.GetTheme();
		const WidgetId id = _context.GetId(_label);
		const ButtonState state = _context.ControlBehavior(id, { .isDefault = isDefault });
		AddButton(_context, id, _label, Size::Fit(theme.modalButtonWidth), state, isDefault ? theme.accent : theme.border);
		return state.clicked || (isDefault && _context.TakeModalKey(Key::Enter)) || (cancels && _context.TakeModalKey(Key::Escape));
	}
}
