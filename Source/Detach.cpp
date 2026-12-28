#include "ReverieGUI/Context.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "DockTree.h"
#include "FontAtlas.h"
#include "LayoutTree.h"
#include "TextEditor.h"
#include "ReverieGUI/Core.h"
#include "WidgetStyle.h"

// 앱의 창 밖으로 나간 창을 별도의 OS 창에 그리는 규칙.
// 좌표는 어디에 있든 앱의 창 기준 하나만 쓴다. 그래서 위젯과 입력은 자기가 어느 OS 창에 있는지 모른다.
namespace Reverie
{
	namespace
	{
		// 끝에 딱 맞춘 것이 배율을 나누며 생긴 오차 때문에 밖으로 나간 것이 되지 않게 한다
		bool IsInside(const Rect& _rect, const Rect& _area)
		{
			constexpr float Tolerance = 0.01f;
			return _rect.x >= _area.x - Tolerance && _rect.y >= _area.y - Tolerance
				&& _rect.Right() <= _area.Right() + Tolerance && _rect.Bottom() <= _area.Bottom() + Tolerance;
		}

		bool Overlaps(const Rect& _a, const Rect& _b) { return !_a.Intersect(_b).IsEmpty(); }

		float GetDistanceSquared(const Rect& _rect, Vec2 _point)
		{
			const float x = std::max({ _rect.x - _point.x, 0.0f, _point.x - _rect.Right() });
			const float y = std::max({ _rect.y - _point.y, 0.0f, _point.y - _rect.Bottom() });
			return x * x + y * y;
		}
	}

	void Context::SetDesktop(Vec2 _origin, std::span<const Rect> _screens)
	{
		RV_ASSERT(!inFrame && "프레임 밖에서 부른다");

		if (const Vec2 moved = { (desktopOrigin.x - _origin.x) / pixels.scale, (desktopOrigin.y - _origin.y) / pixels.scale }; !screens.empty() && moved != Vec2{})
		{
			for (auto& [id, window] : windows)
			{
				if (!window.detached)
					continue;
				for (Rect* rect : { &window.rect, &window.shown, &window.hitRect })
				{
					rect->x += moved.x;
					rect->y += moved.y;
				}
			}
			CloseAllPopups();
			contentMoved = true;
		}

		desktopOrigin = _origin;
		screens.assign(_screens.begin(), _screens.end());
		for (Rect& screen : screens)
		{
			screen.x -= _origin.x;
			screen.y -= _origin.y;
			screen = pixels.FromPixels(screen);
		}
	}

	std::span<const DetachedWindow> Context::GetDetachedWindows() const
	{
		RV_ASSERT(!inFrame && "EndFrame 뒤에 불러야 한다");
		return detachedWindows;
	}

	Rect Context::GetScreenAt(Vec2 _position) const
	{
		Rect nearest = GetDisplayRect();
		float distance = std::numeric_limits<float>::infinity();
		for (const Rect& screen : screens)
		{
			if (const float current = GetDistanceSquared(screen, _position); current < distance)
			{
				distance = current;
				nearest = screen;
			}
		}
		return nearest;
	}

	Rect Context::GetReachableArea(const Rect& _window) const
	{
		if (screens.empty())
			return windowArea;
		return GetScreenAt({ _window.x + _window.w * 0.5f, _window.y + GetControlHeight(*this) * 0.5f });    // 제목 줄의 가운데
	}

	// 앱의 창에서 연 것은 되도록 그 안에 둔다. OS 창을 새로 띄우지 않아도 된다
	Rect Context::GetFloatingArea(Vec2 _anchor) const
	{
		const bool detached = currentWindow != InvalidWidgetId && windows.at(currentWindow).detached;
		return detached ? GetScreenAt(_anchor) : GetDisplayRect();
	}

	bool Context::IsMovingOverDock() const
	{
		if (movingWindow == InvalidWidgetId || !input.mouseInside || dockFrame + 1 < frameCount || !dock->GetSpace().Contains(input.mousePosition))
			return false;
		return std::ranges::none_of(windows, [this](const auto& _entry)
		{
			const auto& [id, window] = _entry;
			return id != movingWindow && window.detached && window.lastFrame + 1 >= frameCount && window.shown.Contains(input.mousePosition);
		});
	}

	bool Context::NeedsDetaching(WidgetId _id, const Rect& _rect) const
	{
		const Rect display = GetDisplayRect();
		const WindowState& self = windows.at(_id);
		if (screens.empty())
			return false;
		if (display.IsEmpty())
			return self.detached;    // 최소화된 동안에는 그대로 둔다

		// OS 창은 언제나 앱의 창보다 앞에 있으므로, 붙일 곳의 표시가 보이도록 놓기 전까지는 앱의 창에 그린다
		if (_id == movingWindow && activeId != InvalidWidgetId && dragging && input.IsDown(MouseButton::Left) && IsMovingOverDock())
			return false;
		if (!IsInside(_rect, display))
			return true;

		// 앞에 나와 있는 OS 창과 겹치면 그 뒤에 가려진다.
		// 창끼리는 밖으로 나간 것만 따진다. 그러지 않으면 안에 있는 둘이 서로 때문에 나와 있을 수 있다.
		return std::ranges::any_of(windows, [&](const auto& _entry)
		{
			const auto& [id, window] = _entry;
			return id != _id && window.detached && window.lastFrame + 1 >= frameCount && Overlaps(window.shown, _rect)
				&& id != TooltipId && id != DragLabelId && (!self.placed || (window.placed && !IsInside(window.shown, display)));
		});
	}
}
