#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "ReverieGUI/ReverieGUI.h"
#include "TestDesk.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::Desk;

namespace
{
	// 위쪽 24픽셀은 메뉴 바의 자리이고, 창을 붙이는 곳은 (0, 24, 404, 304)다. 칸 사이는 4픽셀이다.
	struct DockDesk : Desk
	{
		struct Item
		{
			std::string title;
			bool        open = true;
			Vec2        minSize = { 40, 40 };
			int         clicks = 0;
		};

		std::vector<Item> items = { { "A" }, { "B" }, { "C" } };
		bool              useSpace = true;

		DockDesk()
		{
			display = { 404, 328 };
			draw = [this]
			{
				context.BeginLayout("Main", context.GetDisplayRect(), { .direction = Direction::Column });
				{
					const BoxScope bar(context, { .width = Size::Grow(), .height = Size::Fixed(24) });
				}
				if (useSpace)
					DockSpace(context);
				context.EndLayout();
				for (Item& item : items)
				{
					if (!item.open)
						continue;
					const WindowScope window(context, item.title, { .rect = { 100, 60, 120, 80 }, .minSize = item.minSize, .padding = {} });
					item.clicks += Button(context, "Hit", Size::Grow());
				}
			};
		}

		// A | (B 위, C 아래)
		void DockAll()
		{
			context.SetDockLayout(DockNode::Row({ DockNode::Window("A"), DockNode::Column({ DockNode::Window("B"), DockNode::Window("C") }) }));
			Settle();
		}

		void Settle()
		{
			Frame();
			Frame();
		}

		WidgetId Id(std::string_view _title) const { return context.GetId(_title); }

		// WindowScope의 바깥 상자
		Rect WindowOf(std::string_view _title) const { return Shown(Id(_title)); }
	};
}

TEST(Dock, SplitsSpaceBelowMenuBar)
{
	DockDesk desk;
	desk.DockAll();
	CHECK((desk.WindowOf("A") == Rect{ 0, 24, 200, 304 }));
	CHECK((desk.WindowOf("B") == Rect{ 204, 24, 200, 150 }));
	CHECK((desk.WindowOf("C") == Rect{ 204, 178, 200, 150 }));

	desk.display = { 804, 328 };            // 앱의 창이 바뀐 프레임에 바로 따라간다
	desk.Frame();
	CHECK((desk.WindowOf("A") == Rect{ 0, 24, 400, 304 }));
	CHECK((desk.WindowOf("C") == Rect{ 404, 178, 400, 150 }));
}

TEST(Dock, WeightsDivideSpace)
{
	DockDesk desk;
	desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("A", 1), DockNode::Window("B", 3) }));
	desk.items.pop_back();
	desk.Settle();
	CHECK(desk.WindowOf("A").w == 100.0f && desk.WindowOf("B").w == 300.0f);

	desk.items[0].minSize = { 160, 40 };    // 최소보다 작아지지 않는다
	desk.Settle();
	CHECK(desk.WindowOf("A").w == 160.0f && desk.WindowOf("B").w == 240.0f);
}

TEST(Dock, DraggingSplitterResizesInTheSameFrame)
{
	DockDesk desk;
	desk.DockAll();
	desk.Move(203, 100);
	CHECK(desk.context.GetMouseCursor() == MouseCursor::ResizeHorizontal);
	desk.Press(203, 100);
	CHECK(desk.WindowOf("A").w == 200.0f);  // 누르기만 해서는 움직이지 않는다
	desk.context.AddMousePosition({ 253, 100 });
	desk.Frame();
	CHECK((desk.WindowOf("A") == Rect{ 0, 24, 250, 304 }));
	CHECK((desk.WindowOf("B") == Rect{ 254, 24, 150, 150 }));
	desk.context.AddMousePosition({ 390, 100 });
	desk.Frame();
	CHECK(desk.WindowOf("A").w == 360.0f && desk.WindowOf("C").w == 40.0f);
	CHECK(desk.context.GetMouseCursor() == MouseCursor::ResizeHorizontal);    // 벗어나도 잡고 있는 동안은 그대로다
	desk.context.AddMousePosition({ -50, 100 });
	desk.Frame();
	CHECK(desk.WindowOf("A").w == 40.0f);
	desk.context.AddMousePosition({ 203, 100 });
	desk.Frame();
	CHECK(desk.WindowOf("A").w == 200.0f);  // 돌아오면 처음 잡은 그대로다
	desk.Release();

	desk.Drag({ 300, 175 }, { 300, 205 });
	CHECK(desk.context.GetMouseCursor() == MouseCursor::ResizeVertical);
	CHECK(desk.WindowOf("B").h == 180.0f && desk.WindowOf("C").h == 120.0f && desk.WindowOf("A").h == 304.0f);
	desk.Release();
	desk.Settle();
	CHECK(desk.WindowOf("B").h == 180.0f);
}

