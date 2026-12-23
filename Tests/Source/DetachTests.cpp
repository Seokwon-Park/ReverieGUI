// 앱의 창 밖으로 나간 창이 별도의 OS 창으로 나오는지 본다
#include <algorithm>
#include <array>
#include <string_view>

#include "ReverieGUI/ReverieGUI.h"
#include "TestDesk.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::Desk;

namespace
{
	// 1920x1080 모니터의 (500, 200)에 800x600짜리 앱의 창이 있다. 왼쪽에는 1280x1024 모니터가 하나 더 있다.
	constexpr std::array<Rect, 2> Screens = { Rect{ 0, 0, 1920, 1080 }, Rect{ -1280, 0, 1280, 1024 } };

	struct DetachDesk : Desk
	{
		WidgetId panel = InvalidWidgetId;
		WidgetId other = InvalidWidgetId;
		WidgetId open = InvalidWidgetId;
		bool     dockSpace = false;
		bool     showOther = false;
		bool     showPopup = false;
		bool     showTooltip = false;
		int      clicks = 0;
		int      popupClicks = 0;

		DetachDesk()
		{
			context.SetDesktop({ 500, 200 }, Screens);
			draw = [this]
			{
				if (dockSpace)
				{
					context.BeginLayout("Main", context.GetDisplayRect());
					DockSpace(context);
					context.EndLayout();
				}
				panel = context.GetId("Panel");
				other = context.GetId("Other");
				{
					const WindowScope window(context, "Panel", { .rect = { 100, 100, 200, 150 }, .padding = Padding::All(12) });
					clicks += Button(context, "Hit", Size::Grow());
					if (showTooltip)
						Tooltip(context, "Help");
					if (showPopup)
					{
						open = context.GetId("Open");
						if (Button(context, "Open", Size::Grow()))
							context.OpenPopup(context.GetId("Menu"), Shown(open));
						if (const PopupScope popup(context, "Menu", { .minWidth = 100 }); popup)
							popupClicks += MenuItem(context, "Item");
					}
				}
				if (showOther)
				{
					const WindowScope window(context, "Other", { .rect = { 300, 300, 200, 150 } });
				}
			};
			Frame();
			Frame();
		}

		const DetachedWindow* Find(WidgetId _id) const
		{
			const auto windows = context.GetDetachedWindows();
			const auto found = std::ranges::find(windows, _id, &DetachedWindow::id);
			return found != windows.end() ? &*found : nullptr;
		}

		// 제목 줄을 잡아서 창의 왼쪽 위를 옮긴다
		void MovePanel(Vec2 _to)
		{
			const Rect from = Shown(panel);
			Drag({ from.x + 30, from.y + 5 }, { _to.x + 30, _to.y + 5 });
			Release();
			Frame();
		}
	};

	Rect GetBounds(const DrawData& _data)
	{
		Vec2 low = { 1e9f, 1e9f };
		Vec2 high = { -1e9f, -1e9f };
		for (const DrawList* list : _data.lists)
		{
			for (const Vertex& vertex : list->GetVertices())
			{
				low = { std::min(low.x, vertex.position.x), std::min(low.y, vertex.position.y) };
				high = { std::max(high.x, vertex.position.x), std::max(high.y, vertex.position.y) };
			}
		}
		return { low.x, low.y, high.x - low.x, high.y - low.y };
	}
}

TEST(Detach, StaysInsideWithoutDesktop)
{
	DetachDesk desk;
	desk.context.SetDesktop({}, {});
	desk.MovePanel({ 900, 100 });
	CHECK(desk.context.GetDetachedWindows().empty());
	CHECK(desk.Shown(desk.panel).x < 800);
}

TEST(Detach, WindowOutsideGetsOwnDrawData)
{
	DetachDesk desk;
	CHECK(desk.context.GetDetachedWindows().empty());
	const std::size_t listsInside = desk.context.GetDrawData().lists.size();

	desk.MovePanel({ 900, -50 });
	const DetachedWindow* detached = desk.Find(desk.panel);
	REQUIRE(detached != nullptr);
	CHECK((detached->rect == Rect{ 900, -50, 200, 150 }));
	CHECK(detached->takesMouse);
	CHECK((detached->drawData.displaySize == Vec2{ 200, 150 }));
	CHECK((GetBounds(detached->drawData) == Rect{ 0, 0, 200, 150 }));      // OS 창의 왼쪽 위가 원점이다
	CHECK(detached->drawData.textureRequests.empty());
	CHECK(desk.context.GetDrawData().lists.size() == listsInside - 1);

	for (const DrawList* list : detached->drawData.lists)
	{
		for (const DrawCommand& command : list->GetCommands())
			CHECK(command.clipRect.x >= 0 && command.clipRect.y >= 0 && command.clipRect.Right() <= 200 && command.clipRect.Bottom() <= 150);
	}
}

