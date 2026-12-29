#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "ReverieGUI/ReverieGUI.h"
#include "TestDesk.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::Desk;

namespace
{
	// (100, 100)에 있는 폭 200, 높이 60인 영역. 한 줄의 높이는 6이라서 열 줄이 보인다. 휠 한 칸은 60이다.
	struct ListDesk : Desk
	{
		int                      count = 1000;
		int                      selected = -1;
		ScrollDesc               desc = { .height = Size::Fixed(60) };
		std::vector<int>         built;                                    // 이번 프레임에 만든 줄
		std::function<void(int)> drawRow = [this](int _row) { (void)Selectable(context, Name(_row), _row == selected); };
		std::function<void()>    drawAbove = [] {};
		WidgetId                 area = InvalidWidgetId;

		ListDesk()
		{
			draw = [this]
			{
				context.BeginLayout("Test", { 100, 100, 200, 400 }, { .direction = Direction::Column });
				built.clear();
				area = context.GetId("List");
				{
					const ScrollScope list(context, "List", desc);
					drawAbove();
					for (const int i : ListRows(context, count, { .selected = selected }))
					{
						built.push_back(i);
						drawRow(i);
					}
				}
				context.EndLayout();
			};
		}

		static std::string Name(int _row) { return "Row " + std::to_string(_row); }
		WidgetId           RowId(int _row) const { return HashId(Name(_row), area); }
		bool               IsBuilt(int _row) const { return std::ranges::find(built, _row) != built.end(); }
		bool               IsFocused(int _row) const { return context.GetFocusId() == RowId(_row); }
		float              Offset() const { return context.GetScroll(area); }

		// 영역이 빈틈없이 차 있고 줄이 있어야 할 자리에 있다
		bool IsFilled() const
		{
			const std::optional<LayoutRect> view = context.GetLayoutRect(area);
			float covered = 0.0f;
			for (const int row : built)
			{
				const LayoutRect rect = context.GetLayoutRect(RowId(row)).value_or(LayoutRect{});
				if (rect.rect.y != view->rect.y - Offset() + static_cast<float>(row) * 6.0f)
					return false;
				covered += rect.visible.h;
			}
			return covered == std::min(view->rect.h, static_cast<float>(count) * 6.0f);
		}

		void Press(Key _key)
		{
			context.AddKey(_key);
			Frame();
			Frame();
		}

		void Wheel(float _steps)
		{
			context.AddMouseWheel(_steps);
			Frame();
		}
	};
}

TEST(ListRows, BuildsOnlyVisibleRows)
{
	ListDesk desk;
	desk.Frame();                             // 아직 영역의 크기를 모른다. 화면을 채울 만큼 만든다
	CHECK(desk.IsFilled() && desk.built.size() < 110);
	desk.Move(150, 130);
	CHECK(desk.IsFilled() && desk.built.size() < 16);
	CHECK(std::ranges::is_sorted(desk.built) && std::ranges::adjacent_find(desk.built) == desk.built.end());

	desk.context.SetScroll(desk.area, 3000.0f);
	desk.Frame();
	CHECK(desk.IsFilled() && desk.IsBuilt(500) && desk.IsBuilt(509) && !desk.IsBuilt(400) && desk.built.size() < 18);
	desk.context.SetScroll(desk.area, 1.0e6f);    // 끝을 넘어도 그 프레임에 끝이 보인다
	desk.Frame();
	CHECK(desk.Offset() == 5940.0f && desk.IsFilled());
}

TEST(ListRows, NeverShowsGapInFrameThatMoves)
{
	ListDesk desk;
	desk.Move(150, 130);
	desk.Wheel(-1);
	CHECK(desk.Offset() == 60.0f && desk.IsFilled());
	desk.Wheel(-40);
	CHECK(desk.Offset() == 2460.0f && desk.IsFilled());
	desk.Wheel(1000);
	CHECK(desk.Offset() == 0.0f && desk.IsFilled());

	desk.Press(Key::Tab);
	desk.context.AddKey(Key::End);
	desk.Frame();
	CHECK(desk.IsFilled());
	desk.Frame();
	CHECK(desk.Offset() == 5940.0f && desk.IsFilled() && desk.IsFocused(999));

	desk.Drag({ 295, 158 }, { 295, 110 });    // 스크롤바
	CHECK(desk.Offset() < 2000.0f && desk.IsFilled());
	desk.Release();
}

TEST(ListRows, FollowsCountInSameFrame)
{
	ListDesk desk;
	desk.count = 5;
	desk.desc.stickToEnd = true;
	desk.Move(150, 130);
	CHECK(desk.IsFilled() && desk.Offset() == 0.0f);
	for (const int count : { 11, 500, 501, 20, 3, 0, 700 })
	{
		desk.count = count;
		desk.Frame();
		CHECK(desk.IsFilled());
		CHECK(desk.Offset() == std::max(0.0f, static_cast<float>(count) * 6.0f - 60.0f));
	}

	desk.Wheel(1);                            // 끝에서 떨어지면 따라가지 않는다
	const float offset = desk.Offset();
	desk.count = 900;
	desk.Frame();
	CHECK(desk.Offset() == offset && desk.IsFilled());
}

TEST(ListRows, StaysRightBelowOtherContent)
{
	ListDesk desk;
	desk.drawAbove = [&] { const BoxScope box(desk.context, { .height = Size::Fixed(90) }); };
	desk.Move(150, 130);
	CHECK(desk.IsBuilt(0) && desk.built.size() < 16);
	desk.context.SetScroll(desk.area, 90.0f + 600.0f);
	desk.Frame();
	CHECK(desk.IsBuilt(100) && desk.IsBuilt(109) && !desk.IsBuilt(120));
	CHECK(desk.Shown(desk.RowId(100)).y == 100.0f && desk.Shown(desk.RowId(109)).Bottom() == 160.0f);
}