TEST(Dock, DraggingPastMinimumStoresMinimum)
{
	DockDesk desk;
	desk.DockAll();
	desk.Drag({ 201, 100 }, { 395, 100 });
	desk.Release();
	desk.display = { 804, 328 };
	desk.Settle();
	CHECK(desk.WindowOf("A").w == 720.0f && desk.WindowOf("B").w == 80.0f);    // 360 : 40
}

TEST(Dock, SplitterMovesOnlyItsNeighbors)
{
	DockDesk desk;
	desk.items.push_back({ "D" });
	desk.items[3].minSize = { 130, 40 };    // 비율보다 크다
	desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("A"), DockNode::Window("B"), DockNode::Window("C"), DockNode::Window("D") }));
	desk.Settle();
	const Rect c = desk.WindowOf("C");
	const Rect d = desk.WindowOf("D");
	const float a = desk.WindowOf("A").w;
	CHECK(d.w == 130.0f && d.Right() == 404.0f);

	desk.Drag({ a + 1, 100 }, { a + 21, 100 });
	desk.Release();
	desk.Settle();
	CHECK(desk.WindowOf("A").w == a + 20.0f);
	CHECK(desk.WindowOf("C") == c && desk.WindowOf("D") == d);
}

TEST(Dock, ClosedWindowGivesSpaceAndGetsItBack)
{
	DockDesk desk;
	desk.DockAll();
	desk.Drag({ 201, 100 }, { 251, 100 });
	desk.Release();
	desk.Settle();
	const Rect a = desk.WindowOf("A");
	const Rect c = desk.WindowOf("C");
	CHECK(a.w == 250.0f);

	desk.items[1].open = false;
	desk.Settle();
	CHECK((desk.WindowOf("C") == Rect{ 254, 24, 150, 304 }));
	desk.items[2].open = false;             // 칸이 통째로 비면 경계도 없다
	desk.Settle();
	CHECK((desk.WindowOf("A") == Rect{ 0, 24, 404, 304 }));
	desk.Move(252, 100);
	CHECK(desk.context.GetMouseCursor() == MouseCursor::Arrow);

	desk.items[1].open = desk.items[2].open = true;
	const std::size_t lists = desk.context.GetDrawData().lists.size();
	desk.Frame();                           // 자리가 생길 때까지 한 프레임은 그리지 않는다
	CHECK(desk.context.GetDrawData().lists.size() == lists && desk.WindowOf("A").w == 404.0f);
	desk.Frame();
	CHECK(desk.context.GetDrawData().lists.size() == lists + 2);
	CHECK(desk.WindowOf("A") == a && desk.WindowOf("C") == c);
}

TEST(Dock, WindowWithoutPlaceIgnoresMouse)
{
	DockDesk desk;
	desk.items = { { "A", false } };
	desk.context.SetDockLayout(DockNode::Window("A"));
	desk.Settle();
	desk.Move(150, 80);
	desk.items[0].open = true;
	desk.Frame();                           // 아직 보이지 않는다
	desk.Frame();
	CHECK(desk.context.GetHoveredWindow() == InvalidWidgetId);
	desk.Frame();
	CHECK(desk.context.GetHoveredWindow() == desk.Id("A"));
}

TEST(Dock, DraggingWhileSiblingIsClosedKeepsItsShare)
{
	DockDesk desk;
	desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("A"), DockNode::Window("B"), DockNode::Window("C") }));
	desk.Settle();
	const float b = desk.WindowOf("B").w;
	desk.items[1].open = false;
	desk.Settle();
	desk.Drag({ 201, 100 }, { 301, 100 });
	CHECK(desk.WindowOf("A").w == 300.0f && desk.WindowOf("C").w == 100.0f);
	desk.Release();
	desk.items[1].open = true;
	desk.Settle();
	CHECK(desk.WindowOf("B").w == b);
	CHECK(std::abs(desk.WindowOf("A").w - desk.WindowOf("C").w * 3.0f) <= 2.0f);
}

