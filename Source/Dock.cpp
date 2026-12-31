#include "ReverieGUI/Dock.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "DockTree.h"
#include "FontAtlas.h"
#include "ReverieGUI/Context.h"
#include "ReverieGUI/Core.h"
#include "ReverieGUI/Widgets.h"
#include "WidgetStyle.h"

namespace Reverie
{
	namespace
	{
		// 떠 있는 창을 끄는 동안 나오는 표시. 이 위에 놓아야 붙는다.
		// 도킹 영역은 보통 화면을 다 덮으므로, 아무 데나 놓아도 붙으면 창을 옮기기만 할 수가 없다.
		struct DockGuide
		{
			Rect     rect;
			WidgetId target = InvalidWidgetId;    // 없으면 영역 전체의 옆
			DockSide side = DockSide::Left;
			bool     isEdge = false;
		};

		constexpr float GuideSize = 32.0f;
		constexpr float MinGuideSize = 12.0f;
		constexpr float GuideGap = 4.0f;
		constexpr float EdgeThickness = 12.0f;
		constexpr float EdgeLength = 96.0f;

		constexpr DockSide Sides[] = { DockSide::Left, DockSide::Top, DockSide::Right, DockSide::Bottom };

		Rect GetCentered(Vec2 _center, Vec2 _size, const PixelGrid& _pixels)
		{
			return { _pixels.Snap(_center.x - _size.x * 0.5f), _pixels.Snap(_center.y - _size.y * 0.5f), _size.x, _size.y };
		}

		// 배율을 나누며 생긴 오차는 없는 것으로 본다
		bool IsSame(const Rect& _a, const Rect& _b)
		{
			constexpr float Tolerance = 0.01f;
			return std::abs(_a.x - _b.x) < Tolerance && std::abs(_a.y - _b.y) < Tolerance && std::abs(_a.w - _b.w) < Tolerance && std::abs(_a.h - _b.h) < Tolerance;
		}

		Vec2 GetCenter(const Rect& _rect) { return { _rect.x + _rect.w * 0.5f, _rect.y + _rect.h * 0.5f }; }

		// _rect에서 _side 쪽의 _thickness만큼
		Rect GetSlice(const Rect& _rect, DockSide _side, float _thickness)
		{
			switch (_side)
			{
			case DockSide::Left: return { _rect.x, _rect.y, _thickness, _rect.h };
			case DockSide::Top: return { _rect.x, _rect.y, _rect.w, _thickness };
			case DockSide::Right: return { _rect.Right() - _thickness, _rect.y, _thickness, _rect.h };
			default: return { _rect.x, _rect.Bottom() - _thickness, _rect.w, _thickness };
			}
		}

		std::vector<DockGuide> GetGuides(const DockTree& _dock, Vec2 _mouse, const PixelGrid& _pixels)
		{
			const Rect& space = _dock.GetSpace();
			if (!space.Contains(_mouse))
				return {};
			if (_dock.IsEmpty())
				return { { .rect = GetCentered(GetCenter(space), { GuideSize, GuideSize }, _pixels) } };

			std::vector<DockGuide> guides;
			const std::optional<DockTree::Cell> cell = _dock.FindCell(_mouse);
			if (cell)
			{
				// 칸의 가운데에 십자로 놓는다. 영역 끝의 표시와 겹치지 않게 그 두께만큼 안쪽만 쓴다.
				const float room = std::min(cell->rect.w, cell->rect.h) - (EdgeThickness + GuideGap) * 2.0f;
				// 한가운데는 탭으로 겹치는 자리다.
				const float size = std::min(GuideSize, _pixels.SnapDown((room - GuideGap * 2.0f) / 3.0f));
				const float full = size * 3.0f + GuideGap * 2.0f;
				const Rect cross = GetCentered(GetCenter(cell->rect), { full, full }, _pixels);
				if (size >= MinGuideSize)
				{
					guides.push_back({ .rect = GetCentered(GetCenter(cross), { size, size }, _pixels), .target = cell->window, .side = DockSide::Center });
					for (const DockSide side : Sides)
						guides.push_back({ .rect = GetCentered(GetCenter(GetSlice(cross, side, size)), { size, size }, _pixels), .target = cell->window, .side = side });
				}
			}
			if (cell && IsSame(cell->rect, space))
				return guides;    // 창이 하나뿐이면 그 창의 옆이 곧 전체의 옆이다

			for (const DockSide side : Sides)
			{
				const bool isRow = side == DockSide::Left || side == DockSide::Right;
				const float length = std::min(EdgeLength, _pixels.SnapDown((isRow ? space.h : space.w) * 0.5f));
				const Rect edge = GetSlice(space, side, EdgeThickness);
				guides.push_back({ .rect = GetCentered(GetCenter(edge), isRow ? Vec2{ EdgeThickness, length } : Vec2{ length, EdgeThickness }, _pixels), .side = side, .isEdge = true });
			}
			return guides;
		}

