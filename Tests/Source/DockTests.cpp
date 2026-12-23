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

TEST(Dock, DockedWindowCannotBeMovedOrResized)
{
	DockDesk desk;
	desk.DockAll();
	const Rect b = desk.WindowOf("B");
	CHECK(desk.context.GetWindowRect(desk.Id("B")) == (Rect{ 100, 60, 120, 80 }));
	desk.Drag({ 300, 30 }, { 100, 200 });
	desk.Frame();
	CHECK(desk.WindowOf("B") == b);
	desk.Release();
	desk.Move(403, 100);                    // 바깥 테두리
	CHECK(desk.context.GetMouseCursor() == MouseCursor::Arrow);

	desk.context.SetDockLayout({});         // 떼어 내면 떠 있던 자리로 돌아간다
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