TEST(Dock, FloatingWindowStaysInFront)
{
	DockDesk desk;
	desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("A"), DockNode::Window("B") }));
	desk.Settle();                          // C는 (100, 60, 120, 80)에 떠서 A와 경계를 덮는다
	desk.Click(150, 80);
	CHECK(desk.items[2].clicks == 1 && desk.items[0].clicks == 0);
	CHECK(desk.context.GetActiveWindow() == desk.Id("C"));

	desk.Click(50, 250);                    // 붙은 창을 눌러도 앞으로 나오지 않는다
	CHECK(desk.context.GetActiveWindow() == desk.Id("A"));
	desk.context.RaiseWindow(desk.Id("B"));
	desk.Frame();
	desk.Click(150, 80);
	CHECK(desk.items[2].clicks == 2);
	desk.Move(202, 100);                    // 떠 있는 창에 가려진 경계
	CHECK(desk.context.GetMouseCursor() == MouseCursor::Arrow);
	desk.Move(202, 300);
	CHECK(desk.context.GetMouseCursor() == MouseCursor::ResizeHorizontal);
}

TEST(Dock, FloatingWindowStaysBelowMenuBar)
{
	DockDesk desk;
	desk.items = { { "A" } };
	desk.Settle();
	desk.Drag({ 150, 66 }, { 150, 0 });
	CHECK((desk.WindowOf("A") == Rect{ 100, 24, 120, 80 }));
	desk.Release();
	desk.Settle();
	desk.Drag({ 150, 22 }, { 150, 2 });     // 위쪽 테두리로도 넘어가지 못한다
	CHECK((desk.WindowOf("A") == Rect{ 100, 24, 120, 80 }));
	desk.Release();

	desk.useSpace = false;                  // DockSpace가 없으면 화면 전체를 쓴다
	desk.Settle();
	desk.Drag({ 150, 30 }, { 150, 0 });
	CHECK(desk.WindowOf("A").y == 0.0f);
}

TEST(Dock, DockedWindowCannotBeResizedByItsEdge)
{
	DockDesk desk;
	desk.DockAll();
	const Rect b = desk.WindowOf("B");
	CHECK(desk.context.GetWindowRect(desk.Id("B")) == (Rect{ 100, 60, 120, 80 }));
	desk.Move(403, 100);                    // 바깥 테두리
	CHECK(desk.context.GetMouseCursor() == MouseCursor::Arrow);
	desk.Drag({ 403, 100 }, { 380, 100 });
	desk.Release();
	CHECK(desk.WindowOf("B") == b);

	desk.context.SetDockLayout({});         // 앱이 배치에서 빼면 떠 있던 자리로 돌아간다
	desk.Settle();
	CHECK((desk.WindowOf("B") == Rect{ 100, 60, 120, 80 }));
	desk.Drag({ 150, 66 }, { 160, 76 });
	CHECK((desk.WindowOf("C") == Rect{ 110, 70, 120, 80 }));
}

TEST(Dock, LayoutChangesNextFrameAndNeedsDockSpace)
{
	DockDesk desk;
	desk.DockAll();
	const Rect a = desk.WindowOf("A");
	const auto draw = desk.draw;
	desk.draw = [&]
	{
		draw();
		desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("B"), DockNode::Window("A") }));
	};
	desk.Frame();
	CHECK(desk.WindowOf("A") == a);
	desk.draw = draw;
	desk.Frame();
	CHECK((desk.WindowOf("B") == Rect{ 0, 24, 200, 304 }));
	CHECK((desk.WindowOf("A") == Rect{ 204, 24, 200, 304 }));
	CHECK((desk.WindowOf("C") == Rect{ 100, 60, 120, 80 }));

	desk.useSpace = false;
	desk.Frame();
	CHECK((desk.WindowOf("A") == Rect{ 100, 60, 120, 80 }));
	desk.useSpace = true;
	desk.Frame();
	CHECK((desk.WindowOf("A") == Rect{ 204, 24, 200, 304 }));
}