TEST(ListRows, KeyboardReachesHiddenRows)
{
	ListDesk desk;
	desk.Move(150, 130);
	desk.Press(Key::Tab);
	CHECK(desk.IsFocused(0));
	for (int i = 1; i < 30; ++i)
	{
		desk.Press(Key::Down);
		CHECK(desk.IsFocused(i) && desk.IsFilled());
	}
	desk.Press(Key::PageDown);
	CHECK(desk.IsFocused(39));
	desk.Press(Key::PageDown);
	CHECK(desk.IsFocused(49));
	desk.Press(Key::PageUp);
	CHECK(desk.IsFocused(39));
	desk.Press(Key::End);
	CHECK(desk.IsFocused(999));
	desk.Press(Key::Up);
	CHECK(desk.IsFocused(998));
	desk.Press(Key::Home);
	CHECK(desk.IsFocused(0) && desk.Offset() == 0.0f);

	// 휠로 멀리 가도 포커스는 그 줄에 남아 있고, 방향키를 누르면 돌아온다
	desk.Wheel(-20);
	desk.Frame();
	CHECK(desk.IsFocused(0) && desk.Offset() == 1200.0f);
	desk.Press(Key::Down);
	CHECK(desk.IsFocused(1) && desk.Offset() == 0.0f && desk.IsFilled());
}

TEST(ListRows, TabStartsAtHiddenSelectedRow)
{
	ListDesk desk;
	desk.selected = 700;
	desk.Move(150, 130);
	desk.Press(Key::Tab);
	CHECK(desk.IsFocused(700) && desk.IsFilled());
	CHECK(desk.Shown(desk.RowId(700)).Intersect({ 100, 100, 200, 60 }).h == 6.0f);
}

TEST(ListRows, HeldRowSurvivesScrolling)
{
	ListDesk desk;
	int dropped = -1;
	desk.drawRow = [&](int _row)
	{
		(void)Selectable(desk.context, ListDesk::Name(_row), false);
		DragSource(desk.context, _row, "Row");
		if (const std::optional<int> value = DropTarget<int>(desk.context))
			dropped = *value * 1000 + _row;
	};
	desk.Drag({ 150, 115 }, { 150, 133 });    // 2번 줄
	desk.Wheel(-20);
	desk.Frame();
	CHECK(desk.context.IsDragging() && desk.IsBuilt(2) && desk.Offset() == 1200.0f);
	desk.Release();
	CHECK(dropped == 2205);
}

TEST(ListRows, LeavingEarlyClosesRow)
{
	ListDesk desk;
	desk.draw = [&]
	{
		desk.context.BeginLayout("Test", { 100, 100, 200, 400 }, { .direction = Direction::Column });
		{
			const ScrollScope list(desk.context, "List", { .height = Size::Fixed(60) });
			for (const int i : ListRows(desk.context, 100))
			{
				if (i == 3)
					break;
			}
			(void)Button(desk.context, "Below");
		}
		{
			const ScrollScope list(desk.context, "Unused", { .height = Size::Fixed(60) });
			const ListRows rows(desk.context, 100);
		}
		desk.context.EndLayout();
	};
	desk.Frame();
	desk.Frame();
	const WidgetId below = HashId("Below", HashId("List", HashId("Test", InvalidWidgetId)));
	CHECK(desk.Shown(below).y == 700.0f);
}

// ---------------------------------------------------------------- 트리

TEST(ListRows, FlatTreeByKeyboard)
{
	// 0번 아래에 1~999번이 있다
	Desk desk;
	std::string log;
	bool open = false;
	const auto name = [](int _row) { return "Row " + std::to_string(_row); };
	WidgetId area = InvalidWidgetId;
	desk.draw = [&]
	{
		Context& context = desk.context;
		context.BeginLayout("Test", { 100, 100, 200, 60 }, { .direction = Direction::Column });
		area = context.GetId("List");
		{
			const ScrollScope list(context, "List");
			open = context.IsExpanded(context.GetId(name(0)));
			for (const int i : ListRows(context, open ? 1000 : 1))
			{
				const TreeScope node(context, name(i), { .leaf = i > 0, .depth = i > 0 ? 1 : 0, .parentRow = i > 0 ? 0 : -1 });
				if (node.IsClicked())
					log += std::to_string(i) + ' ';
			}
		}
		context.EndLayout();
	};
	const auto press = [&](Key _key)
	{
		desk.context.AddKey(_key);
		desk.Frame();
		desk.Frame();
	};
	desk.Frame();
	press(Key::Tab);
	press(Key::Right);
	CHECK(open && log.empty());
	press(Key::End);
	CHECK(log == "999 " && desk.context.GetScroll(area) == 5940.0f);
	press(Key::Left);                         // 화면에 없던 부모로 간다
	desk.Frame();
	CHECK(log == "999 0 " && desk.context.GetFocusId() == HashId(name(0), area) && desk.context.GetScroll(area) == 0.0f);
	press(Key::Left);
	CHECK(!open);

	desk.context.SetExpanded(HashId(name(0), area), true);
	desk.Click(124, 109);                     // 들여 쓴 줄에는 화살표가 없다
	CHECK(open && log == "999 0 1 ");
}
