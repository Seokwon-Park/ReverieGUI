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
	// (0, 0, 800, 600)에 붙일 수 있고, 창은 모두 (100, 100, 200, 150)에서 시작한다
	struct SavedDesk : Desk
	{
		std::vector<std::string> titles = { "A", "B", "C", "D" };
		bool                     useSpace = true;

		SavedDesk()
		{
			draw = [this]
			{
				if (useSpace)
				{
					context.BeginLayout("Main", context.GetDisplayRect());
					DockSpace(context);
					context.EndLayout();
				}
				for (const std::string& title : titles)
				{
					const WindowScope window(context, title, { .rect = { 100, 100, 200, 150 } });
				}
			};
		}

		void Settle()
		{
			Frame();
			Frame();
		}

		WidgetId Id(std::string_view _title) const { return context.GetId(_title); }
		Rect WindowOf(std::string_view _title) const { return Shown(Id(_title)); }

		// 겹친 곳의 맨 앞에 있는 창
		WidgetId FrontAt(float _x, float _y)
		{
			Move(_x, _y);
			return context.GetHoveredWindow();
		}
	};

	std::string ToHex(WidgetId _id)
	{
		constexpr std::string_view Digits = "0123456789abcdef";
		std::string result;
		for (int shift = 28; shift >= 0; shift -= 4)
			result += Digits[(_id >> shift) & 15];
		return result;
	}
}

TEST(SavedWindows, RestoresPlacesAndDocking)
{
	SavedDesk desk;
	desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("A"), DockNode::Column({ DockNode::Tabs({ "B", "C" }, 0.1f), DockNode::Window("없는 창") }, 2.7f) }));
	desk.Settle();
	desk.Drag({ 200, 106 }, { 200, 106 });
	desk.Release();
	desk.context.RaiseWindow(desk.Id("C"));
	desk.context.SetWindowRect(desk.Id("D"), { 33.5f, 40.25f, 210, 160 });
	desk.context.SetWindowRect(desk.Id("닫힌 창"), { 1, 2, 300, 400 });
	desk.Settle();
	const std::string text = desk.context.SaveWindows();
	desk.Settle();
	CHECK(desk.context.SaveWindows() == text);    // 바뀐 것이 없으면 같다

	SavedDesk restored;
	REQUIRE(restored.context.LoadWindows(text));
	CHECK(restored.context.GetWindowRect(desk.Id("닫힌 창")) == Rect({ 1, 2, 300, 400 }));
	restored.Settle();
	for (const std::string& title : desk.titles)
		CHECK(restored.WindowOf(title) == desk.WindowOf(title));
	CHECK(restored.context.SaveWindows() == text);
	const DockNode layout = restored.context.GetDockLayout();
	REQUIRE(layout.children.size() == 2 && layout.children[1].children.size() == 2);
	CHECK(layout.children[1].children[0].selected == desk.Id("C") && layout.children[1].children[0].weight == 0.1f);
}

TEST(SavedWindows, RestoresOrderOnce)
{
	SavedDesk desk;
	desk.useSpace = false;
	desk.Settle();
	desk.context.RaiseWindow(desk.Id("B"));
	desk.context.RaiseWindow(desk.Id("A"));    // 뒤에서부터 C, D, B, A
	desk.Settle();
	const std::string text = desk.context.SaveWindows();

	SavedDesk restored;
	restored.useSpace = false;
	restored.titles = { "A", "C", "D" };
	REQUIRE(restored.context.LoadWindows(text));
	restored.Settle();
	CHECK(restored.FrontAt(200, 180) == desk.Id("A") && restored.context.GetActiveWindow() == desk.Id("A"));
	restored.titles.push_back("B");            // 나중에 연 창은 저장한 순서와 상관없이 앞에 나온다
	restored.Settle();
	CHECK(restored.FrontAt(200, 180) == desk.Id("B"));
	restored.context.RaiseWindow(desk.Id("C"));
	restored.Settle();
	CHECK(restored.FrontAt(200, 180) == desk.Id("C"));

	// 쓰는 중에 읽어도 된다. 저장한 뒤에 생긴 창은 맨 앞에 있다
	restored.titles.push_back("New");
	restored.Settle();
	restored.context.RaiseWindow(desk.Id("D"));
	REQUIRE(restored.context.LoadWindows(text));
	restored.Settle();
	CHECK(restored.FrontAt(200, 180) == desk.Id("New"));
	restored.titles.pop_back();
	restored.Settle();
	CHECK(restored.FrontAt(200, 180) == desk.Id("A"));
}

TEST(SavedWindows, FloatingWindowsStayInFrontOfDocked)
{
	SavedDesk desk;
	desk.Settle();
	const std::string floating = desk.context.SaveWindows();    // 모두 떠 있고 D가 맨 앞이다
	desk.context.SetDockLayout(DockNode::Window("D"));
	desk.Settle();
	const std::string docked = desk.context.SaveWindows();
	CHECK(desk.FrontAt(200, 180) == desk.Id("C") && desk.FrontAt(600, 500) == desk.Id("D"));
	REQUIRE(desk.context.LoadWindows(floating));
	desk.Settle();
	CHECK(desk.FrontAt(200, 180) == desk.Id("D") && !desk.context.GetDockLayout().children.size() && desk.context.GetDockLayout().windows.empty());
	REQUIRE(desk.context.LoadWindows(docked));
	desk.Settle();
	CHECK(desk.FrontAt(200, 180) == desk.Id("C") && desk.FrontAt(600, 500) == desk.Id("D"));
}