TEST(Dock, LayoutIsCleanedUpAndCanBeRestored)
{
	const WidgetId a = HashId("A", InvalidWidgetId);
	DockDesk desk;
	CHECK(DockNode::Window("이름###A").window == HashId("###A", InvalidWidgetId));
	CHECK(desk.context.GetDockLayout().children.empty());

	// 빈 칸, 자식이 하나인 칸, 두 번 나온 창, 쓸 수 없는 비율
	const float nan = std::numeric_limits<float>::quiet_NaN();
	desk.context.SetDockLayout(DockNode::Row(
	{
		DockNode::Row({ DockNode::Window("A", -1), DockNode::Window("B", 3) }, 2),
		DockNode::Column({}),
		DockNode::Column({ DockNode::Window("A"), DockNode::Window("C", nan) }, 4),
	}));
	desk.Settle();
	const DockNode layout = desk.context.GetDockLayout();
	REQUIRE(layout.children.size() == 3);
	CHECK(layout.children[0].window == a && layout.children[0].weight == 0.5f);
	CHECK(layout.children[1].weight == 1.5f);
	CHECK(layout.children[2].window == HashId("C", InvalidWidgetId) && layout.children[2].weight == 4.0f);

	const Rect before = desk.WindowOf("B");
	DockDesk restored;
	restored.context.SetDockLayout(layout);
	CHECK(restored.context.GetDockLayout().children.size() == 3);    // 아직 적용되지 않았어도 같은 값이다
	restored.Settle();
	CHECK(restored.WindowOf("B") == before);
}

TEST(Dock, SurvivesTinySpace)
{
	DockDesk desk;
	desk.DockAll();
	desk.display = { 44, 64 };              // 최소 크기로도 들어가지 않는다
	desk.Settle();
	CHECK((desk.WindowOf("A") == Rect{ 0, 24, 20, 40 }));
	CHECK((desk.WindowOf("C") == Rect{ 24, 46, 20, 18 }));
	desk.Drag({ 22, 40 }, { 35, 40 });
	CHECK(desk.WindowOf("A").w == 20.0f);
	desk.Release();
	desk.display = { 0, 0 };
	desk.Settle();
	desk.display = { 404, 328 };
	desk.Settle();
	desk.Frame();
	CHECK((desk.WindowOf("A") == Rect{ 0, 24, 200, 304 }));
	CHECK((desk.WindowOf("C") == Rect{ 204, 178, 200, 150 }));
}

TEST(Dock, ReopenedWindowKeepsScroll)
{
	DockDesk desk;
	const auto draw = desk.draw;
	bool open = true;
	desk.items.clear();
	desk.draw = [&]
	{
		draw();
		if (!open)
			return;
		const WindowScope window(desk.context, "A", { .rect = { 0, 0, 400, 2000 } });    // 떠 있을 때는 스크롤이 필요 없을 만큼 크다
		const BoxScope tall(desk.context, { .height = Size::Fixed(1000) });
	};
	desk.context.SetDockLayout(DockNode::Window("A"));
	desk.Settle();
	desk.Move(100, 200);
	desk.context.AddMouseWheel(-2.0f);
	desk.Frame();
	const WidgetId body = HashId("##Body", desk.Id("A"));
	const float scroll = desk.context.GetScroll(body);
	CHECK(scroll > 0.0f);
	open = false;
	desk.Settle();
	open = true;
	desk.Settle();
	CHECK(desk.context.GetScroll(body) == scroll);
}

// ---------------------------------------------------------------- 떼기와 붙이기

// 표시는 칸의 가운데에 32픽셀 상자를 4픽셀 간격의 십자로 놓은 것이고, 영역의 네 변에는 두께 12픽셀의 막대가 있다.

