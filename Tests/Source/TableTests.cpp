#include <algorithm>
#include <string>
#include <vector>

#include "ReverieGUI/ReverieGUI.h"
#include "TestDesk.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::Desk;

namespace
{
	// (100, 100)에 있는 폭 300, 높이 66인 표. 제목과 줄의 높이는 6이라서 열 줄이 보인다. 줄이 많으면 스크롤바가 10을 쓴다.
	struct TableDesk : Desk
	{
		std::vector<TableColumn> columns = { { "Name" }, { "Date", Size::Fixed(80), Align::Start, true, true }, { "Size", Size::Fixed(50), Align::End } };
		int                      count = 5;
		int                      selected = -1;
		int                      activated = -1;
		int                      sortChanges = 0;
		TableSort                sort;
		TableDesc                desc = { .height = Size::Fixed(66) };
		float                    width = 300.0f;
		std::vector<int>         built;
		WidgetId                 table = InvalidWidgetId;

		TableDesk()
		{
			desc.sort = &sort;
			draw = [this]
			{
				context.BeginLayout("Test", { 100, 100, width, 400 }, { .direction = Direction::Column });
				built.clear();
				{
					const TableScope scope(context, "Table", columns, desc);
					table = scope.GetId();
					sortChanges += scope.IsSortChanged();
					for (const int i : ListRows(context, count, { .selected = selected }))
					{
						built.push_back(i);
						TableRowScope row(scope, Name(i), { .selected = i == selected });
						if (row.IsClicked())
							selected = i;
						if (row.IsActivated())
							activated = i;
						for (std::size_t column = 0; column < columns.size(); ++column)
						{
							row.NextColumn();
							const BoxScope mark(context, { .width = Size::Fixed(4), .height = Size::Fixed(2) }, CellMark(i, column));
						}
					}
				}
				context.EndLayout();
			};
		}

		static std::string Name(int _row) { return "Row " + std::to_string(_row); }
		static WidgetId    CellMark(int _row, std::size_t _column) { return HashId(static_cast<std::uint64_t>(_row * 10) + _column, HashId("Mark", InvalidWidgetId)); }
		WidgetId           PageId() const { return HashId(desc.page.empty() ? "##Page" : desc.page, table); }
		WidgetId           RowId(int _row) const { return HashId(Name(_row), PageId()); }
		Rect               Header(std::size_t _column) const { return Shown(HashId(columns[_column].name, table)); }
		float              Width(std::size_t _column) const { return Header(_column).w; }

		// 줄의 칸이 제목과 세로로 맞는다. 칸의 안쪽 여백은 8이다
		bool IsAligned(int _row) const
		{
			for (std::size_t i = 0; i < columns.size(); ++i)
			{
				const Rect header = Header(i);
				const Rect mark = Shown(CellMark(_row, i));
				if (columns[i].align == Align::End ? mark.Right() != header.Right() - 8.0f : mark.x != header.x + 8.0f)
					return false;
			}
			return true;
		}

		void Wait()    // 다음에 누르는 것이 두 번 누른 것으로 이어지지 않게 한다
		{
			context.BeginFrame(1.0f, display);
			draw();
			context.EndFrame();
		}

		void ClickOnce(float _x, float _y) { Wait(); Click(_x, _y); }

		void DragBorder(std::size_t _column, float _distance)    // _column의 오른쪽 경계
		{
			Wait();
			const float x = Header(_column).Right();
			Drag({ x, 103 }, { x + _distance, 103 });
			Release();
			Frame();
		}

		void PressKey(Key _key)
		{
			context.AddKey(_key);
			Frame();
			Frame();
		}
	};
}

TEST(Table, AlignsCellsWithHeader)
{
	TableDesk desk;
	desk.Move(10, 10);
	CHECK(desk.Header(0) == Rect(100, 100, 170, 6) && desk.Header(1) == Rect(270, 100, 80, 6) && desk.Header(2) == Rect(350, 100, 50, 6));
	CHECK(desk.Shown(desk.RowId(0)) == Rect(100, 106, 300, 6) && desk.IsAligned(0) && desk.IsAligned(4));

	desk.count = 1000;    // 스크롤바가 나타나는 동안에도 어긋난 프레임이 없다
	for (int i = 0; i < 4; ++i)
	{
		desk.Frame();
		CHECK(desk.IsAligned(0));
	}
	CHECK(desk.Width(0) == 160.0f && desk.built.size() < 16);

	desk.context.SetScale(1.25f);
	desk.Move(10, 10);
	CHECK(desk.IsAligned(0) && desk.IsAligned(5));
}

