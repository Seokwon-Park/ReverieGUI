#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

#include "ReverieGUI/ReverieGUI.h"
#include "TestDesk.h"
#include "TestFont.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::BuildTestFont;
using Reverie::Test::Desk;
using Reverie::Test::TestFontSize;

namespace
{
	struct Row
	{
		WidgetId id = InvalidWidgetId;
		int      clicks = 0;
		int      doubleClicks = 0;
		bool     open = false;

		void Read(const TreeScope& _node)
		{
			id = _node.GetId();
			clicks += _node.IsClicked();
			doubleClicks += _node.IsDoubleClicked();
			open = static_cast<bool>(_node);
		}
	};

	// (100, 100)부터 폭 200, 한 줄의 높이 6. 화살표는 x 104~120이고 한 단계마다 16씩 밀린다.
	//   Root > Child > Leaf
	//   Second
	struct TreeDesk : Desk
	{
		Row  root, child, leaf, second;
		bool defaultOpen = false;

		TreeDesk()
		{
			draw = [this]
			{
				context.BeginLayout("Test", { 100, 100, 200, 400 }, { .direction = Direction::Column });
				DrawTree();
				context.EndLayout();
			};
			Frame();
			Frame();
		}

		void DrawTree()
		{
			if (const TreeScope a(context, "Root", { .defaultOpen = defaultOpen }); root.Read(a), a)
				if (const TreeScope b(context, "Child"); child.Read(b), b)
				{
					const TreeScope c(context, "Leaf", { .leaf = true, .defaultOpen = true });
					leaf.Read(c);
				}
			const TreeScope d(context, "Second", { .leaf = true });
			second.Read(d);
		}
	};
}

TEST(Tree, ArrowTogglesAndLabelClicks)
{
	TreeDesk desk;
	CHECK((desk.Shown(desk.root.id) == Rect{ 100, 100, 200, 6 }));
	CHECK((desk.Shown(desk.second.id) == Rect{ 100, 106, 200, 6 }));

	desk.Press(110, 103);
	CHECK(desk.root.open);                      // 누르는 순간 펼친다
	desk.Release();
	desk.Frame();
	CHECK(desk.root.open && desk.root.clicks == 0);
	CHECK((desk.Shown(desk.child.id) == Rect{ 100, 106, 200, 6 }));    // 들여 써도 줄은 끝에서 끝까지 눌린다
	CHECK((desk.Shown(desk.second.id) == Rect{ 100, 112, 200, 6 }));

	desk.Click(200, 103);
	CHECK(desk.root.open && desk.root.clicks == 1);
	desk.Click(110, 103);
	CHECK(!desk.root.open && desk.root.clicks == 1);
	CHECK(!desk.context.GetLayoutRect(desk.child.id));
}

TEST(Tree, ArrowMovesWithDepth)
{
	TreeDesk desk;
	desk.Click(110, 103);
	desk.Click(110, 109);                       // 들여 쓴 빈자리는 화살표가 아니다
	CHECK(!desk.child.open && desk.child.clicks == 1);
	desk.Click(126, 109);
	CHECK(desk.child.open && desk.child.clicks == 1);
	desk.Click(142, 115);                       // 잎에는 화살표가 없어서 어디를 눌러도 고른다
	CHECK(!desk.leaf.open && desk.leaf.clicks == 1);
	desk.Click(110, 121);                       // 다 닫힌 뒤의 형제는 다시 첫 단계다
	CHECK(desk.second.clicks == 1);
}

TEST(Tree, IndentComesFromTheme)
{
	TreeDesk desk;
	desk.context.GetTheme().indent = 30.0f;     // Child의 화살표는 x 134~164로 옮겨 간다
	desk.Click(130, 103);
	CHECK(desk.root.open && desk.root.clicks == 0);
	desk.Click(126, 109);
	CHECK(!desk.child.open && desk.child.clicks == 1);
	desk.Click(160, 109);
	CHECK(desk.child.open && desk.child.clicks == 1);
}