TEST(Dock, DraggingTitleUndocksInTheSameFrame)
{
	DockDesk desk;
	desk.DockAll();
	desk.Drag({ 254, 30 }, { 262, 36 });    // 조금 움직인 것으로는 떨어지지 않는다
	CHECK((desk.WindowOf("B") == Rect{ 204, 24, 200, 150 }));
	desk.context.AddMousePosition({ 262, 60 });
	desk.Frame();
	// 폭이 200에서 120으로 줄어도 제목 줄의 4분의 1 지점을 잡고 있다
	CHECK((desk.WindowOf("B") == Rect{ 232, 54, 120, 80 }));
	CHECK((desk.WindowOf("C") == Rect{ 204, 24, 200, 304 }));
	CHECK((desk.WindowOf("A") == Rect{ 0, 24, 200, 304 }));
	desk.context.AddMousePosition({ 200, 150 });
	desk.Frame();
	CHECK((desk.WindowOf("B") == Rect{ 170, 144, 120, 80 }));
	desk.Release();
	desk.Settle();
	CHECK((desk.WindowOf("B") == Rect{ 170, 144, 120, 80 }));
	CHECK(!desk.context.GetDockLayout().children.empty() && desk.context.GetDockLayout().children[1].window == desk.Id("C"));
}

TEST(Dock, ReleasingWithoutLeavingTitleKeepsLayout)
{
	DockDesk desk;
	desk.DockAll();
	const std::size_t lists = desk.context.GetDrawData().lists.size();
	desk.Drag({ 254, 30 }, { 260, 35 });
	CHECK(desk.context.GetDrawData().lists.size() == lists);    // 아직 붙어 있으므로 표시도 없다
	desk.Release();
	desk.Settle();
	CHECK((desk.WindowOf("B") == Rect{ 204, 24, 200, 150 }));
}

TEST(Dock, DroppingOnGuideSplitsThatCell)
{
	struct Case { Vec2 mouse; Rect moved; Rect target; };
	// A는 (0, 24, 200, 304)이고 가운데는 (100, 176)이다
	for (const Case& test : {
		Case{ { 64, 176 }, { 0, 24, 98, 304 }, { 102, 24, 98, 304 } },
		Case{ { 136, 176 }, { 102, 24, 98, 304 }, { 0, 24, 98, 304 } },
		Case{ { 100, 140 }, { 0, 24, 200, 150 }, { 0, 178, 200, 150 } },
		Case{ { 100, 212 }, { 0, 178, 200, 150 }, { 0, 24, 200, 150 } } })
	{
		DockDesk desk;
		desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("A"), DockNode::Window("B") }));
		desk.Settle();
		desk.Drag({ 150, 66 }, test.mouse);
		CHECK((desk.WindowOf("A") == Rect{ 0, 24, 200, 304 }));     // 놓기 전에는 바뀌지 않는다
		desk.Release();
		CHECK(std::abs(desk.WindowOf("C").x - test.moved.x) <= 1.0f && std::abs(desk.WindowOf("C").w - test.moved.w) <= 1.0f);
		CHECK(desk.WindowOf("C").y == test.moved.y && desk.WindowOf("C").h == test.moved.h);
		CHECK(std::abs(desk.WindowOf("A").x - test.target.x) <= 1.0f && desk.WindowOf("A").y == test.target.y && desk.WindowOf("A").h == test.target.h);
		CHECK(std::abs(desk.WindowOf("B").x - 204.0f) <= 2.0f);     // 늘어난 간격만큼만 움직인다
		CHECK((desk.context.GetWindowRect(desk.Id("C")) == Rect{ 100, 60, 120, 80 }));
	}
}

TEST(Dock, DroppingOutsideGuidesOnlyMoves)
{
	DockDesk desk;
	desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("A"), DockNode::Window("B") }));
	desk.Settle();
	const std::size_t lists = desk.context.GetDrawData().lists.size();
	for (const Vec2 mouse : { Vec2{ 100, 176 }, Vec2{ 40, 250 }, Vec2{ 202, 250 }, Vec2{ 64, 10 } })
	{
		const Rect rect = desk.WindowOf("C");
		desk.Drag({ rect.x + 50, rect.y + 6 }, mouse);
		desk.Release();
		CHECK(desk.context.GetDrawData().lists.size() == lists);    // 뗀 프레임부터 표시가 없다
		desk.Settle();
		CHECK(!desk.context.IsWindowDocked(desk.Id("C")));
		CHECK(desk.WindowOf("C").w == 120.0f && desk.WindowOf("C").x == mouse.x - 50.0f);
		CHECK((desk.WindowOf("A") == Rect{ 0, 24, 200, 304 }));
	}
}