TEST(Table, KeepsHeaderWhileScrolling)
{
	TableDesk desk;
	desk.count = 1000;
	desk.Move(150, 130);
	desk.context.AddMouseWheel(-5);
	desk.Frame();
	CHECK(desk.context.GetScroll(desk.PageId()) == 300.0f && desk.Header(0).y == 100.0f);
	CHECK(desk.Shown(desk.RowId(50)).y == 106.0f && desk.IsAligned(50));

	desk.context.SetScroll(desk.PageId(), 303.0f);    // 제목 아래로 들어간 줄은 눌리지 않는다
	desk.ClickOnce(150, 104);
	CHECK(desk.selected == -1 && desk.sortChanges == 1);
	desk.ClickOnce(150, 107);
	CHECK(desk.selected == 50);
}

TEST(Table, SortsByClickedColumn)
{
	TableDesk desk;
	desk.ClickOnce(150, 103);
	CHECK((desk.sort == TableSort{ 0, true }) && desk.sortChanges == 1);
	desk.ClickOnce(150, 103);
	CHECK((desk.sort == TableSort{ 0, false }) && desk.sortChanges == 2);
	desk.ClickOnce(300, 103);    // 날짜는 큰 것부터
	CHECK((desk.sort == TableSort{ 1, true }) && desk.sortChanges == 3);
	desk.ClickOnce(375, 103);
	CHECK((desk.sort == TableSort{ 2, false }) && desk.sortChanges == 4);

	desk.columns[0].sortable = false;
	desk.ClickOnce(150, 103);
	desk.desc.sort = nullptr;
	desk.ClickOnce(300, 103);
	CHECK((desk.sort == TableSort{ 2, false }) && desk.sortChanges == 4 && desk.selected == -1);
}

TEST(Table, ResizesColumnsOnBothSidesOfBorder)
{
	TableDesk desk;
	desk.Move(10, 10);
	desk.DragBorder(1, 20);    // Fixed | Fixed
	CHECK(desk.Width(0) == 170.0f && desk.Width(1) == 100.0f && desk.Width(2) == 30.0f && desk.IsAligned(0));
	desk.DragBorder(0, -30);    // Grow | Fixed
	CHECK(desk.Width(0) == 140.0f && desk.Width(1) == 130.0f && desk.Width(2) == 30.0f && desk.IsAligned(0));
	CHECK(desk.sortChanges == 0);    // 경계를 누른 것은 제목을 누른 것이 아니다

	desk.DragBorder(1, 500);    // 끝까지 밀어도 다시 잡을 수 있다
	CHECK(desk.Width(1) == 136.0f && desk.Width(2) == 24.0f);
	desk.DragBorder(0, -500);
	CHECK(desk.Width(0) == 24.0f && desk.Width(1) == 252.0f);

	desk.width = 400.0f;    // 늘어난 폭은 Grow인 열이 갖는다
	desk.Frame();
	CHECK(desk.Width(0) == 124.0f && desk.Width(1) == 252.0f && desk.Width(2) == 24.0f);
}

TEST(Table, FollowsMouseBetweenGrowingColumns)
{
	TableDesk desk;
	desk.columns = { { "A" }, { "B", Size::Fixed(60) }, { "C", Size::Grow(2) }, { "D" } };    // 60, 60, 120, 60
	desk.Move(10, 10);
	CHECK(desk.Width(0) == 60.0f && desk.Width(2) == 120.0f);
	desk.DragBorder(0, 17);    // 떨어져 있는 Grow는 움직이지 않는다
	CHECK(desk.Width(0) == 77.0f && desk.Width(1) == 43.0f && desk.Width(2) == 120.0f && desk.Width(3) == 60.0f);
	desk.DragBorder(2, -33);
	CHECK(desk.Width(0) == 77.0f && desk.Width(1) == 43.0f && desk.Width(2) == 87.0f && desk.Width(3) == 93.0f);
}

TEST(Table, ShowsResizeCursorOnBorder)
{
	TableDesk desk;
	desk.Move(10, 10);
	desk.Move(270, 103);
	CHECK(desk.context.GetMouseCursor() == MouseCursor::ResizeHorizontal);
	desk.Move(250, 103);
	CHECK(desk.context.GetMouseCursor() == MouseCursor::Arrow);
	desk.Move(270, 109);    // 줄에는 경계가 없다
	CHECK(desk.context.GetMouseCursor() == MouseCursor::Arrow);
}