		const DockGuide* FindGuide(const std::vector<DockGuide>& _guides, Vec2 _mouse)
		{
			const auto found = std::ranges::find_if(_guides, [_mouse](const DockGuide& _guide) { return _guide.rect.Contains(_mouse); });
			return found != _guides.end() ? &*found : nullptr;
		}

		// 보이는 간격이 얇아도 잡기 쉽도록 양쪽으로 넓힌다
		Rect GetGrabRect(const DockTree::Splitter& _splitter, float _size)
		{
			Rect rect = _splitter.rect;
			const bool isRow = _splitter.direction == Direction::Row;
			const float extra = std::max(0.0f, _size - (isRow ? rect.w : rect.h)) * 0.5f;
			(isRow ? rect.x : rect.y) -= extra;
			(isRow ? rect.w : rect.h) += extra * 2.0f;
			return rect;
		}
	}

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
			const ButtonState state = UpdateButton(splitters[i].id, GetGrabRect(splitters[i], theme.splitterGrabSize), false);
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

	bool Context::IsOnDockSplitter(Vec2 _position) const
	{
		return std::ranges::any_of(dock->GetSplitters(), [&](const DockTree::Splitter& _splitter) { return GetGrabRect(_splitter, theme.splitterGrabSize).Contains(_position); });
	}

	std::optional<Vec2> Context::MeasureDockedWindow(WidgetId _id, std::uint64_t _frame) const
	{
		const auto window = windows.find(_id);
		if (window == windows.end() || window->second.lastFrame == 0 || window->second.lastFrame != _frame)
			return std::nullopt;    // 닫혀 있다
		return window->second.minSize;
	}

	void Context::ArrangeDock(DrawList& _draw, const Rect& _rect)
	{
		windowArea = _rect;
		dock->Arrange(_rect, pixels.SnapLength(theme.splitterSize), [this](WidgetId _id) { return MeasureDockedWindow(_id, frameCount - 1); }, pixels);

		for (const DockTree::Splitter& splitter : dock->GetSplitters())
		{
			if (activeId == splitter.id)
				_draw.AddRectFilled(splitter.rect, theme.accent);
			else if (hoveredId == splitter.id && nextHoveredId == splitter.id)
				_draw.AddRectFilled(splitter.rect, theme.controlHovered);
		}
	}

	void Context::BeginWindowMove(WidgetId _id, const Rect& _grab)
	{
		windowGrab = _grab;
		movingWindow = _id;
		moveStartRect = windows.at(_id).rect;
		moveStartDock.reset();
	}

	// 탭의 폭이 서로 달라도 떨리지 않도록, 옮긴 뒤에 마우스가 그 탭 위에 있을 때만 옮긴다
	void Context::ReorderMovingTab()
	{
		const auto getTabRect = [this](WidgetId _window) { return GetLayoutRect(GetTitleId(_window)).value_or(LayoutRect{}).rect; };
		const std::span<const WidgetId> tabs = dock->GetTabs(movingWindow);
		const auto current = std::ranges::find(tabs, movingWindow);
		const float width = getTabRect(movingWindow).w;
		const float mouse = input.mousePosition.x;

		WidgetId target = InvalidWidgetId;
		for (auto tab = current + 1; tab != tabs.end(); ++tab)
		{
			const Rect rect = getTabRect(*tab);
			if (mouse < std::max(rect.x, rect.Right() - width))
				break;
			target = *tab;
		}
		for (auto tab = current; tab != tabs.begin();)
		{
			const Rect rect = getTabRect(*--tab);
			if (mouse >= std::min(rect.Right(), rect.x + width))
				break;
			target = *tab;
		}
		if (target == InvalidWidgetId)
			return;
		if (moveStartDock == nullptr)
			moveStartDock = std::make_unique<DockNode>(dock->Get());
		dock->MoveTab(movingWindow, target);
	}