TEST(Tree, PressOnArrowIsNeverClick)
{
	TreeDesk desk;
	desk.Press(110, 103);
	desk.context.AddMousePosition({ 200, 103 });
	desk.Frame();
	desk.Release();
	CHECK(desk.root.open && desk.root.clicks == 0);

	desk.Press(200, 103);                       // 반대로 글자를 누르고 화살표에서 떼면 고른 것이다
	desk.context.AddMousePosition({ 110, 103 });
	desk.Frame();
	desk.Release();
	CHECK(desk.root.open && desk.root.clicks == 1);
}

TEST(Tree, DoubleClick)
{
	TreeDesk desk;
	desk.Click(200, 103);
	CHECK(desk.root.clicks == 1 && desk.root.doubleClicks == 0);
	desk.Click(200, 103);
	CHECK(desk.root.clicks == 2 && desk.root.doubleClicks == 1);
	desk.Click(200, 103);
	CHECK(desk.root.clicks == 3 && desk.root.doubleClicks == 1);

	desk.Move(400, 300);
	desk.Click(110, 103);
	desk.Click(110, 103);
	CHECK(!desk.root.open && desk.root.doubleClicks == 1);
}

TEST(Tree, RemembersExpanded)
{
	TreeDesk desk;
	desk.defaultOpen = true;
	desk.Frame();
	CHECK(desk.root.open);                      // 건드리지 않은 동안은 기본값을 따른다
	desk.Click(110, 103);
	CHECK(!desk.root.open);

	const auto draw = desk.draw;
	desk.draw = [] {};
	desk.Frame();
	desk.draw = draw;
	desk.Frame();
	CHECK(!desk.root.open);

	desk.context.SetExpanded(desk.root.id, true);
	desk.Frame();
	CHECK(desk.root.open && desk.context.IsExpanded(desk.root.id));
}

TEST(Tree, PopupInsideStartsAtFirstDepth)
{
	TreeDesk desk;
	Row inner, after;
	desk.draw = [&]
	{
		Context& context = desk.context;
		context.BeginLayout("Test", { 100, 100, 200, 400 }, { .direction = Direction::Column });
		{
			const TreeScope root(context, "Root", { .defaultOpen = true });
			desk.root.Read(root);
			if (context.IsRightClicked(root.GetId()))
				context.OpenPopup(context.GetId("Menu"), { 400, 300, 10, 10 });
			if (const PopupScope menu(context, "Menu", { .minWidth = 100, .padding = {} }); menu)
				inner.Read(TreeScope(context, "Inner"));
			after.Read(TreeScope(context, "After"));
		}
		context.EndLayout();
	};
	desk.Move(200, 103);
	desk.context.AddMouseButton(MouseButton::Right, true);
	desk.Frame();
	desk.context.AddMouseButton(MouseButton::Right, false);
	desk.Frame();
	desk.Frame();
	CHECK(desk.context.GetDrawData().lists.size() == 2);

	const Rect row = desk.Shown(inner.id);
	CHECK(row.w == 98);
	desk.Click(row.x + 10, row.y + 3);
	CHECK(inner.open && inner.clicks == 0);
	desk.context.CloseAllPopups();
	desk.Click(126, 109);                       // 팝업이 끝나면 하던 깊이로 돌아온다
	CHECK(after.open && after.clicks == 0);
}

TEST(Section, TogglesAndPlacesContent)
{
	Desk desk;
	WidgetId header = InvalidWidgetId, inside = InvalidWidgetId, below = InvalidWidgetId;
	desk.draw = [&]
	{
		Context& context = desk.context;
		context.BeginLayout("Test", { 100, 100, 200, 400 }, { .direction = Direction::Column, .gap = 10 });
		if (const SectionScope section(context, "Same", { .padding = Padding::All(5) }); header = section.GetId(), section)
		{
			inside = context.GetId("Same");     // 안쪽은 ID 범위가 다르다
			(void)Button(context, "Same", Size::Grow());
		}
		below = context.GetId("Below");
		(void)Button(context, "Below", Size::Grow());
		context.EndLayout();
	};
	desk.Frame();
	desk.Frame();
	CHECK((desk.Shown(header) == Rect{ 100, 100, 200, 12 }));
	CHECK((desk.Shown(inside) == Rect{ 105, 117, 190, 12 }));    // 바깥의 간격이 제목과 내용 사이에 끼지 않는다
	CHECK((desk.Shown(below) == Rect{ 100, 144, 200, 12 }));

	desk.Press(250, 106);
	CHECK(desk.context.IsExpanded(header, true));                // 버튼처럼 뗄 때 바뀐다
	desk.Release();
	desk.Frame();
	CHECK(!desk.context.IsExpanded(header, true));
	CHECK((desk.Shown(below) == Rect{ 100, 122, 200, 12 }));
	CHECK(!desk.context.GetLayoutRect(inside));
	desk.Click(105, 106);
	CHECK(desk.context.IsExpanded(header) && desk.context.GetLayoutRect(inside));
}