TEST(Detach, WindowPartlyOutsideIsDetachedWhole)
{
	DetachDesk desk;
	desk.MovePanel({ 700, 100 });
	REQUIRE(desk.Find(desk.panel) != nullptr);
	CHECK((desk.Find(desk.panel)->rect == Rect{ 700, 100, 200, 150 }));

	desk.MovePanel({ 600, 100 });           // 딱 맞게 들어왔다
	CHECK(desk.Find(desk.panel) == nullptr);
	CHECK((desk.Shown(desk.panel) == Rect{ 600, 100, 200, 150 }));
}

TEST(Detach, WidgetsWorkOutside)
{
	DetachDesk desk;
	desk.MovePanel({ 900, 100 });
	desk.Click(950, 130);
	CHECK(desk.clicks == 1);
	CHECK(desk.context.GetHoveredWindow() == desk.panel);
	CHECK(desk.context.WantsMouse({ 950, 130 }));
	desk.MovePanel({ -900, 300 });          // 왼쪽 모니터
	desk.Click(-850, 330);
	CHECK(desk.clicks == 2);
}

TEST(Detach, TitleStaysOnScreen)
{
	DetachDesk desk;
	desk.MovePanel({ 5000, 5000 });
	const Rect shown = desk.Shown(desk.panel);
	CHECK(shown.x < 1420 && shown.Right() > 1420);     // 모니터의 오른쪽 끝은 앱의 창 기준으로 1420이다
	CHECK(shown.y < 880 && shown.Bottom() > 880);
	desk.MovePanel({ shown.x, -5000 });
	CHECK(desk.Shown(desk.panel).y == -200);
}

TEST(Detach, StaysInPlaceWhenAppWindowMoves)
{
	DetachDesk desk;
	desk.MovePanel({ 900, 100 });
	desk.showOther = true;
	desk.Frame();
	desk.context.SetDesktop({ 400, 250 }, Screens);
	desk.Frame();
	CHECK((desk.Shown(desk.panel) == Rect{ 1000, 50, 200, 150 }));
	CHECK((desk.Shown(desk.other) == Rect{ 300, 300, 200, 150 }));     // 안에 있는 창은 함께 움직인다
}

TEST(Detach, MinimizingKeepsWindowsWhereTheyAre)
{
	DetachDesk desk;
	desk.showOther = true;
	desk.Frame();
	desk.MovePanel({ 900, 100 });
	desk.display = { 0, 0 };
	desk.Frame();
	desk.Frame();
	CHECK(desk.Find(desk.panel) != nullptr);
	CHECK(desk.Find(desk.other) == nullptr);
	desk.display = { 800, 600 };
	desk.Frame();
	CHECK((desk.Find(desk.panel)->rect == Rect{ 900, 100, 200, 150 }));
	CHECK(desk.context.GetDetachedWindows().size() == 1);
}

TEST(Detach, ResizesFromInsideTheEdge)
{
	DetachDesk desk;
	desk.MovePanel({ 900, 100 });
	desk.Move(1097, 180);
	CHECK(desk.context.GetMouseCursor() == MouseCursor::ResizeHorizontal);
	desk.Move(1102, 180);                   // 창 밖은 OS가 다른 것에 보낸다
	CHECK(desk.context.GetMouseCursor() == MouseCursor::Arrow);

	desk.Drag({ 1097, 180 }, { 1147, 180 });
	desk.Release();
	desk.Frame();
	CHECK((desk.Find(desk.panel)->rect == Rect{ 900, 100, 250, 150 }));
}

TEST(Detach, WindowBehindDetachedOneComesOutToo)
{
	DetachDesk desk;
	desk.showOther = true;
	desk.Frame();
	desk.MovePanel({ 450, 500 });           // 아래로 나가면서 Other와는 겹치지 않는다
	CHECK(desk.context.GetDetachedWindows().size() == 1);

	desk.context.SetWindowRect(desk.panel, { 450, -20, 200, 350 });    // 위로 나가면서 Other와 겹친다
	desk.Frame();
	desk.Frame();
	REQUIRE(desk.context.GetDetachedWindows().size() == 2);
	desk.context.RaiseWindow(desk.other);
	desk.Frame();
	CHECK(desk.context.GetDetachedWindows().back().id == desk.other);
	desk.context.RaiseWindow(desk.panel);
	desk.Frame();
	CHECK(desk.context.GetDetachedWindows().back().id == desk.panel);

	desk.context.SetWindowRect(desk.panel, { 450, 0, 200, 350 });      // 다 들어오면 둘 다 돌아간다
	desk.Frame();
	desk.Frame();
	CHECK(desk.context.GetDetachedWindows().empty());
}

