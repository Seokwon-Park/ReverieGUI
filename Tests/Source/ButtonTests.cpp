#include "ReverieGUI/ReverieGUI.h"
#include "TestContext.h"
#include "TestFramework.h"

using namespace Reverie;

namespace
{
	constexpr Vec2 Screen = { 800, 600 };
	constexpr Rect ButtonRect = { 20, 20, 100, 30 };
	constexpr Vec2 Inside = { 50, 30 };
	constexpr Vec2 Outside = { 400, 400 };

	// 버튼 하나만 있는 화면의 한 프레임
	ButtonState Frame(Context& _context)
	{
		_context.BeginFrame(0.0f, Screen);
		const ButtonState state = _context.ButtonBehavior(_context.GetId("Button"), ButtonRect);
		_context.EndFrame();
		return state;
	}

	int CountClicks(Context& _context, int _frames)
	{
		int clicks = 0;
		for (int i = 0; i < _frames; ++i)
			clicks += Frame(_context).clicked;
		return clicks;
	}
}

TEST(Button, ClickIsReportedOnce)
{
	Test::TestContext context;
	context.AddMousePosition(Inside);
	Frame(context);
	CHECK(Frame(context).hovered);

	context.AddMouseButton(MouseButton::Left, true);
	ButtonState state = Frame(context);
	CHECK(state.held && state.hovered && !state.clicked);

	context.AddMouseButton(MouseButton::Left, false);
	state = Frame(context);
	CHECK(state.clicked && !state.held);
	CHECK(CountClicks(context, 5) == 0);
	CHECK(context.GetActiveId() == InvalidWidgetId);
}

TEST(Button, AllEventsInOneFrameStillClick)
{
	// 느린 프레임에서는 이동, 누름, 뗌이 한꺼번에 쌓인다. 하나도 잃으면 안 된다.
	Test::TestContext context;
	context.AddMousePosition(Inside);
	context.AddMouseButton(MouseButton::Left, true);
	context.AddMouseButton(MouseButton::Left, false);
	CHECK(CountClicks(context, 6) == 1);
}

TEST(Button, QueuedDoubleClickGivesTwoClicks)
{
	Test::TestContext context;
	context.AddMousePosition(Inside);
	for (int i = 0; i < 2; ++i)
	{
		context.AddMouseButton(MouseButton::Left, true);
		context.AddMouseButton(MouseButton::Left, false);
	}
	CHECK(CountClicks(context, 10) == 2);
}

TEST(Button, PressUsesPositionAtPressTime)
{
	// 누른 직후 빠르게 밖으로 나가 뗐다. 누른 곳은 버튼이지만 뗀 곳이 밖이라 클릭이 아니다.
	Test::TestContext context;
	context.AddMousePosition(Inside);
	context.AddMouseButton(MouseButton::Left, true);
	context.AddMousePosition(Outside);
	context.AddMouseButton(MouseButton::Left, false);
	bool wasHeld = false;
	int clicks = 0;
	for (int i = 0; i < 6; ++i)
	{
		const ButtonState state = Frame(context);
		wasHeld |= state.held;
		clicks += state.clicked;
	}
	CHECK(wasHeld);
	CHECK(clicks == 0);
}

TEST(Button, LeavingWhileHeldKeepsHoldAndReturningClicks)
{
	Test::TestContext context;
	context.AddMousePosition(Inside);
	Frame(context);
	context.AddMouseButton(MouseButton::Left, true);
	Frame(context);

	context.AddMousePosition(Outside);
	Frame(context);
	ButtonState state = Frame(context);
	CHECK(state.held && !state.hovered);

	context.AddMousePosition(Inside);
	Frame(context);
	state = Frame(context);
	CHECK(state.held && state.hovered);
	context.AddMouseButton(MouseButton::Left, false);
	CHECK(CountClicks(context, 3) == 1);
}

TEST(Button, DragFromOutsideDoesNothing)
{
	Test::TestContext context;
	context.AddMousePosition(Outside);
	Frame(context);
	context.AddMouseButton(MouseButton::Left, true);
	Frame(context);
	context.AddMousePosition(Inside);
	Frame(context);
	const ButtonState state = Frame(context);
	CHECK(!state.hovered && !state.held);
	context.AddMouseButton(MouseButton::Left, false);
	CHECK(CountClicks(context, 3) == 0);
	CHECK(Frame(context).hovered);    // 뗀 뒤에는 다시 반응한다
}

TEST(Button, CancelIsNotAClick)
{
	Test::TestContext context;
	context.AddMousePosition(Inside);
	Frame(context);
	context.AddMouseButton(MouseButton::Left, true);
	Frame(context);
	context.AddMouseCancel();
	context.AddMouseButton(MouseButton::Left, false);    // 뒤늦게 온 뗌
	CHECK(CountClicks(context, 4) == 0);
	CHECK(!context.GetInput().IsDown(MouseButton::Left));
	CHECK(context.GetActiveId() == InvalidWidgetId);
}

