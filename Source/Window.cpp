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

		int GetEdges(const Rect& _rect, float _outside, float _inside, Vec2 _mouse)
		{
			const Rect inner = Expand(_rect, -_inside);
			if (!Expand(_rect, _outside).Contains(_mouse) || inner.Contains(_mouse))
				return 0;

			const bool onSide = _mouse.x < inner.x || _mouse.x >= inner.Right();
			const bool onTopOrBottom = _mouse.y < inner.y || _mouse.y >= inner.Bottom();
			const float reachX = onTopOrBottom ? ResizeCorner : _inside;
			const float reachY = onSide ? ResizeCorner : _inside;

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

		// 창의 테두리를 따라 위쪽 모서리만 둥글다
		void DrawTitleBackground(DrawList& _draw, const Rect& _rect, Color _color, float _rounding, bool _roundRight)
		{
			const PixelGrid& pixels = _draw.GetPixelGrid();
			const float half = pixels.SnapDown(_rect.h * 0.5f);
			_draw.AddRectFilled(_rect, _color, _rounding);
			_draw.AddRectFilled({ _rect.x, _rect.y + half, _rect.w, _rect.h - half }, _color);
			if (!_roundRight)
			{
				const float left = pixels.SnapDown(_rect.w * 0.5f);
				_draw.AddRectFilled({ _rect.x + left, _rect.y, _rect.w - left, half }, _color);
			}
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
		, titleId(GetTitleId(id))
		, resizeId(HashId("##Resize", id))
		, resizable(_desc.resizable && !_context.IsWindowDocked(id))
	{
		const Theme& theme = context.GetTheme();
		const InputState& input = context.GetInput();
		const float titleHeight = GetControlHeight(context);
		const PixelGrid& pixels = context.GetPixelGrid();
		const Vec2 minSize = { pixels.SnapLength(std::max(_desc.minSize.x, titleHeight * 2.0f)), pixels.SnapLength(std::max(_desc.minSize.y, titleHeight * 2.0f)) };
		Context::WindowState& window = context.BeginWindow(id, _desc.rect);
		window.minSize = minSize;
		window.title = GetVisiblePart(_title);

		// 막 나타난 창의 자리는 다음 프레임에 생긴다
		const std::optional<Rect> place = window.docked ? context.dock->FindRect(id) : std::nullopt;
		const bool isTabbed = place && context.dock->GetTabs(id).size() > 1;
		window.behindTab = place && context.dock->GetFrontTab(id) != id;
		window.hidden = window.docked && (!place || window.behindTab);
		behindTab = window.behindTab;

		// 레이아웃보다 먼저 옮겨야 창이 마우스보다 한 프레임 늦게 따라오지 않는다
		(void)context.ButtonBehavior(titleId);
		const WidgetId active = context.GetActiveId();
		if (active == titleId && input.IsPressed(MouseButton::Left) && !isTabbed)
			context.BeginWindowMove(id, window.shown);    // 붙이고 떼는 것은 UpdateWindowMove가 한다
		if (!window.docked && context.dragging && (active == titleId || active == resizeId))
		{
			const Rect& grab = context.windowGrab;
			const Vec2 delta = { input.mousePosition.x - context.lastPressPosition.x, input.mousePosition.y - context.lastPressPosition.y };
			const Rect moved = { grab.x + delta.x, grab.y + delta.y, grab.w, grab.h };
			window.rect = active == titleId
				? KeepReachable(moved, context.GetReachableArea(moved), titleHeight)
				: Resize(grab, static_cast<int>(context.GetActiveValue()), delta, minSize, context.GetReachableArea(grab).y);
		}
		window.rect = { pixels.Snap(window.rect.x), pixels.Snap(window.rect.y), std::max(pixels.Snap(window.rect.w), minSize.x), std::max(pixels.Snap(window.rect.h), minSize.y) };

		// 앱의 창이 작아져서 당겨진 것은 저장하지 않는다. 다시 커지면 원래 자리로 돌아간다.
		rect = KeepReachable(window.rect, context.GetReachableArea(window.rect), titleHeight);
		if (window.docked)
			rect = place ? *place : !window.shown.IsEmpty() ? window.shown : rect;    // 자리가 없는 동안 크기를 바꾸지 않아야 스크롤 위치가 남는다
		if (rect != window.shown)
			context.contentMoved = true;
		window.shown = rect;
		window.detached = !window.docked && context.NeedsDetaching(id, rect);
		window.drawList.SetFullClip(window.detached ? rect : context.GetDisplayRect());
		window.hitRect = window.hidden ? Rect{} : resizable && !window.detached ? Expand(rect, ResizeOutside) : rect;

		context.BeginLayout(_title, rect,
		{
			.direction = Direction::Column,
			.padding = Padding::All(theme.borderThickness),
			.style = { .background = theme.panel, .border = theme.border, .borderThickness = theme.borderThickness, .rounding = theme.rounding },
		});
		if (window.behindTab)
			const BoxScope space(context, { .width = Size::Grow(), .height = Size::Fixed(titleHeight) });    // 보일 때와 내용의 자리가 같다
		else if (isTabbed)
			AddTabBar(titleHeight, _desc.open);
		else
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
		context.SetBoxDrawing([color, rounding](DrawList& _draw, const Rect& _rect) { DrawTitleBackground(_draw, _rect, color, rounding, true); });
		{
			const BoxScope title(context, { .width = Size::Grow(), .padding = { theme.paddingX + 4.0f, 0.0f, 0.0f, 0.0f }, .style = { .clip = true } });
			Text(context, GetVisiblePart(_title), active ? theme.text : theme.textDim);
		}
		if (_open != nullptr)
			AddCloseButton(_height, *_open);
	}

	// 맨 앞의 창이 같은 칸에 있는 다른 창의 탭까지 그린다
	void WindowScope::AddTabBar(float _height, bool* _open)
	{
		const Theme& theme = context.GetTheme();
		const bool active = context.GetActiveWindow() == id;
		const float rounding = std::max(0.0f, theme.rounding - theme.borderThickness);
		const float padding = context.GetPixelGrid().SnapLength(theme.paddingX + 4.0f);    // 제목 줄의 글자와 같은 자리에서 시작한다

		const BoxScope bar(context, { .width = Size::Grow(), .height = Size::Fixed(_height), .alignY = Align::Center });
		context.SetBoxDrawing([color = theme.titleBar, rounding](DrawList& _draw, const Rect& _rect) { DrawTitleBackground(_draw, _rect, color, rounding, true); });
		{
			const BoxScope row(context, { .width = Size::Grow(), .height = Size::Grow() });
			bool isFirst = true;
			for (const WidgetId tab : context.dock->GetTabs(id))
			{
				const WidgetId tabId = GetTitleId(tab);
				const ButtonState state = context.ButtonBehavior(tabId);
				if (context.GetActiveId() == tabId && context.GetInput().IsPressed(MouseButton::Left))
				{
					context.BeginWindowMove(tab, context.GetLayoutRect(tabId).value_or(LayoutRect{}).rect);
					context.RaiseWindow(tab);    // 다음 프레임부터 앞에 나온다
				}

				// 제목의 폭까지만 커지고, 모자라면 함께 줄어든다
				const std::string& title = context.windows.at(tab).title;
				Font* font = context.GetDefaultFont();
				const float width = (font != nullptr ? font->MeasureText(title).x : 0.0f) + padding * 2.0f;
				const BoxScope box(context,
				{
					.width = Size::Grow(1.0f, 0.0f, width),
					.height = Size::Grow(),
					.padding = Padding::Symmetric(padding, 0.0f),
					.alignY = Align::Center,
					.style = { .clip = true },
				}, tabId);
				if (tab == id)
				{
					const Color color = active ? theme.titleBarActive : theme.panel;
					context.SetBoxDrawing([color, corner = isFirst ? rounding : 0.0f](DrawList& _draw, const Rect& _rect) { DrawTitleBackground(_draw, _rect, color, corner, false); });
				}
				Text(context, title, tab == id || state.hovered || state.held ? theme.text : theme.textDim);
				isFirst = false;
			}
		}
		if (_open != nullptr)
			AddCloseButton(_height, *_open);
	}

	void WindowScope::AddCloseButton(float _height, bool& _open)
	{
		const Theme& theme = context.GetTheme();
		constexpr float Margin = 4.0f;
		const WidgetId closeId = HashId("##Close", id);
		const ButtonState state = context.ButtonBehavior(closeId);
		if (state.clicked)
			_open = false;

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

		// OS 창은 바깥쪽의 마우스를 받지 못하므로 띠를 모두 안쪽에 둔다
		const bool detached = context.windows.at(id).detached;
		const float outside = detached ? 0.0f : ResizeOutside;
		const float inside = detached ? ResizeOutside : ResizeInside;
		const int edges = resizing ? static_cast<int>(context.GetActiveValue()) : GetEdges(rect, outside, inside, input.mousePosition);
		const ButtonState state = context.ButtonBehavior(resizeId, edges != 0 ? Expand(rect, outside) : Rect{});
		if (!resizing && context.GetActiveId() == resizeId)
		{
			context.GetActiveValue() = edges;
			context.windowGrab = rect;
		}
		if (state.hovered || state.held)
			context.SetMouseCursor(GetCursor(edges));
	}
}
