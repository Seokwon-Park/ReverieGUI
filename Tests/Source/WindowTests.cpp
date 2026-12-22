#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "ReverieGUI/ReverieGUI.h"
#include "TestFramework.h"

using namespace Reverie;

namespace
{
	// 글꼴이 없어서 제목 줄과 버튼의 높이는 12다. 테두리가 1, 여백이 12라서 창의 내용은 왼쪽 위에서 (13, 25)에 시작한다.
	struct Desk
	{
		Context               context;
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

	// 버튼이 하나씩 있는 창 두 개. B가 나중에 나타나서 앞에 있다.
	struct TwoWindows : Desk
	{
		WidgetId a = InvalidWidgetId;
		WidgetId b = InvalidWidgetId;
		bool     showB = true;
		int      clicksA = 0;
		int      clicksB = 0;
		int      clicksBack = 0;

		TwoWindows()
		{
			draw = [this]
			{
				clicksBack += Button(context, "Back", context.GetDisplayRect());
				a = context.GetId("A");
				b = context.GetId("B");
				{
					const WindowScope window(context, "A", { .rect = { 100, 100, 200, 150 } });
					clicksA += Button(context, "Hit", Size::Grow());
				}
				if (showB)
				{
					const WindowScope window(context, "B", { .rect = { 150, 110, 200, 150 }, .open = &showB });
					clicksB += Button(context, "Hit", Size::Grow());
				}
			};
			Frame();
			Frame();
		}
	};
}

TEST(Window, LaysOutContents)
{
	Desk desk;
	WidgetId box = InvalidWidgetId;
	WidgetId window = InvalidWidgetId;
	desk.draw = [&]
	{
		window = desk.context.GetId("A");
		const WindowScope scope(desk.context, "A", { .rect = { 100, 100, 200, 150 } });
		box = desk.context.GetId("Box");
		const BoxScope content(desk.context, { .width = Size::Grow(), .height = Size::Grow() }, box);
	};
	desk.Frame();
	CHECK((desk.Shown(window) == Rect{ 100, 100, 200, 150 }));
	CHECK((desk.Shown(box) == Rect{ 113, 125, 174, 112 }));
}

TEST(Window, FrontWindowTakesClicksUntilOtherIsRaised)
{
	TwoWindows desk;
	CHECK(desk.context.GetActiveWindow() == desk.b);
	desk.Click(200, 130);                   // A의 버튼이지만 B의 빈 곳이 덮고 있다
	CHECK(desk.clicksA == 0 && desk.clicksB == 0 && desk.clicksBack == 0);
	desk.Click(200, 140);
	CHECK(desk.clicksB == 1);

	desk.Click(120, 180);                   // B 밖으로 나온 A의 빈 곳을 누르면 A가 앞으로 온다
	CHECK(desk.context.GetActiveWindow() == desk.a);
	desk.Click(200, 130);
	CHECK(desk.clicksA == 1);
	desk.Click(200, 140);
	CHECK(desk.clicksB == 1 && desk.clicksBack == 0);

	desk.Click(600, 500);
	CHECK(desk.clicksBack == 1 && desk.context.GetActiveWindow() == InvalidWidgetId);
}

TEST(Window, DrawOrderFollowsFront)
{
	TwoWindows desk;
	const auto lists = [&] { return desk.context.GetDrawData().lists; };
	const auto left = [&](std::size_t _list)
	{
		float x = 1000.0f;
		for (const Vertex& vertex : lists()[_list]->GetVertices())
			x = std::min(x, vertex.position.x);
		return x;
	};
	REQUIRE(lists().size() == 3);
	CHECK(left(0) == 0.0f && left(1) == 100.0f && left(2) == 150.0f);

	std::size_t vertices = 0;
	for (const DrawList* list : lists())
		vertices += list->GetVertices().size();
	CHECK(desk.context.GetDrawData().totalVertices == vertices);

	desk.Press(120, 180);                   // 누른 그 프레임에 바로 앞에 그린다
	CHECK(left(1) == 150.0f && left(2) == 100.0f);
	desk.context.RaiseWindow(desk.b);
	desk.Frame();
	CHECK(left(2) == 150.0f);
}

TEST(Window, DraggingTitleMovesInTheSameFrame)
{
	TwoWindows desk;
	desk.Drag({ 160, 115 }, { 260, 215 });
	CHECK((desk.Shown(desk.b) == Rect{ 250, 210, 200, 150 }));
	desk.context.AddMousePosition({ 160, 115 });    // 돌아오면 정확히 제자리다
	desk.Frame();
	CHECK((desk.Shown(desk.b) == Rect{ 150, 110, 200, 150 }));

	// 제목 줄은 언제나 화면 안에 남고, 되돌아오면 바로 마우스를 따라온다
	desk.context.AddMousePosition({ -900, -900 });
	desk.Frame();
	CHECK((desk.Shown(desk.b) == Rect{ -176, 0, 200, 150 }));
	desk.context.AddMousePosition({ 1900, 1900 });
	desk.Frame();
	CHECK((desk.Shown(desk.b) == Rect{ 776, 588, 200, 150 }));
	desk.context.AddMousePosition({ 260, 215 });
	desk.Frame();
	desk.Release();
	desk.Move(400, 400);
	CHECK((desk.context.GetWindowRect(desk.b) == Rect{ 250, 210, 200, 150 }));
	CHECK(desk.clicksA + desk.clicksB + desk.clicksBack == 0);
}

TEST(Window, DraggingBodyDoesNotMove)
{
	TwoWindows desk;
	desk.Drag({ 200, 200 }, { 300, 300 });
	CHECK((desk.Shown(desk.b) == Rect{ 150, 110, 200, 150 }));
}

TEST(Window, ResizingEdges)
{
	const auto resize = [](Vec2 _from, Vec2 _to)
	{
		TwoWindows desk;                    // B는 (150, 110)부터 (350, 260)까지다. 최소 크기는 160, 100
		desk.Drag(_from, _to);
		return desk.Shown(desk.b);
	};
	CHECK((resize({ 352, 200 }, { 402, 300 }) == Rect{ 150, 110, 250, 150 }));    // 오른쪽
	CHECK((resize({ 148, 200 }, { 138, 300 }) == Rect{ 140, 110, 210, 150 }));    // 왼쪽
	CHECK((resize({ 250, 262 }, { 250, 292 }) == Rect{ 150, 110, 200, 180 }));    // 아래
	CHECK((resize({ 250, 108 }, { 250, 98 }) == Rect{ 150, 100, 200, 160 }));     // 위
	CHECK((resize({ 351, 261 }, { 361, 281 }) == Rect{ 150, 110, 210, 170 }));    // 모서리
	CHECK((resize({ 340, 261 }, { 350, 281 }) == Rect{ 150, 110, 210, 170 }));    // 모서리에 가까운 아래쪽 변
	CHECK((resize({ 148, 108 }, { 138, 98 }) == Rect{ 140, 100, 210, 160 }));

	// 최소 크기에서 멈추고 반대쪽 변은 움직이지 않는다
	CHECK((resize({ 352, 200 }, { 100, 200 }) == Rect{ 150, 110, 160, 150 }));
	CHECK((resize({ 148, 108 }, { 700, 500 }) == Rect{ 190, 160, 160, 100 }));
	CHECK((resize({ 250, 108 }, { 250, -300 }) == Rect{ 150, 0, 200, 260 }));     // 화면 위로는 나가지 않는다
}

TEST(Window, CursorShowsWhatDraggingDoes)
{
	TwoWindows desk;
	const auto cursorAt = [&](float _x, float _y)
	{
		desk.Move(_x, _y);
		return desk.context.GetMouseCursor();
	};
	CHECK(cursorAt(352, 200) == MouseCursor::ResizeHorizontal);
	CHECK(cursorAt(250, 262) == MouseCursor::ResizeVertical);
	CHECK(cursorAt(351, 261) == MouseCursor::ResizeDiagonalDown);
	CHECK(cursorAt(148, 108) == MouseCursor::ResizeDiagonalDown);
	CHECK(cursorAt(351, 108) == MouseCursor::ResizeDiagonalUp);
	CHECK(cursorAt(148, 261) == MouseCursor::ResizeDiagonalUp);
	CHECK(cursorAt(250, 200) == MouseCursor::Arrow);
	CHECK(cursorAt(300, 180) == MouseCursor::Arrow);    // A의 오른쪽 변이지만 B가 덮고 있다
	desk.Drag({ 352, 200 }, { 100, 400 });              // 끄는 동안에는 벗어나도 유지된다
	CHECK(desk.context.GetMouseCursor() == MouseCursor::ResizeHorizontal);
}

TEST(Window, FixedWindowHasNoResizeBand)
{
	Desk desk;
	int clicks = 0;
	WidgetId id = InvalidWidgetId;
	desk.draw = [&]
	{
		clicks += Button(desk.context, "Back", desk.context.GetDisplayRect());
		id = desk.context.GetId("A");
		const WindowScope window(desk.context, "A", { .rect = { 100, 100, 200, 150 }, .resizable = false });
	};
	desk.Frame();
	desk.Click(302, 180);
	CHECK(clicks == 1);
	desk.Drag({ 299, 180 }, { 350, 180 });
	CHECK((desk.Shown(id) == Rect{ 100, 100, 200, 150 }));
}

TEST(Window, CloseButtonAndReopen)
{
	TwoWindows desk;
	desk.Drag({ 160, 115 }, { 260, 215 });
	desk.Release();
	desk.Click(120, 180);                   // A를 앞으로
	desk.Click(250 + 200 - 1 - 4 - 2, 210 + 1 + 6);
	CHECK(!desk.showB);
	CHECK(desk.context.GetDrawData().lists.size() == 2);
	CHECK(desk.context.GetActiveWindow() == InvalidWidgetId);
	desk.Click(400, 300);                   // 닫힌 창은 클릭을 막지 않는다
	CHECK(desk.clicksBack == 1);

	desk.showB = true;                      // 있던 자리에, 맨 앞에 열린다
	desk.Frame();
	CHECK((desk.Shown(desk.b) == Rect{ 250, 210, 200, 150 }));
	CHECK(desk.context.GetActiveWindow() == desk.b);
}

TEST(Window, ClickRightAfterOpeningGoesToNewWindow)
{
	Desk desk;
	bool open = false;
	int behind = 0;
	int inside = 0;
	desk.draw = [&]
	{
		if (Button(desk.context, "Open", desk.context.GetDisplayRect()))
		{
			++behind;
			open = true;
		}
		if (open)
		{
			const WindowScope window(desk.context, "A", { .rect = { 100, 100, 200, 150 } });
			inside += Button(desk.context, "Hit", Size::Grow());
		}
	};
	desk.Move(200, 130);
	for (int i = 0; i < 2; ++i)             // 두 번 누른 것이 한꺼번에 들어온다
	{
		desk.context.AddMouseButton(MouseButton::Left, true);
		desk.context.AddMouseButton(MouseButton::Left, false);
	}
	for (int i = 0; i < 10; ++i)
		desk.Frame();
	CHECK(behind == 1 && inside == 1);
}

TEST(Window, ClickRightAfterClosing)
{
	const auto addClick = [](TwoWindows& _desk)
	{
		_desk.context.AddMouseButton(MouseButton::Left, true);
		_desk.context.AddMouseButton(MouseButton::Left, false);
	};
	const auto runFrames = [](TwoWindows& _desk)
	{
		for (int i = 0; i < 10; ++i)
			_desk.Frame();
	};

	// 창이 사라진 화면을 본 뒤의 클릭은 바로 다음 프레임이어도 뒤에 있던 바탕의 버튼으로 간다
	TwoWindows desk;
	desk.Move(343, 117);                    // B의 닫기 버튼
	addClick(desk);
	while (desk.showB)
		desk.Frame();
	desk.Frame();
	addClick(desk);
	runFrames(desk);
	CHECK(desk.clicksBack == 1);

	// 창이 아직 보일 때 누른 것은 버린다. 닫기 버튼을 두 번 눌러도 뒤의 버튼은 눌리지 않는다
	TwoWindows twice;
	twice.Move(343, 117);
	addClick(twice);
	addClick(twice);
	runFrames(twice);
	CHECK(!twice.showB && twice.clicksBack == 0);
}

TEST(Window, WheelStaysInFrontWindow)
{
	Desk desk;
	WidgetId back = InvalidWidgetId;
	WidgetId body = InvalidWidgetId;
	int rows = 20;
	desk.draw = [&]
	{
		desk.context.BeginLayout("Back", desk.context.GetDisplayRect());
		{
			back = desk.context.GetId("List");
			const ScrollScope list(desk.context, "List");
			const BoxScope tall(desk.context, { .height = Size::Fixed(5000) });
		}
		desk.context.EndLayout();

		const WindowScope window(desk.context, "A", { .rect = { 100, 100, 200, 150 } });
		for (int i = 0; i < rows; ++i)
			const BoxScope row(desk.context, { .height = Size::Fixed(30) });
	};
	desk.Frame();
	desk.context.PushId("A");
	body = desk.context.GetId("##Body");
	desk.context.PopId();

	desk.Move(200, 180);
	desk.context.AddMouseWheel(-1);
	desk.Frame();
	CHECK(desk.context.GetScroll(body) == 60.0f && desk.context.GetScroll(back) == 0.0f);
	rows = 1;                               // 넘치지 않는 창도 뒤로 넘기지 않는다
	desk.Frame();
	desk.context.AddMouseWheel(-1);
	desk.Frame();
	CHECK(desk.context.GetScroll(back) == 0.0f);
	desk.Move(600, 500);
	desk.context.AddMouseWheel(-1);
	desk.Frame();
	CHECK(desk.context.GetScroll(back) == 60.0f);
}

TEST(Window, TabStaysInWindow)
{
	Desk desk;
	desk.draw = [&]
	{
		(void)desk.context.FocusBehavior(1);
		{
			const WindowScope window(desk.context, "A");
			(void)desk.context.FocusBehavior(2);
			(void)desk.context.FocusBehavior(3);
		}
		(void)desk.context.FocusBehavior(4);
	};
	const auto tab = [&](WidgetId _from, bool _shift = false)
	{
		desk.context.SetFocus(_from);
		desk.context.AddKey(Key::Tab, { .shift = _shift });
		desk.Frame();
		return desk.context.GetFocusId();
	};
	CHECK(tab(2) == 3 && tab(3) == 2);
	CHECK(tab(2, true) == 3 && tab(3, true) == 2);
	CHECK(tab(1) == 4 && tab(4) == 1);
}

TEST(Window, RectCanBeRestoredAndSurvivesSmallDisplay)
{
	TwoWindows desk;
	Desk fresh;
	WidgetId id = fresh.context.GetId("A");
	fresh.draw = [&] { const WindowScope window(fresh.context, "A"); };
	CHECK(!fresh.context.GetWindowRect(id));
	fresh.context.SetWindowRect(id, { 500, 400, 250, 180 });    // 열기 전에 정한다
	fresh.Frame();
	CHECK((fresh.Shown(id) == Rect{ 500, 400, 250, 180 }));

	fresh.display = { 300, 200 };           // 앱의 창이 작아지면 당겨 보이고
	fresh.Frame();
	CHECK((fresh.Shown(id) == Rect{ 276, 188, 250, 180 }));
	fresh.display = { 0, 0 };
	fresh.Frame();
	CHECK((fresh.context.GetWindowRect(id) == Rect{ 500, 400, 250, 180 }));
	fresh.display = { 800, 600 };           // 커지면 제자리로 돌아간다
	fresh.Frame();
	CHECK((fresh.Shown(id) == Rect{ 500, 400, 250, 180 }));
}

TEST(Window, DrawListAndExplicitWidgetsBelongToWindow)
{
	Desk desk;
	int front = 0;
	const DrawList* outside = nullptr;
	const DrawList* inside = nullptr;
	desk.draw = [&]
	{
		outside = &desk.context.GetDrawList();
		const WindowScope window(desk.context, "A", { .rect = { 100, 100, 200, 150 } });
		inside = &desk.context.GetDrawList();
		front += Button(desk.context, "Fixed", Rect{ 150, 180, 40, 20 });
	};
	desk.Frame();
	CHECK(outside != inside);
	CHECK(desk.context.GetDrawData().lists == std::vector<const DrawList*>{ inside });
	desk.Click(160, 190);
	CHECK(front == 1);
}