TEST(Button, OtherButtonsAreIgnored)
{
	Test::TestContext context;
	context.AddMousePosition(Inside);
	Frame(context);
	context.AddMouseButton(MouseButton::Right, true);
	CHECK(!Frame(context).held);
	context.AddMouseButton(MouseButton::Right, false);
	CHECK(CountClicks(context, 3) == 0);
}

TEST(Button, OnlyTopmostOfOverlappingWidgetsReacts)
{
	Test::TestContext context;
	int lowerClicks = 0;
	int upperClicks = 0;
	bool bothHovered = false;
	const auto frame = [&]
	{
		context.BeginFrame(0.0f, Screen);
		const ButtonState lower = context.ButtonBehavior(context.GetId("Lower"), { 0, 0, 100, 100 });
		const ButtonState upper = context.ButtonBehavior(context.GetId("Upper"), { 50, 50, 100, 100 });
		context.EndFrame();
		lowerClicks += lower.clicked;
		upperClicks += upper.clicked;
		bothHovered |= lower.hovered && upper.hovered;
	};
	context.AddMousePosition({ 75, 75 });
	context.AddMouseButton(MouseButton::Left, true);
	context.AddMouseButton(MouseButton::Left, false);
	for (int i = 0; i < 6; ++i)
		frame();
	CHECK(lowerClicks == 0);
	CHECK(upperClicks == 1);
	CHECK(!bothHovered);
}

TEST(Button, ClippedPartIsNotClickable)
{
	Test::TestContext context;
	int clicks = 0;
	const auto run = [&](Vec2 _position)
	{
		context.AddMousePosition(_position);
		context.AddMouseButton(MouseButton::Left, true);
		context.AddMouseButton(MouseButton::Left, false);
		for (int i = 0; i < 5; ++i)
		{
			context.BeginFrame(0.0f, Screen);
			context.GetDrawList().PushClipRect({ 0, 0, 60, 600 });
			clicks += context.ButtonBehavior(context.GetId("Button"), ButtonRect).clicked;
			context.GetDrawList().PopClipRect();
			context.EndFrame();
		}
	};
	run({ 90, 30 });
	CHECK(clicks == 0);
	run({ 50, 30 });
	CHECK(clicks == 1);
}

TEST(Button, DisappearingWhileHeldReleasesIt)
{
	Test::TestContext context;
	context.AddMousePosition(Inside);
	Frame(context);
	context.AddMouseButton(MouseButton::Left, true);
	Frame(context);
	CHECK(context.GetActiveId() != InvalidWidgetId);

	context.BeginFrame(0.0f, Screen);    // 버튼을 부르지 않는다
	context.EndFrame();
	CHECK(context.GetActiveId() == InvalidWidgetId);

	CHECK(!Frame(context).held);         // 다시 나타나도 새로 눌러야 한다
	context.AddMouseButton(MouseButton::Left, false);
	CHECK(CountClicks(context, 3) == 0);
}

TEST(Button, MouseLeaveClearsHover)
{
	Test::TestContext context;
	context.AddMousePosition(Inside);
	Frame(context);
	CHECK(Frame(context).hovered);
	context.AddMouseLeave();
	CHECK(!Frame(context).hovered);
	CHECK(context.GetHoveredId() == InvalidWidgetId);
}

TEST(Button, WidgetDrawsAndReturnsClick)
{
	Test::TestContext context;
	context.AddMousePosition(Inside);
	context.AddMouseButton(MouseButton::Left, true);
	context.AddMouseButton(MouseButton::Left, false);
	int clicks = 0;
	Color normal;
	Color held;
	for (int i = 0; i < 6; ++i)
	{
		context.BeginFrame(0.0f, Screen);
		clicks += Button(context, "Save", ButtonRect);
		const Color color = context.GetDrawList().GetVertices()[0].color;
		if (i == 0)
			normal = color;
		if (context.GetInput().IsDown(MouseButton::Left))
			held = color;
		context.EndFrame();
	}
	CHECK(clicks == 1);
	CHECK(!(normal == held));
}

TEST(WidgetId, LabelRules)
{
	Test::TestContext context;
	CHECK(context.GetId("Save") == context.GetId("Save"));
	CHECK(context.GetId("Save") != context.GetId("Save##Menu"));
	CHECK(context.GetId("Count 1###Counter") == context.GetId("Count 2###Counter"));
	CHECK(context.GetId("") != InvalidWidgetId);
}

TEST(WidgetId, ScopesSeparateSameLabels)
{
	Test::TestContext context;
	context.BeginFrame(0.0f, Screen);
	const WidgetId root = context.GetId("X");
	context.PushId("Position");
	const WidgetId position = context.GetId("X");
	context.PopId();
	context.PushId(0);
	const WidgetId first = context.GetId("X");
	context.PopId();
	context.PushId(1);
	const WidgetId second = context.GetId("X");
	context.PopId();
	context.EndFrame();
	CHECK(root != position && first != second && first != root && position != first);
}