TEST(Dock, DroppingOnSpaceEdgeTakesWholeSide)
{
	DockDesk desk;
	desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("A"), DockNode::Window("B") }));
	desk.Settle();
	desk.Drag({ 150, 66 }, { 202, 325 });    // 칸 사이에서도 나온다
	desk.Release();
	CHECK((desk.WindowOf("C") == Rect{ 0, 253, 404, 75 }));
	CHECK((desk.WindowOf("A") == Rect{ 0, 24, 200, 225 }));

	desk.Drag({ 50, 260 }, { 100, 100 });    // 다시 떼서 왼쪽 끝에 붙인다. 가로 배치에 한 칸으로 들어간다
	desk.context.AddMousePosition({ 3, 176 });
	desk.Frame();
	desk.Release();
	const DockNode layout = desk.context.GetDockLayout();
	REQUIRE(layout.children.size() == 3);
	CHECK(layout.direction == Direction::Row && layout.children[0].window == desk.Id("C"));
	CHECK((desk.WindowOf("C") == Rect{ 0, 24, 99, 304 }));
	CHECK(std::abs(desk.WindowOf("A").w - desk.WindowOf("B").w) <= 1.0f);
}

TEST(Dock, SplittingAlongParentKeepsOtherSizes)
{
	DockDesk desk;
	desk.items.push_back({ "D" });
	desk.display = { 812, 328 };
	desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("A"), DockNode::Window("B", 2), DockNode::Window("D") }));
	desk.Settle();
	const Rect a = desk.WindowOf("A");
	const Rect b = desk.WindowOf("B");
	desk.Drag({ 150, 66 }, { b.x + b.w * 0.5f + 36.0f, 176 });
	desk.Release();
	const DockNode layout = desk.context.GetDockLayout();
	REQUIRE(layout.children.size() == 4);
	CHECK(layout.children[1].window == desk.Id("B") && layout.children[2].window == desk.Id("C"));
	CHECK(layout.children[1].weight == 1.0f && layout.children[2].weight == 1.0f);
	CHECK(std::abs(desk.WindowOf("A").w - a.w) <= 2.0f);
}

TEST(Dock, FirstWindowFillsEmptySpace)
{
	DockDesk desk;
	desk.items = { { "A" } };
	desk.Settle();
	desk.Drag({ 150, 66 }, { 202, 176 });
	desk.Release();
	CHECK((desk.WindowOf("A") == Rect{ 0, 24, 404, 304 }));
	CHECK(desk.context.GetDockLayout().window == desk.Id("A"));

	desk.Drag({ 50, 30 }, { 80, 60 });       // 마지막 창을 떼면 다시 빈다
	desk.Release();
	CHECK(desk.context.GetDockLayout().window == InvalidWidgetId);
	CHECK(desk.WindowOf("A").w == 120.0f);

	desk.items.push_back({ "B", false });    // 닫힌 창만 남은 배치도 비어 보인다
	desk.context.SetDockLayout(DockNode::Window("B"));
	desk.Settle();
	const Rect rect = desk.WindowOf("A");
	desk.Drag({ rect.x + 50, rect.y + 6 }, { 202, 176 });
	desk.Release();
	CHECK((desk.WindowOf("A") == Rect{ 0, 24, 404, 304 }));
	desk.items[1].open = true;
	desk.Settle();
	CHECK(desk.WindowOf("B").w > 0.0f && desk.WindowOf("A").w < 404.0f);
}

TEST(Dock, EscapeRestoresLayoutAndPosition)
{
	DockDesk desk;
	desk.DockAll();
	desk.Drag({ 201, 100 }, { 251, 100 });
	desk.Release();
	const Rect b = desk.WindowOf("B");
	desk.Drag({ 300, 30 }, { 100, 176 });
	CHECK(desk.WindowOf("B").w == 120.0f);
	desk.context.AddKey(Key::Escape);
	desk.Frame();
	CHECK(desk.WindowOf("B") == b);
	desk.context.AddMousePosition({ 64, 176 });
	desk.Frame();
	desk.Release();
	desk.Settle();
	CHECK(desk.WindowOf("B") == b);
	CHECK((desk.context.GetWindowRect(desk.Id("B")) == Rect{ 100, 60, 120, 80 }));

	desk.context.SetDockLayout({});
	desk.items = { { "A" } };
	desk.Settle();
	desk.Drag({ 150, 66 }, { 250, 200 });    // 떠 있던 창도 제자리로 간다
	CHECK(desk.WindowOf("A").x == 200.0f);
	desk.context.AddKey(Key::Escape);
	desk.Frame();
	CHECK((desk.WindowOf("A") == Rect{ 100, 60, 120, 80 }));
	desk.Release();
}

