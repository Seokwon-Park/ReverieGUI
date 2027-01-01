#include <cstdio>
#include <string>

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
	// 왼쪽은 바탕에 놓인 위젯, 오른쪽은 디버그 창
	struct DebugDesk : Desk
	{
		bool     open = true;
		int      saves = 0;
		int      news = 0;
		WidgetId root = HashId("Main", InvalidWidgetId);
		WidgetId save = InvalidWidgetId;
		WidgetId off = InvalidWidgetId;
		WidgetId file = InvalidWidgetId;
		WidgetId create = InvalidWidgetId;
		WidgetId window = HashId("GUI Debug", InvalidWidgetId);

		DebugDesk()
		{
			context.AddFont(BuildTestFont(), TestFontSize);
			draw = [this]
			{
				context.BeginLayout("Main", { 0, 0, 300, 400 }, { .direction = Direction::Column, .gap = 10 });
				{
					const MenuBarScope bar(context);
					file = context.GetId("File");
					if (const MenuScope menu(context, "File"); menu)
					{
						create = context.GetId("New");
						news += MenuItem(context, "New");
					}
				}
				{
					const ScrollScope list(context, "List", { .height = Size::Fixed(200) });
					save = context.GetId("A##Save");
					saves += Button(context, "A##Save");
					const DisabledScope disabled(context);
					off = context.GetId("B");
					(void)Button(context, "B");
				}
				context.EndLayout();
				if (open)
					DebugWindow(context, { .rect = { 400, 0, 400, 600 }, .open = &open });
			};
			for (int i = 0; i < 3; ++i)
				Frame();
		}

		void PressPickKeys()
		{
			context.AddKey(Key::C, { .ctrl = true, .shift = true });
			Frame();
		}

		void ClickOn(WidgetId _id)
		{
			const Rect rect = Shown(_id);
			Click(rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f);
		}

		// 트리에서 그 상자의 줄
		WidgetId GetRowId(WidgetId _key) const
		{
			char marker[16];
			std::snprintf(marker, sizeof(marker), "###%08X", static_cast<unsigned>(_key));
			return HashId(marker, HashId("Boxes", HashId("##Body", window)));
		}

		bool IsRowShown(WidgetId _key) const
		{
			const auto row = context.GetLayoutRect(GetRowId(_key));
			return row && !row->visible.IsEmpty();
		}
	};
}

// ---------------------------------------------------------------- 화면에서 고르기

TEST(DebugWindow, PicksWithoutPressingTheWidget)
{
	DebugDesk desk;
	CHECK(desk.context.GetInspectedId() == InvalidWidgetId);

	desk.PressPickKeys();
	CHECK(desk.context.IsPicking());
	desk.ClickOn(desk.save);
	CHECK(!desk.context.IsPicking());
	CHECK(desk.context.GetInspectedId() == desk.save);    // 안의 글자가 아니라 버튼이다
	CHECK(desk.saves == 0);

	desk.ClickOn(desk.save);    // 고른 뒤에는 평소처럼 눌린다
	CHECK(desk.saves == 1);
}

TEST(DebugWindow, PickButtonStartsPicking)
{
	DebugDesk desk;
	desk.ClickOn(HashId("###Pick", HashId("##Body", desk.window)));
	CHECK(desk.context.IsPicking());

	// 디버그 창 자신은 고를 수 없다. 누르면 그만둔다
	desk.ClickOn(HashId("###Pick", HashId("##Body", desk.window)));
	CHECK(!desk.context.IsPicking());
	CHECK(desk.context.GetInspectedId() == InvalidWidgetId);
}

TEST(DebugWindow, PicksDisabledWidgets)
{
	DebugDesk desk;
	desk.PressPickKeys();
	desk.ClickOn(desk.off);
	CHECK(desk.context.GetInspectedId() == desk.off);
}

TEST(DebugWindow, StopsWithEscapeOrTheSameKeys)
{
	DebugDesk desk;
	desk.PressPickKeys();
	CHECK(desk.context.WantsMouse({ 390, 590 }));    // 아무것도 없는 곳
	CHECK(desk.context.WantsKey(Key::Escape));
	desk.context.AddKey(Key::Escape);
	desk.Frame();
	CHECK(!desk.context.IsPicking());

	desk.PressPickKeys();
	CHECK(desk.context.IsPicking());
	desk.PressPickKeys();
	CHECK(!desk.context.IsPicking());
}

// 메뉴를 열어 두고 그 안의 줄을 고른다
TEST(DebugWindow, KeepsMenuOpenWhilePicking)
{
	DebugDesk desk;
	desk.ClickOn(desk.file);
	const WidgetId popup = HashId("##Popup", desk.file);
	REQUIRE(desk.context.IsPopupOpen(popup));
	desk.Frame();

	desk.PressPickKeys();
	desk.ClickOn(desk.create);
	CHECK(desk.context.GetInspectedId() == desk.create);
	CHECK(desk.news == 0);
	CHECK(desk.context.IsPopupOpen(popup));
}

TEST(DebugWindow, PicksAtOtherScales)
{
	DebugDesk desk;
	desk.context.SetScale(2.0f);
	desk.display = { 1600, 1200 };
	desk.Frame();
	desk.Frame();

	desk.PressPickKeys();
	const Rect rect = desk.Shown(desk.save);
	desk.Click((rect.x + rect.w * 0.5f) * 2.0f, (rect.y + rect.h * 0.5f) * 2.0f);
	CHECK(desk.context.GetInspectedId() == desk.save);
}

// ---------------------------------------------------------------- 트리

TEST(DebugWindow, RevealsPickedRowAndSelectsByRow)
{
	DebugDesk desk;
	CHECK(desk.IsRowShown(desk.root));
	CHECK(!desk.IsRowShown(desk.save));    // 처음에는 접혀 있다

	desk.PressPickKeys();
	desk.ClickOn(desk.save);
	desk.Frame();
	CHECK(desk.IsRowShown(desk.save));

	// 마우스를 올리면 모든 것 위에 테두리를 하나 더 그린다
	desk.Move(350, 590);
	const std::size_t before = desk.context.GetDrawData().lists.size();
	const Rect row = desk.Shown(desk.GetRowId(desk.root));
	REQUIRE(!row.IsEmpty());
	desk.Move(row.x + row.w - 20.0f, row.y + row.h * 0.5f);
	desk.Frame();
	CHECK(desk.context.GetDrawData().lists.size() == before + 1);

	desk.Click(row.x + row.w - 20.0f, row.y + row.h * 0.5f);
	CHECK(desk.context.GetInspectedId() == desk.root);
	CHECK(!desk.IsRowShown(desk.window));    // 자기 자신은 없다
}

// ---------------------------------------------------------------- 이름과 수명

TEST(DebugWindow, NamesIdsByTheirLabels)
{
	DebugDesk desk;
	CHECK(desk.context.GetIdPath(desk.save) == "Main / List / A##Save");
	CHECK(desk.context.GetIdPath(InvalidWidgetId).empty());
	CHECK(desk.context.GetIdPath(0x1234ABCDu) == "0x1234ABCD");
}

TEST(DebugWindow, StopsRecordingWhenClosed)
{
	DebugDesk desk;
	desk.PressPickKeys();
	desk.open = false;
	desk.Frame();
	desk.Frame();
	CHECK(!desk.context.IsPicking());
	CHECK(desk.context.GetIdPath(desk.save).empty());

	desk.PressPickKeys();    // 창이 없으면 앱의 키다
	CHECK(!desk.context.IsPicking());
	desk.ClickOn(desk.save);
	CHECK(desk.saves == 1);
}
