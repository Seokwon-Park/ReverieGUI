#include "ReverieGUI/Window.h"

#include <algorithm>
#include <cmath>

#include "DockTree.h"
#include "ReverieGUI/Context.h"
#include "WidgetStyle.h"

namespace Reverie
{
	namespace
	{

		// 크기를 바꾸는 띠. 안쪽 위젯을 가리지 않도록 대부분 창 바깥에 둔다.
		constexpr float ResizeOutside = 5.0f;
		constexpr float ResizeInside = 3.0f;
		constexpr float ResizeCorner = 16.0f;    // 모서리에서 이만큼은 두 방향이 함께 바뀐다

		// 끌고 있는 변. 비트를 합친다
		constexpr int EdgeLeft = 1;
		constexpr int EdgeTop = 2;
		constexpr int EdgeRight = 4;
		constexpr int EdgeBottom = 8;

		Rect Expand(const Rect& _rect, float _amount)
		{
			return { _rect.x - _amount, _rect.y - _amount, _rect.w + _amount * 2.0f, _rect.h + _amount * 2.0f };
		}

		int GetEdges(const Rect& _rect, Vec2 _mouse)
		{
			const Rect inner = Expand(_rect, -ResizeInside);
			if (!Expand(_rect, ResizeOutside).Contains(_mouse) || inner.Contains(_mouse))
				return 0;

			const bool onSide = _mouse.x < inner.x || _mouse.x >= inner.Right();
			const bool onTopOrBottom = _mouse.y < inner.y || _mouse.y >= inner.Bottom();
			const float reachX = onTopOrBottom ? ResizeCorner : ResizeInside;
			const float reachY = onSide ? ResizeCorner : ResizeInside;

			int edges = 0;
			if (_mouse.x < _rect.x + reachX)
				edges |= EdgeLeft;
			else if (_mouse.x >= _rect.Right() - reachX)
				edges |= EdgeRight;
			if (_mouse.y < _rect.y + reachY)
				edges |= EdgeTop;
			else if (_mouse.y >= _rect.Bottom() - reachY)
				edges |= EdgeBottom;
			return edges;
		}

		MouseCursor GetCursor(int _edges)
		{
			switch (_edges)
			{
			case EdgeLeft: case EdgeRight: return MouseCursor::ResizeHorizontal;
			case EdgeTop: case EdgeBottom: return MouseCursor::ResizeVertical;
			case EdgeLeft | EdgeTop: case EdgeRight | EdgeBottom: return MouseCursor::ResizeDiagonalDown;
			case EdgeRight | EdgeTop: case EdgeLeft | EdgeBottom: return MouseCursor::ResizeDiagonalUp;
			default: return MouseCursor::Arrow;
			}
		}

		// 최소 크기에 걸리면 끄는 변이 멈춘다. 반대쪽 변은 움직이지 않는다.
		Rect Resize(const Rect& _rect, int _edges, Vec2 _delta, Vec2 _minSize, float _top)
		{
			Rect result = _rect;
			if ((_edges & EdgeLeft) != 0)
			{
				result.x = std::min(_rect.x + _delta.x, _rect.Right() - _minSize.x);
				result.w = _rect.Right() - result.x;
			}
			else if ((_edges & EdgeRight) != 0)
			{
				result.w = std::max(_rect.w + _delta.x, _minSize.x);
			}

			if ((_edges & EdgeTop) != 0)
			{
				// 제목 줄이 _top 위로 나가면 다시 잡을 수 없다
				result.y = std::max(_top, std::min(_rect.y + _delta.y, _rect.Bottom() - _minSize.y));
				result.h = _rect.Bottom() - result.y;
			}
			else if ((_edges & EdgeBottom) != 0)
			{
				result.h = std::max(_rect.h + _delta.y, _minSize.y);
			}
			return result;
		}

		// 제목 줄을 언제나 다시 잡을 수 있게 _area 안에 남긴다
		Rect KeepReachable(const Rect& _rect, const Rect& _area, float _titleHeight)
		{
			const float visible = std::min(_rect.w, _titleHeight * 2.0f);
			Rect result = _rect;
			result.x = std::max(_area.x + visible - _rect.w, std::min(_rect.x, _area.Right() - visible));
			result.y = std::max(_area.y, std::min(_rect.y, _area.Bottom() - _titleHeight));
			return result;
		}
	}