TEST(Dock, EscapeRestoresOnlyTheLastMove)
{
	DockDesk desk;
	desk.DockAll();
	desk.Drag({ 300, 30 }, { 100, 100 });
	desk.Release();
	const Rect b = desk.WindowOf("B");
	desk.Drag({ b.x + 50, b.y + 6 }, { 300, 250 });
	desk.context.AddKey(Key::Escape);
	desk.Frame();
	CHECK(!desk.context.IsWindowDocked(desk.Id("B")) && desk.WindowOf("B") == b);
	desk.Release();
}

TEST(Dock, EscapeDoesNotUndoLayoutSetByApp)
{
	DockDesk desk;
	desk.DockAll();
	desk.Drag({ 300, 30 }, { 100, 176 });
	desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("C"), DockNode::Window("A") }));
	desk.Frame();
	desk.context.AddKey(Key::Escape);
	desk.Frame();
	CHECK((desk.WindowOf("C") == Rect{ 0, 24, 200, 304 }));
	CHECK(!desk.context.IsWindowDocked(desk.Id("B")));
}

TEST(Dock, PreviewMatchesResult)
{
	DockDesk desk;
	desk.items[2].minSize = { 150, 40 };     // 반보다 크게 차지한다
	desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("A"), DockNode::Window("B") }));
	desk.Settle();
	const std::size_t lists = desk.context.GetDrawData().lists.size();
	desk.Drag({ 150, 66 }, { 100, 176 });    // 표시만 나온다
	const auto& data = desk.context.GetDrawData();
	REQUIRE(data.lists.size() == lists + 1);
	const std::size_t guidesOnly = data.lists.back()->GetVertices().size();
	desk.context.AddMousePosition({ 64, 176 });
	desk.Frame();
	const auto& vertices = desk.context.GetDrawData().lists.back()->GetVertices();
	CHECK(vertices.size() > guidesOnly);
	float left = 1.0e9f, right = 0.0f;       // 미리보기를 가장 먼저 그린다
	for (std::size_t i = 0; i < vertices.size() - guidesOnly; ++i)
	{
		left = std::min(left, vertices[i].position.x);
		right = std::max(right, vertices[i].position.x);
	}
	desk.Release();
	const Rect c = desk.WindowOf("C");
	CHECK(c.w == 150.0f);
	CHECK(std::abs(left - c.x) <= 1.0f && std::abs(right - c.Right()) <= 1.0f);
	CHECK(desk.context.GetDrawData().lists.size() == lists);
}

TEST(Dock, NoGuidesWithoutDockSpace)
{
	DockDesk desk;
	desk.useSpace = false;
	desk.Settle();
	const std::size_t lists = desk.context.GetDrawData().lists.size();
	desk.Drag({ 150, 66 }, { 202, 176 });
	CHECK(desk.context.GetDrawData().lists.size() == lists);
	desk.Release();
	CHECK(desk.context.GetDockLayout().window == InvalidWidgetId);

	desk.useSpace = true;                    // 쓰다가 부르지 않게 되어도 마찬가지다
	desk.Settle();
	desk.useSpace = false;
	desk.Settle();
	const Rect moved = desk.WindowOf("C");
	desk.Drag({ moved.x + 20, moved.y + 6 }, { 202, 176 });
	CHECK(desk.context.GetDrawData().lists.size() == lists);
	desk.Release();
	CHECK(desk.context.GetDockLayout().window == InvalidWidgetId);

	desk.useSpace = true;                    // 테두리를 끄는 동안에도 나오지 않는다
	desk.Settle();
	const Rect rect = desk.WindowOf("C");
	desk.Drag({ rect.x - 2, rect.y + 40 }, { 202, 176 });
	CHECK(desk.context.GetDrawData().lists.size() == lists);
	desk.Release();
	CHECK(desk.context.GetDockLayout().window == InvalidWidgetId);
}