TEST(Detach, PopupFollowsItsWindow)
{
	DetachDesk desk;
	desk.showPopup = true;
	desk.MovePanel({ 900, 100 });
	const Rect button = desk.Shown(desk.open);
	desk.Click(button.x + 5, button.y + 5);
	REQUIRE(desk.context.GetDetachedWindows().size() == 2);

	const DetachedWindow popup = desk.context.GetDetachedWindows().back();
	CHECK(popup.rect.y >= button.Bottom());
	CHECK(popup.takesMouse);
	desk.Click(popup.rect.x + 20, popup.rect.y + popup.rect.h * 0.5f);
	CHECK(desk.popupClicks == 1);
	CHECK(desk.context.GetDetachedWindows().size() == 1);
}

TEST(Detach, PopupOverDetachedWindowIsDetachedEvenInside)
{
	DetachDesk desk;
	desk.showPopup = true;
	desk.MovePanel({ 620, 100 });           // 오른쪽 끝만 밖으로 나갔다
	const Rect button = desk.Shown(desk.open);
	desk.Click(button.x + 5, button.y + 5);
	REQUIRE(desk.context.GetDetachedWindows().size() == 2);
	CHECK(desk.context.GetDetachedWindows().front().id == desk.panel);
}

TEST(Detach, PopupOfInnerWindowStaysInside)
{
	DetachDesk desk;
	desk.showPopup = true;
	desk.Frame();
	desk.MovePanel({ 600, 450 });
	const std::size_t lists = desk.context.GetDrawData().lists.size();
	const Rect button = desk.Shown(desk.open);
	desk.Click(button.x + 5, button.y + 5);
	CHECK(desk.context.GetDetachedWindows().empty());
	CHECK(desk.context.GetDrawData().lists.size() == lists + 1);
}

TEST(Detach, TooltipLetsMouseThrough)
{
	DetachDesk desk;
	desk.showTooltip = true;
	desk.MovePanel({ 900, 100 });
	desk.Move(950, 130);
	desk.context.BeginFrame(10.0f, desk.display);
	desk.draw();
	desk.context.EndFrame();
	desk.Frame();
	const auto windows = desk.context.GetDetachedWindows();
	REQUIRE(windows.size() == 2);
	CHECK(windows[0].takesMouse && !windows[1].takesMouse);
	CHECK(windows[1].rect.y > 130);
}

TEST(Detach, DockGuidesShowWhileMovingBackIn)
{
	DetachDesk desk;
	desk.dockSpace = true;
	desk.MovePanel({ 900, 250 });
	REQUIRE(desk.Find(desk.panel) != nullptr);

	// 마우스가 도킹 영역에 들어오면 표시가 가려지지 않게 앱의 창에 그린다. 밖으로 나가면 다시 OS 창이다
	desk.Drag({ 930, 255 }, { 790, 100 });
	CHECK(desk.Find(desk.panel) == nullptr);
	desk.context.AddMousePosition({ 850, 100 });
	desk.Frame();
	CHECK(desk.Find(desk.panel) != nullptr);
	desk.context.AddMousePosition({ 790, 100 });
	desk.Frame();
	desk.Release();                         // 표시가 없는 곳에 놓으면 떠 있다
	desk.Frame();
	CHECK(desk.Find(desk.panel) != nullptr);
	CHECK(!desk.context.IsWindowDocked(desk.panel));

	const Rect shown = desk.Shown(desk.panel);
	desk.Drag({ shown.x + 30, shown.y + 5 }, { 400, 300 });    // 빈 영역의 한가운데
	desk.Frame();
	desk.Release();
	desk.Frame();
	CHECK(desk.context.GetDetachedWindows().empty());
	CHECK((desk.Shown(desk.panel) == Rect{ 0, 0, 800, 600 }));

	desk.Drag({ 30, 5 }, { 1000, 300 });    // 붙은 창을 한 번에 밖으로 끌어낸다
	desk.Frame();
	desk.Release();
	desk.Frame();
	REQUIRE(desk.Find(desk.panel) != nullptr);
	CHECK((Vec2{ desk.Find(desk.panel)->rect.w, desk.Find(desk.panel)->rect.h } == Vec2{ 200, 150 }));
}