TEST(Table, RestoresWidthsOnDoubleClick)
{
	TableDesk desk;
	desk.Move(10, 10);
	desk.DragBorder(0, -40);
	CHECK(desk.Width(0) == 130.0f);

	desk.ClickOnce(230, 103);
	CHECK(desk.Width(0) == 130.0f);    // 한 번 누르는 것으로는 바뀌지 않는다
	desk.Press(230, 103);
	desk.context.AddMousePosition({ 233, 103 });    // 누른 손이 조금 움직여도 돌아온 채로 있다
	desk.Frame();
	desk.Release();
	desk.Frame();
	CHECK(desk.Width(0) == 170.0f && desk.Width(1) == 80.0f && desk.Width(2) == 50.0f);
}

TEST(Table, RemembersScrollPerPageAndSharesWidths)
{
	TableDesk desk;
	desk.count = 1000;
	desk.desc.page = "First";
	desk.Move(10, 10);
	desk.DragBorder(1, 10);
	desk.context.SetScroll(desk.PageId(), 600.0f);
	desk.Frame();

	desk.desc.page = "Second";
	desk.Move(10, 10);
	CHECK(desk.context.GetScroll(desk.PageId()) == 0.0f && desk.Width(1) == 90.0f && desk.IsAligned(0));
	desk.desc.page = "First";
	desk.Move(10, 10);
	CHECK(desk.context.GetScroll(desk.PageId()) == 600.0f && desk.IsAligned(100));

	desk.columns.pop_back();    // 열이 달라졌으면 예전 폭을 쓰지 않는다
	desk.Move(10, 10);
	CHECK(desk.Width(1) == 80.0f && desk.IsAligned(100));
}

TEST(Table, SavesChangedWidthsWithWindows)
{
	TableDesk desk;
	desk.Move(10, 10);
	const std::string untouched = desk.context.SaveWindows();
	CHECK(untouched.find("Columns") == std::string::npos);
	desk.DragBorder(1, 20);
	desk.DragBorder(0, -30.25f);
	const std::string text = desk.context.SaveWindows();

	TableDesk restored;
	REQUIRE(restored.context.LoadWindows(text));
	CHECK(restored.context.SaveWindows() == text);    // 표를 아직 열지 않았어도 남는다
	restored.Move(10, 10);
	for (std::size_t i = 0; i < 3; ++i)
		CHECK(restored.Width(i) == desk.Width(i));
	CHECK(restored.Width(2) == 30.0f && restored.IsAligned(0) && restored.context.SaveWindows() == text);

	REQUIRE(restored.context.LoadWindows(untouched));    // 적혀 있지 않은 표는 처음 폭이다
	restored.Move(10, 10);
	CHECK(restored.Width(0) == 170.0f && restored.Width(1) == 80.0f && restored.context.SaveWindows() == untouched);

	REQUIRE(restored.context.LoadWindows(text));
	restored.columns.pop_back();    // 새 버전의 앱에서 열이 달라졌다
	restored.Move(10, 10);
	CHECK(restored.Width(1) == 80.0f && restored.IsAligned(0));
}

TEST(Table, SelectsRowsWithMouseAndKeyboard)
{
	TableDesk desk;
	desk.count = 1000;
	desk.ClickOnce(380, 115);    // 칸이 아니라 줄 전체가 눌린다
	CHECK(desk.selected == 1 && desk.activated == -1);
	desk.PressKey(Key::Down);
	CHECK(desk.selected == 2);
	desk.PressKey(Key::End);
	CHECK(desk.selected == 999 && desk.IsAligned(999) && desk.activated == -1);
	desk.PressKey(Key::Enter);
	CHECK(desk.activated == 999);

	desk.context.SetScroll(desk.PageId(), 0.0f);
	desk.ClickOnce(150, 121);
	CHECK(desk.selected == 2 && desk.activated == 999);
	desk.Click(150, 121);
	CHECK(desk.activated == 2);
}

TEST(Table, MovesFromHeaderToSelectedRowWithTab)
{
	TableDesk desk;
	desk.count = 1000;
	desk.selected = 500;
	desk.Move(10, 10);
	desk.PressKey(Key::Tab);
	desk.PressKey(Key::Tab);
	CHECK(desk.context.GetFocusId() == HashId("Date", desk.table) && desk.context.GetScroll(desk.PageId()) == 0.0f);
	desk.PressKey(Key::Enter);
	CHECK((desk.sort == TableSort{ 1, true }));
	desk.PressKey(Key::Tab);
	desk.PressKey(Key::Tab);
	CHECK(desk.context.GetFocusId() == desk.RowId(500));
	CHECK(desk.Shown(desk.RowId(500)).y >= 106.0f && desk.Shown(desk.RowId(500)).Bottom() <= 166.0f);
}
