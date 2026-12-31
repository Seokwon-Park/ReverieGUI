#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "ReverieGUI/ReverieGUI.h"
#include "TestDesk.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::Desk;

namespace
{
	constexpr KeyModifiers Ctrl = { .ctrl = true };
	constexpr KeyModifiers Shift = { .shift = true };
	constexpr KeyModifiers CtrlShift = { .ctrl = true, .shift = true };

	// 트리의 줄이 여러 개 있는 목록. 한 줄의 높이는 6이다
	struct SelectionDesk : Desk
	{
		std::vector<char>     selected;
		int                   anchor = -1;
		int                   drops = 0;
		std::vector<WidgetId> ids;

		explicit SelectionDesk(int _count = 8)
			: selected(static_cast<std::size_t>(_count))
			, ids(static_cast<std::size_t>(_count))
		{
			draw = [this]
			{
				const int count = static_cast<int>(selected.size());
				context.BeginLayout("Test", { 0, 0, 200, 60 }, { .direction = Direction::Column });
				std::optional<SelectionChange> change;
				{
					const ScrollScope list(context, "List");
					for (const int i : ListRows(context, count, { .selected = anchor }))
					{
						const std::size_t index = static_cast<std::size_t>(i);
						const TreeScope row(context, "Row " + std::to_string(i), { .selected = selected[index] != 0, .leaf = true });
						ids[index] = row.GetId();
						DragSource(context, i, "Row");
						drops += DropTarget<int>(context).has_value();
						if (row.IsClicked())
							change = GetSelectionChange(context, i, selected[index] != 0, anchor);
					}
				}
				context.EndLayout();
				if (change)
				{
					for (int i = 0; i < count; ++i)
						selected[static_cast<std::size_t>(i)] = change->Contains(i, selected[static_cast<std::size_t>(i)] != 0);
					anchor = change->anchor;
				}
			};
			Frame();
			Frame();
		}

		void ClickRow(int _row, KeyModifiers _modifiers = {})
		{
			const Rect rect = Shown(ids[static_cast<std::size_t>(_row)]);
			Move(rect.x + 100, rect.y + 3);
			context.AddMouseButton(MouseButton::Left, true, _modifiers);
			Frame();
			context.AddMouseButton(MouseButton::Left, false, _modifiers);
			Frame();
			Frame();
		}

		void Type(Key _key, KeyModifiers _modifiers = {})
		{
			context.AddKey(_key, _modifiers);
			Frame();
			Frame();
		}

		// 고른 줄의 번호를 이어 붙인 것
		std::string Selected() const
		{
			std::string result;
			for (std::size_t i = 0; i < selected.size(); ++i)
				result += selected[i] != 0 ? std::to_string(i) : "";
			return result;
		}
	};
}

TEST(Selection, ClickSelectsOneAndCtrlToggles)
{
	SelectionDesk desk;
	desk.ClickRow(2);
	CHECK(desk.Selected() == "2");
	desk.ClickRow(5, Ctrl);
	desk.ClickRow(0, Ctrl);
	CHECK(desk.Selected() == "025");
	desk.ClickRow(2, Ctrl);
	CHECK(desk.Selected() == "05");
	desk.ClickRow(5);                // 이미 고른 줄도 그냥 누르면 그 줄만 남는다
	CHECK(desk.Selected() == "5");
	desk.ClickRow(5, Ctrl);
	CHECK(desk.Selected().empty());
}

TEST(Selection, ShiftSelectsFromAnchor)
{
	SelectionDesk desk;
	desk.ClickRow(3, Shift);         // 시작할 줄이 없으면 그 줄만 고른다
	CHECK(desk.Selected() == "3");
	desk.ClickRow(5, Shift);
	CHECK(desk.Selected() == "345");
	desk.ClickRow(1, Shift);         // 시작한 줄은 그대로다
	CHECK(desk.Selected() == "123");

	desk.ClickRow(6, Ctrl);
	CHECK(desk.Selected() == "1236");
	desk.ClickRow(7, CtrlShift);     // Ctrl로 누른 줄부터 더한다
	CHECK(desk.Selected() == "12367");
	desk.ClickRow(5, Shift);
	CHECK(desk.Selected() == "56");
}

TEST(Selection, ArrowsWithShiftExtend)
{
	SelectionDesk desk;
	desk.ClickRow(3);
	desk.Type(Key::Down, Shift);
	desk.Type(Key::Down, Shift);
	CHECK(desk.Selected() == "345");
	desk.Type(Key::Up, Shift);
	CHECK(desk.Selected() == "34");
	desk.Type(Key::Home, Shift);
	CHECK(desk.Selected() == "0123");
	desk.Type(Key::Down);
	CHECK(desk.Selected() == "1");

	// 마우스에 쓴 키가 다음 방향키에 남아 있지 않다
	desk.ClickRow(3, Shift);
	CHECK(desk.Selected() == "123");
	desk.Type(Key::Down);
	CHECK(desk.Selected() == "4");
	desk.Type(Key::Down, Shift);
	desk.Type(Key::Space);           // 방향키에 쓴 키도 남지 않는다
	CHECK(desk.Selected() == "5");
}

TEST(Selection, RangeReachesRowsThatAreNotBuilt)
{
	SelectionDesk desk(200);
	desk.ClickRow(1);
	desk.Type(Key::End, Shift);
	std::size_t count = 0;
	for (const char row : desk.selected)
		count += row != 0;
	CHECK(count == 199 && desk.selected[0] == 0 && desk.anchor == 1);
}

TEST(Selection, DraggingKeepsSelection)
{
	SelectionDesk desk;
	desk.ClickRow(2);
	desk.ClickRow(4, Shift);
	const Rect from = desk.Shown(desk.ids[3]);
	const Rect to = desk.Shown(desk.ids[7]);
	desk.Drag({ from.x + 100, from.y + 3 }, { to.x + 100, to.y + 3 });
	desk.Frame();
	desk.Release();
	desk.Frame();
	CHECK(desk.drops == 1 && desk.Selected() == "234");
}

TEST(Selection, HoveredRowStillLooksSelected)
{
	Desk desk;
	bool isSelected = false;
	desk.draw = [&]
	{
		desk.context.BeginLayout("Test", { 0, 0, 200, 60 }, { .direction = Direction::Column });
		(void)Selectable(desk.context, "Row", isSelected);
		desk.context.EndLayout();
	};
	// 줄의 배경. 배경이 없으면 아무것도 그리지 않는다
	const auto color = [&]
	{
		const DrawData& data = desk.context.GetDrawData();
		return data.lists.empty() || data.lists[0]->GetVertices().empty() ? Transparent : data.lists[0]->GetVertices()[0].color;
	};
	desk.Frame();                    // 줄의 자리가 정해져야 마우스가 위에 있는 것을 안다
	desk.Move(100, 3);
	const Color hovered = color();
	CHECK(hovered == desk.context.GetTheme().rowHovered);
	isSelected = true;
	desk.Frame();
	const Color both = color();
	desk.Move(100, 300);
	CHECK(color() == desk.context.GetTheme().selection);
	CHECK(both != hovered && both != color());
}
