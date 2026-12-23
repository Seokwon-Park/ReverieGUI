#pragma once
#include <functional>

#include "ReverieGUI/ReverieGUI.h"
#include "TestContext.h"

namespace Reverie::Test
{
	// 화면 전체를 다시 그리는 함수 하나를 두고 마우스를 흉내 낸다. 글꼴은 없다.
	struct Desk
	{
		TestContext           context;
		Vec2                  display = { 800, 600 };
		std::function<void()> draw;

		void Frame()
		{
			context.BeginFrame(0.0f, display);
			draw();
			context.EndFrame();
		}

		void Move(float _x, float _y)
		{
			context.AddMousePosition({ _x, _y });
			Frame();
			Frame();
		}

		void Press(float _x, float _y)
		{
			Move(_x, _y);
			context.AddMouseButton(MouseButton::Left, true);
			Frame();
		}

		void Release()
		{
			context.AddMouseButton(MouseButton::Left, false);
			Frame();
		}

		void Click(float _x, float _y)
		{
			Press(_x, _y);
			Release();
			Frame();
		}

		// 끄는 동안의 마지막 프레임까지 처리한다. 떼지는 않는다
		void Drag(Vec2 _from, Vec2 _to)
		{
			Press(_from.x, _from.y);
			context.AddMousePosition(_to);
			Frame();
		}

		Rect Shown(WidgetId _id) const { return context.GetLayoutRect(_id).value_or(LayoutRect{}).rect; }
	};
}