	WindowScope::WindowScope(Context& _context, std::string_view _title, const WindowDesc& _desc)
		: context(_context)
		, id(_context.GetId(_title))
		, titleId(HashId("##Title", id))
		, resizeId(HashId("##Resize", id))
		, resizable(_desc.resizable && !_context.IsWindowDocked(id))
	{
		const Theme& theme = context.GetTheme();
		const InputState& input = context.GetInput();
		const float titleHeight = GetControlHeight(context);
		const Vec2 minSize = { std::max(_desc.minSize.x, titleHeight * 2.0f), std::max(_desc.minSize.y, titleHeight * 2.0f) };
		Context::WindowState& window = context.BeginWindow(id, _desc.rect);
		window.minSize = minSize;

		// 레이아웃보다 먼저 옮겨야 창이 마우스보다 한 프레임 늦게 따라오지 않는다
		(void)context.ButtonBehavior(titleId);
		const WidgetId active = context.GetActiveId();
		if (active == titleId && input.IsPressed(MouseButton::Left))
		{
			context.windowGrab = window.shown;
			context.movingWindow = id;    // 붙이고 떼는 것은 UpdateWindowMove가 한다
			context.moveStartRect = window.rect;
			context.moveStartDock.reset();
		}
		if (!window.docked && context.dragging && (active == titleId || active == resizeId))
		{
			const Rect& grab = context.windowGrab;
			const Vec2 delta = { input.mousePosition.x - context.lastPressPosition.x, input.mousePosition.y - context.lastPressPosition.y };
			window.rect = active == titleId
				? KeepReachable({ grab.x + delta.x, grab.y + delta.y, grab.w, grab.h }, context.windowArea, titleHeight)
				: Resize(grab, static_cast<int>(context.GetActiveValue()), delta, minSize, context.windowArea.y);
		}
		window.rect = { std::round(window.rect.x), std::round(window.rect.y), std::max(std::round(window.rect.w), minSize.x), std::max(std::round(window.rect.h), minSize.y) };

		// 앱의 창이 작아져서 당겨진 것은 저장하지 않는다. 다시 커지면 원래 자리로 돌아간다.
		rect = KeepReachable(window.rect, context.windowArea, titleHeight);
		window.hidden = false;
		if (window.docked)
		{
			// 막 나타난 창의 자리는 다음 프레임에 생긴다. 그동안 크기를 바꾸지 않아야 스크롤 위치가 남는다.
			const std::optional<Rect> place = context.dock->FindRect(id);
			window.hidden = !place;
			rect = place ? *place : !window.shown.IsEmpty() ? window.shown : rect;
		}
		if (rect != window.shown)
			context.contentMoved = true;
		window.shown = rect;
		window.hitRect = window.hidden ? Rect{} : resizable ? Expand(rect, ResizeOutside) : rect;

		context.BeginLayout(_title, rect,
		{
			.direction = Direction::Column,
			.padding = Padding::All(theme.borderThickness),
			.style = { .background = theme.panel, .border = theme.border, .borderThickness = theme.borderThickness, .rounding = theme.rounding },
		});
		AddTitleBar(_title, titleHeight, _desc.open);
		body.emplace(context, "##Body", ScrollDesc{ .padding = _desc.padding, .gap = _desc.gap, .style = { .rounding = theme.rounding } });
	}

	WindowScope::~WindowScope()
	{
		body.reset();
		if (resizable)
			HandleResize();    // 안쪽 위젯보다 나중에 불러야 테두리가 위에 있다
		context.EndLayout();
		context.EndLayer();
	}

	void WindowScope::AddTitleBar(std::string_view _title, float _height, bool* _open)
	{
		const Theme& theme = context.GetTheme();
		const bool active = context.GetActiveWindow() == id;
		const Color color = active ? theme.titleBarActive : theme.titleBar;
		const float rounding = std::max(0.0f, theme.rounding - theme.borderThickness);

		const BoxScope bar(context, { .width = Size::Grow(), .height = Size::Fixed(_height), .gap = theme.gap, .alignY = Align::Center }, titleId);
		context.SetBoxDrawing([color, rounding](DrawList& _draw, const Rect& _rect)
		{
			// 위쪽 모서리만 둥글다
			const float half = std::floor(_rect.h * 0.5f);
			_draw.AddRectFilled(_rect, color, rounding);
			_draw.AddRectFilled({ _rect.x, _rect.y + half, _rect.w, _rect.h - half }, color);
		});
		{
			const BoxScope title(context, { .width = Size::Grow(), .padding = { theme.paddingX + 4.0f, 0.0f, 0.0f, 0.0f }, .style = { .clip = true } });
			Text(context, GetVisiblePart(_title), active ? theme.text : theme.textDim);
		}
		if (_open == nullptr)
			return;

		constexpr float Margin = 4.0f;
		const WidgetId closeId = HashId("##Close", id);
		const ButtonState state = context.ButtonBehavior(closeId);
		if (state.clicked)
			*_open = false;

		const Size size = Size::Fixed(std::max(Margin, _height - Margin * 2.0f));
		const BoxScope slot(context, { .padding = { 0.0f, 0.0f, Margin, 0.0f } });
		const BoxScope button(context,
		{
			.width = size,
			.height = size,
			.alignX = Align::Center,
			.alignY = Align::Center,
			.style = { .background = state.hovered || state.held ? GetButtonColor(theme, state) : Transparent, .rounding = theme.rounding },
		}, closeId);
		Text(context, "\xC3\x97");    // 곱하기 기호
	}

	void WindowScope::HandleResize()
	{
		const InputState& input = context.GetInput();
		const bool resizing = context.GetActiveId() == resizeId;
		const int edges = resizing ? static_cast<int>(context.GetActiveValue()) : GetEdges(rect, input.mousePosition);
		const ButtonState state = context.ButtonBehavior(resizeId, edges != 0 ? Expand(rect, ResizeOutside) : Rect{});
		if (!resizing && context.GetActiveId() == resizeId)
		{
			context.GetActiveValue() = edges;
			context.windowGrab = rect;
		}
		if (state.hovered || state.held)
			context.SetMouseCursor(GetCursor(edges));
	}
}
