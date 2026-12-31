#include "ReverieGUI/DragDrop.h"

#include <algorithm>

#include "ReverieGUI/Core.h"
#include "WidgetStyle.h"

namespace Reverie
{
	bool Context::IsDragging() const
	{
		return dragging && drag.source != InvalidWidgetId && drag.source == activeId;
	}

	// 누르는 순간부터 부른다. 그래야 끌기 시작한 프레임에 앞에서 부른 받는 쪽도 값을 볼 수 있다.
	void Context::SetDragSource(std::any _value, std::string_view _label)
	{
		RV_ASSERT(inFrame && activeId != InvalidWidgetId);
		drag.source = activeId;
		drag.value = std::move(_value);
		drag.label = GetVisiblePart(_label);
	}

	bool Context::IsDropHovered(WidgetId _id, std::type_index _type)
	{
		RV_ASSERT(inFrame && _id != InvalidWidgetId);
		if (disabled)
			return false;
		dropTargets.push_back({ _id, currentWindow, _type });
		return dropId == _id && _type == drag.value.type();
	}

	bool Context::AcceptDrop(WidgetId _id)
	{
		if (_id != dropId || _id == drag.source)
			return false;
		dropAccepted = true;
		return input.IsReleased(MouseButton::Left);
	}

	// 지난 프레임에 그린 위치에서 지금의 마우스로 찾는다. 한 프레임 안에 움직이고 떼도 사용자가 보고 놓은 곳이 받는다.
	void Context::UpdateDropTarget()
	{
		dropId = InvalidWidgetId;
		dropAccepted = false;
		if (IsDragging() && input.mouseInside && !mouseTarget.blocked)
		{
			const auto contains = [this](const DropEntry& _entry)
			{
				if (_entry.window != mouseTarget.window || _entry.type != drag.value.type())
					return false;
				const auto found = layoutRects.find(_entry.id);
				return found != layoutRects.end() && found->second.visible.Contains(input.mousePosition);
			};
			if (const auto found = std::find_if(dropTargets.rbegin(), dropTargets.rend(), contains); found != dropTargets.rend())
			{
				dropId = found->id;
				dropWindow = found->window;
			}
		}
		dropTargets.clear();
	}

	void Context::DrawDragLabel()
	{
		constexpr Vec2 Offset = { 12.0f, 16.0f };    // 커서가 글자를 가리지 않는 자리

		const Vec2 mouse = input.mousePosition;
		const Rect area = GetDisplayRect().Contains(mouse) ? GetDisplayRect() : GetScreenAt(mouse);
		BeginFloating(DragLabelId,
		{
			.padding = Padding::Symmetric(theme.paddingX, theme.paddingY),
			.style = GetPopupStyle(theme),
		}, [mouse, area, Offset](Vec2 _size)
		{
			return Vec2{ std::max(area.x, std::min(mouse.x + Offset.x, area.Right() - _size.x)), std::max(area.y, std::min(mouse.y + Offset.y, area.Bottom() - _size.y)) };
		});
		AddTextBox(drag.label, dropAccepted ? theme.text : theme.textDim);    // 지금 떼면 받는 곳이 있는지 알려 준다
		EndFloating();
	}

	void Context::DrawDropMark()
	{
		constexpr float Thickness = 2.0f;

		const auto found = layoutRects.find(dropId);
		if (found == layoutRects.end())
			return;
		DrawList& list = dropWindow == InvalidWidgetId ? drawList : windows.at(dropWindow).drawList;
		list.AddRect(found->second.visible, theme.accent, theme.rowRounding, Thickness);
	}
}