TEST(Dock, LosingMouseWhileMovingDoesNotDock)
{
	DockDesk desk;
	desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("A"), DockNode::Window("B") }));
	desk.Settle();
	desk.Drag({ 150, 66 }, { 64, 176 });
	desk.context.AddMouseCancel();
	desk.Frame();
	desk.Release();
	desk.Settle();
	CHECK(!desk.context.IsWindowDocked(desk.Id("C")));
	CHECK((desk.WindowOf("A") == Rect{ 0, 24, 200, 304 }));
}

TEST(Dock, WindowDisappearingWhileMovingIsHarmless)
{
	DockDesk desk;
	desk.DockAll();
	desk.Drag({ 300, 30 }, { 100, 176 });
	desk.items[1].open = false;
	desk.Frame();
	desk.context.AddMousePosition({ 64, 176 });
	desk.Frame();
	desk.Release();
	desk.Settle();
	CHECK((desk.WindowOf("A") == Rect{ 0, 24, 200, 304 }));
	CHECK((desk.WindowOf("C") == Rect{ 204, 24, 200, 304 }));
}

TEST(Dock, SmallCellHasNoCross)
{
	DockDesk desk;
	desk.items.resize(2);
	desk.display = { 404, 94 };              // 칸의 높이가 70이라 십자가 들어가지 않는다
	desk.context.SetDockLayout(DockNode::Window("A"));
	desk.Settle();
	const std::size_t lists = desk.context.GetDrawData().lists.size();
	desk.Drag({ 150, 66 }, { 202, 59 });
	CHECK(desk.context.GetDrawData().lists.size() == lists);
	desk.Release();
	CHECK(desk.context.GetDockLayout().window == desk.Id("A"));
}

// 아무렇게나 떼고 붙여도 창이 사라지거나 자리가 겹치지 않는다
TEST(Dock, RandomMovesKeepLayoutValid)
{
	DockDesk desk;
	desk.display = { 1204, 824 };
	for (const char* title : { "D", "E", "F" })
		desk.items.push_back({ title });
	desk.DockAll();
	unsigned seed = 12345;
	const auto random = [&seed](unsigned _count) { seed = seed * 1103515245u + 12345u; return (seed >> 16) % _count; };
	int docked = 0;
	for (int step = 0; step < 300; ++step)
	{
		const std::string& title = desk.items[random(6)].title;
		const Rect from = desk.WindowOf(title);
		desk.Drag({ from.x + 20, from.y + 6 }, { from.x + 60, from.y + 60 });
		if (random(3) == 0)
		{
			const Vec2 edges[] = { { 3, 424 }, { 1201, 424 }, { 602, 27 }, { 602, 821 } };
			desk.context.AddMousePosition(edges[random(4)]);
		}
		else
		{
			const Rect cell = desk.WindowOf(desk.items[random(6)].title);
			const Vec2 offsets[] = { { -34, 0 }, { 34, 0 }, { 0, -34 }, { 0, 34 } };
			const Vec2 offset = offsets[random(4)];
			desk.context.AddMousePosition({ cell.x + cell.w * 0.5f + offset.x, cell.y + cell.h * 0.5f + offset.y });
		}
		desk.Frame();
		desk.Release();
		desk.Frame();

		float area = 0.0f;
		int count = 0;
		const Rect space = { 0, 24, 1204, 800 };
		for (std::size_t i = 0; i < desk.items.size(); ++i)
		{
			if (!desk.context.IsWindowDocked(desk.Id(desk.items[i].title)))
				continue;
			const Rect rect = desk.WindowOf(desk.items[i].title);
			CHECK(rect.Intersect(space) == rect && !rect.IsEmpty());
			area += rect.w * rect.h;
			++count;
			for (std::size_t k = 0; k < i; ++k)
				if (desk.context.IsWindowDocked(desk.Id(desk.items[k].title)))
					CHECK(rect.Intersect(desk.WindowOf(desk.items[k].title)).IsEmpty());
		}
		docked += count;
		CHECK(count == 0 || area > space.w * space.h * 0.95f);    // 나머지는 칸 사이다
	}
	CHECK(docked > 300);
}
