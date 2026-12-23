#include "ReverieGUI/Dock.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "DockTree.h"
#include "ReverieGUI/Context.h"
#include "ReverieGUI/Core.h"
#include "ReverieGUI/Widgets.h"

namespace Reverie
{
	void Context::SetDockLayout(DockNode _layout) { nextDockLayout = std::make_unique<DockNode>(std::move(_layout)); }

	DockNode Context::GetDockLayout() const { return nextDockLayout != nullptr ? *nextDockLayout : dock->Get(); }

	bool Context::IsWindowDocked(WidgetId _id) const { return dockFrame == frameCount && dock->Contains(_id); }

	void Context::UpdateDockSplitters()
	{
		// 지난 프레임에 놓인 곳에서 판정하고, 바뀐 크기는 이번 프레임에 바로 쓴다
		const std::vector<DockTree::Splitter>& splitters = dock->GetSplitters();
		for (std::size_t i = 0; i < splitters.size(); ++i)
		{
			const bool isRow = splitters[i].direction == Direction::Row;
			const ButtonState state = ButtonBehavior(splitters[i].id, splitters[i].rect);
			if (state.hovered || state.held)
				SetMouseCursor(isRow ? MouseCursor::ResizeHorizontal : MouseCursor::ResizeVertical);
			if (activeId != splitters[i].id)
				continue;

			const float mouse = isRow ? input.mousePosition.x : input.mousePosition.y;
			if (input.IsPressed(MouseButton::Left))
				activeValue = mouse - (isRow ? splitters[i].rect.x : splitters[i].rect.y);    // 잡은 곳이 마우스를 따라온다
			else
				dock->MoveSplitter(i, mouse - static_cast<float>(activeValue));
		}
	}

	void Context::ArrangeDock(DrawList& _draw, const Rect& _rect)
	{
		windowArea = _rect;
		dock->Arrange(_rect, theme.splitterSize, [this](WidgetId _id) -> std::optional<Vec2>
		{
			const auto window = windows.find(_id);
			if (window == windows.end() || window->second.lastFrame == 0 || window->second.lastFrame + 1 != frameCount)
				return std::nullopt;    // 닫혀 있다
			return window->second.minSize;
		});

		for (const DockTree::Splitter& splitter : dock->GetSplitters())
		{
			if (activeId == splitter.id)
				_draw.AddRectFilled(splitter.rect, theme.accent);
			else if (hoveredId == splitter.id && nextHoveredId == splitter.id)
				_draw.AddRectFilled(splitter.rect, theme.controlHovered);
		}
	}

	void DockSpace(Context& _context)
	{
		RV_ASSERT(_context.currentWindow == InvalidWidgetId && "DockSpace는 창 밖에서만 쓸 수 있다");
		RV_ASSERT(_context.dockFrame != _context.frameCount && "DockSpace는 한 프레임에 한 번만 부른다");
		_context.dockFrame = _context.frameCount;
		_context.UpdateDockSplitters();
		_context.dock->ClearRects();

		// 자리는 EndLayout에서 정해진다. 창은 그 뒤에 부르므로 앱의 창 크기가 바뀌어도 늦지 않는다.
		const BoxScope space(_context, { .width = Size::Grow(), .height = Size::Grow() });
		_context.SetBoxDrawing([&_context](DrawList& _draw, const Rect& _rect) { _context.ArrangeDock(_draw, _rect); });
	}
}