TEST(SavedWindows, RestoresDetachedWindow)
{
	constexpr Rect Screens[] = { { 0, 0, 1920, 1080 } };
	SavedDesk desk;
	desk.context.SetDesktop({ 500, 200 }, Screens);
	desk.context.SetWindowRect(desk.Id("A"), { -300, 50, 200, 150 });
	desk.Settle();
	REQUIRE(desk.context.GetDetachedWindows().size() == 1);
	const std::string text = desk.context.SaveWindows();

	// 백엔드가 모니터를 알려 주는 것은 첫 프레임이 끝난 뒤일 수 있다
	SavedDesk restored;
	REQUIRE(restored.context.LoadWindows(text));
	restored.Frame();
	CHECK(restored.context.SaveWindows() == text);
	restored.context.SetDesktop({ 500, 200 }, Screens);
	restored.Settle();
	REQUIRE(restored.context.GetDetachedWindows().size() == 1);
	CHECK((restored.context.GetDetachedWindows()[0].rect == Rect{ -300, 50, 200, 150 }));

	// 그 모니터가 없어졌으면 잡을 수 있는 곳에 나온다
	constexpr Rect Small[] = { { 0, 0, 800, 600 } };
	SavedDesk moved;
	REQUIRE(moved.context.LoadWindows(text));
	moved.context.SetDesktop({}, Small);
	moved.Settle();
	CHECK(moved.WindowOf("A").Right() > 10.0f);
}

TEST(SavedWindows, RejectsBrokenTextWithoutChanges)
{
	SavedDesk desk;
	desk.context.SetDockLayout(DockNode::Row({ DockNode::Window("A"), DockNode::Tabs({ "B", "C" }) }));
	desk.Settle();
	const std::string text = desk.context.SaveWindows();
	const std::string id = ToHex(desk.Id("D"));
	const std::string head = "ReverieWindows 1\n";
	const std::string moved = head + "Window " + id + " 1 2 300 400\n";

	std::string deep = moved;
	for (int i = 0; i < 100000; ++i)
		deep += "Row 1\n";
	const std::string broken[] =
	{
		"", "\n", "ReverieWindows 2\n", "ReverieWindows", "[Window][Debug]\nPos=60,60\n",
		moved + "Window " + id + " 1 2 300\nEnd\n",
		moved + "Window " + id + " 1 2 300 400 5\n",
		moved + "Window " + id + " nan 2 300 400\n",
		moved + "Window " + id + " 1 inf 300 400\n",
		moved + "Window " + id + " 1 2 1e30 400\n",
		moved + "Window " + id + " 1 2 0 400\n",
		moved + "Window 0 1 2 300 400\n",
		moved + "Window 123456789 1 2 300 400\n",
		moved + "Window xyz 1 2 300 400\n",
		moved + "Columns\n",
		moved + "Columns " + id + "\n",
		moved + "Columns 0 10 20\n",
		moved + "Columns " + id + " 10 -1\n",
		moved + "Columns " + id + " 10 nan\n",
		moved + "Columns " + id + " 10 x\n",
		moved + "Row 1\nColumns " + id + " 10 20\nEnd\n",
		moved + "Tabs 1\n",
		moved + "Tabs 1 *\n",
		moved + "Tabs x " + id + "\n",
		moved + "Row 1\nTabs 1 " + id + "\n",
		moved + "Row 1 2\nEnd\n",
		moved + "Row 1\nEnd\nEnd\nEnd\n",
		moved + "End 1\n",
		moved + "Row 1\nWindow " + id + " 1 2 300 400\nEnd\n",
		moved + "Diagonal 1\nEnd\n",
		deep,
	};
	for (const std::string& each : broken)
	{
		CHECK(!desk.context.LoadWindows(each));
		CHECK(!desk.context.LoadWindows(each + "End\n"));    // 끝 표시가 없어서 실패한 것이 아니다
		CHECK(desk.context.SaveWindows() == text);
	}

	// 도중에 잘린 파일. 마지막 줄 바꿈만 없는 것은 괜찮다
	for (std::size_t length = 0; length + 1 < text.size(); ++length)
		CHECK(!desk.context.LoadWindows(std::string_view(text).substr(0, length)));

	// 줄 끝과 들여쓰기는 상관없고, 이상한 비율이나 겹친 창은 배치가 정리한다
	REQUIRE(desk.context.LoadWindows("\r\n  ReverieWindows 1\r\n\r\nWindow " + id + " 1 2 300 400\r\nRow 0\r\n\tTabs -3 " + id + " " + id + "\r\nTabs 1 *" + id + "\r\nEnd\r\nEnd\r\n") == false);    // 첫 줄은 들여 쓰지 않는다
	REQUIRE(desk.context.LoadWindows("ReverieWindows 1\r\n\r\nWindow " + id + " 1 2 300 400\r\nRow 0\r\n\tTabs -3 " + id + " " + id + "\r\nTabs 1 *" + id + "\r\nEnd\r\nEnd"));
	desk.Settle();
	CHECK(desk.context.GetDockLayout().windows == std::vector{ desk.Id("D") });
	CHECK((desk.context.GetWindowRect(desk.Id("D")) == Rect{ 1, 2, 300, 400 }));
	REQUIRE(desk.context.LoadWindows(head + "End\n"));
	desk.Settle();
	CHECK(desk.context.GetDockLayout().windows.empty());
}