	// 창보다 먼저 배치를 바꿔야 떼거나 붙인 프레임에 모든 창이 새 자리에 나온다
	void Context::UpdateWindowMove()
	{
		constexpr float UndockDistance = 12.0f;    // 제목 줄을 누르다 조금 움직인 것으로는 배치가 바뀌지 않는다

		if (activeId == InvalidWidgetId)
			movingWindow = InvalidWidgetId;
		if (movingWindow == InvalidWidgetId || !dragging)
			return;
		WindowState& window = windows.at(movingWindow);

		if (!input.keyboard.empty())
		{
			// Esc는 옮기기 전으로 되돌린다
			const auto* key = std::get_if<KeyEvent>(&input.keyboard.back());
			if (key != nullptr && key->key == Key::Escape)
			{
				window.rect = moveStartRect;
				if (moveStartDock != nullptr)
					dock->Set(*moveStartDock);
				activeId = movingWindow = InvalidWidgetId;
				input.keyboard.pop_back();
				return;
			}
		}

		if (window.docked)
		{
			const bool isTabbed = dock->GetTabs(movingWindow).size() > 1;
			if (isTabbed)
			{
				Rect strip = dock->FindRect(movingWindow).value_or(Rect{});
				strip.h = GetControlHeight(*this);
				if (Expand(strip, UndockDistance).Contains(input.mousePosition))
				{
					ReorderMovingTab();
					return;
				}
			}
			const Vec2 distance = { input.mousePosition.x - lastPressPosition.x, input.mousePosition.y - lastPressPosition.y };
			if (distance.x * distance.x + distance.y * distance.y < UndockDistance * UndockDistance)
				return;
			if (moveStartDock == nullptr)
				moveStartDock = std::make_unique<DockNode>(dock->Get());
			dock->Remove(movingWindow);
			// 떠 있을 때의 크기로 돌아간다. 폭이 달라져도 잡은 곳이 제목 줄의 같은 비율에 남는다.
			// 탭은 제목만 한 폭이므로 거리를 그대로 두어야 제목이 마우스 아래에 남는다.
			const float offset = lastPressPosition.x - windowGrab.x;
			const float grabbed = isTabbed ? std::min(offset, window.rect.w) : window.rect.w * offset / windowGrab.w;
			windowGrab = { lastPressPosition.x - grabbed, windowGrab.y, window.rect.w, window.rect.h };
			return;
		}

		// 사용자가 보고 놓은 것은 지난 프레임의 화면이다
		if (!input.IsReleased(MouseButton::Left) || !IsMovingOverDock())
			return;
		const std::vector<DockGuide> guides = GetGuides(*dock, input.mousePosition, pixels);
		if (const DockGuide* guide = FindGuide(guides, input.mousePosition))
		{
			dock->Insert(movingWindow, guide->target, guide->side);
			window.rect = moveStartRect;    // 붙이려고 끌고 온 자리는 기억하지 않는다
		}
	}

	bool Context::DrawDockGuides()
	{
		if (movingWindow == InvalidWidgetId || activeId == InvalidWidgetId || !dragging || !input.IsDown(MouseButton::Left) || !IsMovingOverDock())
			return false;
		if (dockFrame != frameCount || windows.at(movingWindow).docked)
			return false;
		const std::vector<DockGuide> guides = GetGuides(*dock, input.mousePosition, pixels);
		if (guides.empty())
			return false;

		dockGuideList.Reset(atlas->GetWhitePixel(), GetDisplayRect(), pixels);
		const DockGuide* hovered = FindGuide(guides, input.mousePosition);
		if (hovered != nullptr)
		{
			// 미리 넣어 본다. 최소 크기까지 따지므로 놓았을 때와 똑같은 자리다.
			DockTree result = *dock;
			result.Insert(movingWindow, hovered->target, hovered->side);
			result.Arrange(dock->GetSpace(), pixels.SnapLength(theme.splitterSize), [this](WidgetId _id) { return MeasureDockedWindow(_id, frameCount); }, pixels);
			if (const std::optional<Rect> place = result.FindRect(movingWindow))
			{
				dockGuideList.AddRectFilled(*place, Color::FromBytes(theme.accent.R(), theme.accent.G(), theme.accent.B(), 80), theme.rounding);
				dockGuideList.AddRect(*place, theme.accent, theme.rounding, 2.0f);
			}
		}

		for (const DockGuide& guide : guides)
		{
			const bool isHovered = &guide == hovered;
			dockGuideList.AddRectFilled(guide.rect, isHovered ? theme.accent : theme.control, theme.rowRounding);
			dockGuideList.AddRect(guide.rect, isHovered ? theme.accent : theme.textDim, theme.rowRounding, 1.0f);
			if (guide.isEdge)
				continue;

			// 작은 창 그림. 붙는 쪽을 칠한다
			const float inset = pixels.SnapDown(guide.rect.w * 0.25f);
			const Rect icon = { guide.rect.x + inset, guide.rect.y + inset, guide.rect.w - inset * 2.0f, guide.rect.h - inset * 2.0f };
			const Color color = isHovered ? theme.panel : theme.text;
			dockGuideList.AddRect(icon, color, 0.0f, 1.0f);
			dockGuideList.AddRectFilled(guide.target != InvalidWidgetId && guide.side != DockSide::Center ? GetSlice(icon, guide.side, pixels.SnapDown(icon.w * 0.5f)) : icon, color);
		}
		return true;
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