namespace
{
	constexpr std::array<std::string_view, 3> TabNames = { "A##1", "A", "AAAAAAAAAAAAAAAA" };

	struct TabsDesk : Desk
	{
		int   index = 0;
		int   changes = 0;
		float width = 600;

		TabsDesk()
		{
			draw = [this]
			{
				context.BeginLayout("Test", { 100, 100, width, 400 }, { .direction = Direction::Column });
				changes += Tabs(context, "Tabs", index, TabNames);
				context.EndLayout();
			};
			Frame();
			Frame();
		}

		Rect Tab(int _index) const { return Shown(HashId(static_cast<std::uint64_t>(_index), HashId("Tabs", HashId("Test", InvalidWidgetId)))); }
	};
}

TEST(Tabs, PressSelects)
{
	TabsDesk desk;                              // 글꼴이 없으면 탭의 폭은 양쪽 여백 32다
	CHECK((desk.Tab(1) == Rect{ 132, 100, 32, 12 }));
	desk.Press(140, 105);
	CHECK(desk.index == 1 && desk.changes == 1);
	desk.Release();
	CHECK(desk.changes == 1);
	desk.Click(140, 105);
	CHECK(desk.index == 1 && desk.changes == 1);
	desk.Click(170, 105);
	CHECK(desk.index == 2 && desk.changes == 2);
	desk.Click(200, 105);                       // 탭이 없는 자리
	CHECK(desk.index == 2 && desk.changes == 2);

	desk.index = -1;                            // 고른 것이 없어도 된다
	desk.Frame();
	CHECK(desk.index == -1 && desk.changes == 2);
	desk.Click(105, 105);
	CHECK(desk.index == 0 && desk.changes == 3);
}

TEST(Tabs, LongTabsShrinkFirst)
{
	TabsDesk desk;
	Font* font = desk.context.AddFont(BuildTestFont(), TestFontSize);
	const float shortWidth = std::ceil(font->MeasureText("A").x) + 32;
	const float longWidth = std::ceil(font->MeasureText(TabNames[2]).x) + 32;
	desk.Frame();
	CHECK(desk.Tab(0).w == shortWidth && desk.Tab(1).w == shortWidth);    // ## 뒤는 폭에 들어가지 않는다
	CHECK(desk.Tab(2).w == longWidth);

	desk.width = shortWidth * 2 + longWidth - 50;
	desk.Frame();
	CHECK(desk.Tab(0).w == shortWidth && desk.Tab(1).w == shortWidth);
	CHECK(desk.Tab(2).w == longWidth - 50);
	desk.width = 98;                            // 모두 줄어든다
	desk.Frame();
	CHECK(desk.Tab(2).Right() <= 100 + 98);
}

TEST(Tabs, SelectedTabContinuesIntoPanel)
{
	TabsDesk desk;
	desk.index = 1;
	desk.Frame();
	const Theme& theme = desk.context.GetTheme();
	float left = 1000.0f;
	float right = 0.0f;
	bool hasStrip = false;
	for (const Vertex& vertex : desk.context.GetDrawData().lists[0]->GetVertices())
	{
		hasStrip = hasStrip || vertex.color == theme.titleBar;
		if (vertex.color != theme.panel)
			continue;
		left = std::min(left, vertex.position.x);
		right = std::max(right, vertex.position.x);
	}
	CHECK(hasStrip);
	CHECK(left == desk.Tab(1).x && right == desk.Tab(1).Right());    // 고른 탭만 본문과 같은 색이다
}
