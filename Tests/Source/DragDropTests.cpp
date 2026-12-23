#include <algorithm>
#include <optional>
#include <string>
#include <vector>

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
	struct Item { int index = 0; };
	struct Other { int index = 0; };

	// 높이 20짜리 줄 세 개가 (100, 100)부터 폭 200으로 놓여 있다. 모두 끌 수 있고 모두 받는다.
	// 2번 줄은 0번을 받지 않는다.
	struct RowsDesk : Desk
	{
		WidgetId         list = InvalidWidgetId;
		WidgetId         ids[3] = {};
		int              clicks[3] = {};
		int              hidden = -1;           // 이 줄은 그리지 않는다
		std::vector<int> drops[4];              // 줄마다 받은 것. 3은 목록 전체다
		std::vector<int> others;
		int              dragged = -1;          // 프레임이 끝날 때 끌고 있던 것

		RowsDesk()
		{
			draw = [this]
			{
				context.BeginLayout("Test", { 100, 100, 200, 100 }, { .direction = Direction::Column });
				DrawRows();
				context.EndLayout();
			};
			Frame();
			Frame();
		}

		void DrawRows()
		{
			list = context.GetId("List");
			const BoxScope box(context, { .width = Size::Grow(), .height = Size::Grow(), .direction = Direction::Column }, list);
			if (const auto dropped = DropTarget<Item>(context, list))
				drops[3].push_back(dropped->index);
			for (int i = 0; i < 3; ++i)
			{
				if (i == hidden)
					continue;
				ids[i] = context.GetId(static_cast<std::uint64_t>(i));
				clicks[i] += context.ButtonBehavior(ids[i]).clicked;
				const BoxScope row(context, { .width = Size::Grow(), .height = Size::Fixed(20) }, ids[i]);
				DragSource(context, Item{ i }, "A");
				if (const auto dropped = DropTarget<Item>(context, [i](const Item& _item) { return i != 2 || _item.index != 0; }))
					drops[i].push_back(dropped->index);
				if (const auto dropped = DropTarget<Other>(context))
					others.push_back(dropped->index);
			}
			const Item* item = GetDragged<Item>(context);
			dragged = item != nullptr ? item->index : -1;
		}

		[[nodiscard]] std::size_t CountDrops() const { return drops[0].size() + drops[1].size() + drops[2].size() + drops[3].size() + others.size(); }

		// 받는 곳의 테두리가 있는 범위. 없으면 비어 있다
		[[nodiscard]] Rect Mark() const
		{
			Rect result;
			for (const DrawList* drawn : context.GetDrawData().lists)
			{
				for (const Vertex& vertex : drawn->GetVertices())
				{
					if (vertex.color != context.GetTheme().accent)
						continue;
					if (result.IsEmpty())
						result = { vertex.position.x, vertex.position.y, 0.001f, 0.001f };
					const float right = std::max(result.Right(), vertex.position.x);
					const float bottom = std::max(result.Bottom(), vertex.position.y);
					result.x = std::min(result.x, vertex.position.x);
					result.y = std::min(result.y, vertex.position.y);
					result.w = right - result.x;
					result.h = bottom - result.y;
				}
			}
			return result;
		}
	};

	bool Near(const Rect& _a, const Rect& _b)
	{
		const auto near = [](float _x, float _y) { return _x - _y < 0.01f && _y - _x < 0.01f; };
		return near(_a.x, _b.x) && near(_a.y, _b.y) && near(_a.w, _b.w) && near(_a.h, _b.h);
	}
}

TEST(DragDrop, GivesValueToTargetOnce)
{
	RowsDesk desk;
	desk.Drag({ 150, 110 }, { 150, 130 });
	CHECK(desk.dragged == 0 && desk.CountDrops() == 0);           // 떼기 전에는 주지 않는다
	desk.Release();
	CHECK(desk.drops[1] == std::vector<int>{ 0 } && desk.CountDrops() == 1);
	desk.Frame();
	CHECK(desk.CountDrops() == 1 && desk.dragged == -1);
	CHECK(desk.clicks[0] == 0 && desk.clicks[1] == 0);

	desk.Drag({ 150, 150 }, { 150, 110 });                        // 앞에서 부른 줄도 받는다
	desk.Release();
	CHECK(desk.drops[0] == std::vector<int>{ 2 } && desk.CountDrops() == 2);
}

TEST(DragDrop, SmallMoveIsStillClick)
{
	RowsDesk desk;
	desk.Drag({ 150, 119 }, { 151, 119 });
	CHECK(desk.dragged == -1);
	desk.Release();
	CHECK(desk.clicks[0] == 1 && desk.CountDrops() == 0);

	desk.Drag({ 150, 119 }, { 170, 119 });                        // 끌었다가 자기 위에서 떼면 클릭도 놓기도 아니다
	CHECK(desk.dragged == 0);
	desk.Release();
	CHECK(desk.clicks[0] == 1 && desk.CountDrops() == 0);
	desk.Click(150, 110);
	CHECK(desk.clicks[0] == 2);
}

TEST(DragDrop, MoveAndReleaseInOneFrame)
{
	RowsDesk desk;
	for (const float target : { 130.0f, 110.0f })                 // 끄는 줄보다 뒤에 있는 것과 앞에 있는 것
	{
		const float source = target == 130.0f ? 110.0f : 150.0f;
		desk.Press(150, source);
		desk.context.AddMousePosition({ 150, target });
		desk.context.AddMouseButton(MouseButton::Left, false);
		desk.Frame();
		desk.Frame();
	}
	CHECK(desk.drops[1] == std::vector<int>{ 0 } && desk.drops[0] == std::vector<int>{ 2 } && desk.CountDrops() == 2);
}

TEST(DragDrop, RejectedRowBlocksListBehind)
{
	RowsDesk desk;
	desk.Drag({ 150, 110 }, { 150, 150 });                        // 2번은 0번을 받지 않는다
	CHECK(desk.Mark().IsEmpty());
	desk.Release();
	CHECK(desk.CountDrops() == 0);
	desk.Drag({ 150, 110 }, { 150, 180 });                        // 줄이 없는 곳은 목록이 받는다
	CHECK(Near(desk.Mark(), { 100, 100, 200, 100 }));
	desk.Release();
	CHECK(desk.drops[3] == std::vector<int>{ 0 } && desk.CountDrops() == 1);
	desk.Drag({ 150, 110 }, { 500, 400 });                        // 받는 곳이 아니다
	desk.Release();
	CHECK(desk.CountDrops() == 1);
}

TEST(DragDrop, EscapeCancelsOnlyDrag)
{
	RowsDesk desk;
	desk.Drag({ 150, 110 }, { 150, 130 });
	desk.context.AddKey(Key::Escape);
	desk.Frame();
	CHECK(desk.dragged == -1 && desk.Mark().IsEmpty());
	CHECK(desk.context.GetInput().keyboard.empty());              // 다른 위젯은 이 Esc를 보지 못한다
	desk.context.AddMousePosition({ 150, 135 });
	desk.Frame();
	CHECK(desk.dragged == -1);                                    // 계속 누르고 있어도 다시 시작하지 않는다
	desk.Release();
	CHECK(desk.CountDrops() == 0 && desk.clicks[1] == 0);

	desk.context.AddKey(Key::Escape);
	desk.Frame();
	CHECK(desk.context.GetInput().keyboard.size() == 1);
	desk.Drag({ 150, 110 }, { 150, 130 });                        // 취소한 뒤에도 다시 끌 수 있다
	desk.Release();
	CHECK(desk.drops[1].size() == 1);
}

TEST(DragDrop, StopsWhenSourceDisappearsOrMouseIsLost)
{
	RowsDesk desk;
	desk.Drag({ 150, 150 }, { 150, 130 });
	desk.hidden = 2;
	desk.Frame();
	desk.Release();
	CHECK(desk.CountDrops() == 0);

	desk.hidden = -1;
	desk.Frame();
	desk.Drag({ 150, 110 }, { 150, 130 });
	desk.context.AddMouseCancel();
	desk.Frame();
	CHECK(desk.dragged == -1 && desk.CountDrops() == 0);
}

TEST(DragDrop, ShowsMarkAndLabel)
{
	RowsDesk desk;
	desk.context.AddFont(BuildTestFont(), TestFontSize);
	desk.Frame();
	const std::size_t before = desk.context.GetDrawData().lists.size();
	desk.Drag({ 150, 110 }, { 150, 130 });
	CHECK(Near(desk.Mark(), { 100, 120, 200, 20 }));
	REQUIRE(desk.context.GetDrawData().lists.size() > before);    // 마우스 옆의 글자는 맨 위의 층이다
	const auto hasText = [&](Color _color)
	{
		const auto& vertices = desk.context.GetDrawData().lists.back()->GetVertices();
		return std::ranges::find(vertices, _color, &Vertex::color) != vertices.end();
	};
	CHECK(hasText(desk.context.GetTheme().text));
	desk.context.AddMousePosition({ 799, 599 });                  // 받는 곳이 없으면 흐리다. 화면 밖으로 나가지도 않는다
	desk.Frame();
	REQUIRE(!desk.context.GetDrawData().lists.empty());
	CHECK(desk.Mark().IsEmpty() && hasText(desk.context.GetTheme().textDim) && !hasText(desk.context.GetTheme().text));
	for (const Vertex& vertex : desk.context.GetDrawData().lists.back()->GetVertices())
		CHECK(vertex.position.x <= 800.0f && vertex.position.y <= 600.0f);
	desk.Release();
	desk.Frame();
	CHECK(desk.context.GetDrawData().lists.size() == before);
}

TEST(DragDrop, TypesAreSeparate)
{
	Desk desk;
	int items = 0;
	int others = 0;
	desk.draw = [&]
	{
		desk.context.BeginLayout("Test", { 100, 100, 200, 100 }, { .direction = Direction::Column });
		(void)Button(desk.context, "A", Size::Grow());            // y 100~112
		DragSource(desk.context, Other{ 7 }, "");
		CHECK(GetDragged<Item>(desk.context) == nullptr);
		(void)Button(desk.context, "B", Size::Grow());            // y 112~124. 두 가지를 모두 받는다
		items += DropTarget<Item>(desk.context).has_value();
		if (const auto dropped = DropTarget<Other>(desk.context))
			others += dropped->index;
		(void)Button(desk.context, "C", Size::Grow());            // y 124~136
		items += DropTarget<Item>(desk.context).has_value();
		desk.context.EndLayout();
	};
	desk.Frame();
	desk.Drag({ 150, 105 }, { 150, 118 });
	desk.Release();
	CHECK(others == 7 && items == 0);
	desk.Drag({ 150, 105 }, { 150, 130 });
	desk.Release();
	CHECK(others == 7 && items == 0);
}

TEST(DragDrop, OtherTypeFallsThroughToListBehind)
{
	Desk desk;
	int rows = 0;
	int lists = 0;
	desk.draw = [&]
	{
		desk.context.BeginLayout("Test", { 100, 100, 200, 100 });
		const WidgetId list = desk.context.GetId("List");
		{
			const BoxScope box(desk.context, { .width = Size::Grow(), .height = Size::Grow(), .direction = Direction::Column }, list);
			lists += DropTarget<Item>(desk.context, list).has_value();
			(void)Button(desk.context, "A", Size::Grow());
			DragSource(desk.context, Item{ 1 }, "");
			(void)Button(desk.context, "B", Size::Grow());        // 이 줄은 Other만 받는다
			rows += DropTarget<Other>(desk.context).has_value();
		}
		desk.context.EndLayout();
	};
	desk.Frame();
	desk.Drag({ 150, 105 }, { 150, 118 });
	desk.Release();
	CHECK(rows == 0 && lists == 1);
}

TEST(DragDrop, FrontWindowTakesDrop)
{
	Desk desk;
	int dropsA = 0;
	int dropsB = 0;
	const auto drawWindow = [&](const char* _name, const Rect& _rect, int& _drops)
	{
		const WindowScope window(desk.context, _name, { .rect = _rect, .padding = Padding::All(12) });
		(void)Button(desk.context, "Source", Size::Grow());
		DragSource(desk.context, Item{ 1 }, "");
		const WidgetId id = desk.context.GetId("Slot");
		(void)desk.context.ButtonBehavior(id);
		_drops += DropTarget<Item>(desk.context).has_value();
		const BoxScope slot(desk.context, { .width = Size::Grow(), .height = Size::Grow() }, id);
	};
	desk.draw = [&]
	{
		drawWindow("A", { 100, 100, 200, 150 }, dropsA);
		drawWindow("B", { 200, 100, 200, 150 }, dropsB);
	};
	desk.Frame();
	desk.Drag({ 350, 131 }, { 250, 200 });                        // 두 창이 겹친 곳
	desk.Release();
	CHECK(dropsA == 0 && dropsB == 1);
	desk.Drag({ 350, 131 }, { 150, 200 });                        // 뒤에 있는 창에도 놓을 수 있다
	desk.Release();
	CHECK(dropsA == 1 && dropsB == 1);
	desk.Drag({ 150, 131 }, { 250, 200 });                        // A를 눌러 앞으로 왔다. 부른 순서가 아니라 보이는 순서다
	desk.Release();
	CHECK(dropsA == 2 && dropsB == 1);
}

TEST(DragDrop, TreeRowMovesWithoutSelecting)
{
	Desk desk;
	int clicks = 0;
	std::optional<Item> dropped;
	desk.draw = [&]
	{
		desk.context.BeginLayout("Test", { 100, 100, 200, 100 }, { .direction = Direction::Column });
		for (int i = 0; i < 2; ++i)                               // 한 줄의 높이는 6이다
		{
			const TreeScope node(desk.context, i == 0 ? "A" : "B", { .leaf = true });
			DragSource(desk.context, Item{ i }, "");
			if (const auto result = DropTarget<Item>(desk.context))
				dropped = result;
			clicks += node.IsClicked();
		}
		desk.context.EndLayout();
	};
	desk.Frame();
	desk.Drag({ 200, 103 }, { 200, 109 });
	desk.Release();
	REQUIRE(dropped);
	CHECK(dropped->index == 0 && clicks == 0);
	desk.Click(200, 103);
	CHECK(clicks == 1);
}

TEST(DragDrop, ScrollsNearEdges)
{
	Desk desk;
	WidgetId list = InvalidWidgetId;
	float delta = 0.0f;
	const auto frame = [&]
	{
		desk.context.BeginFrame(delta, desk.display);
		desk.context.BeginLayout("Test", { 100, 100, 200, 100 });
		list = desk.context.GetId("List");
		{
			const ScrollScope scroll(desk.context, "List");
			for (int i = 0; i < 20; ++i)
			{
				const WidgetId id = desk.context.GetId(static_cast<std::uint64_t>(i));
				(void)desk.context.ButtonBehavior(id);
				DragSource(desk.context, Item{ i }, "");
				const BoxScope row(desk.context, { .width = Size::Grow(), .height = Size::Fixed(20) }, id);
			}
		}
		desk.context.EndLayout();
		desk.context.EndFrame();
	};
	desk.draw = [] {};
	const auto move = [&](float _y) { desk.context.AddMousePosition({ 150, _y }); frame(); };
	move(150);
	frame();
	desk.context.AddMouseButton(MouseButton::Left, true);
	frame();
	delta = 0.1f;
	move(155);
	frame();
	CHECK(desk.context.IsDragging() && desk.context.GetScroll(list) == 0.0f);    // 가운데서는 움직이지 않는다
	move(188);                                                    // 끝의 24 안으로 12 들어왔다. 1초에 300이다
	CHECK(desk.context.GetScroll(list) == 30.0f);
	for (int i = 0; i < 30; ++i)
		frame();
	CHECK(desk.context.GetScroll(list) == 300.0f);                // 내용 400에서 보이는 100을 뺀 끝에서 멈춘다
	move(112);
	CHECK(desk.context.GetScroll(list) == 270.0f);
	desk.context.AddMouseButton(MouseButton::Left, false);
	frame();
	const float stopped = desk.context.GetScroll(list);
	frame();
	CHECK(desk.context.GetScroll(list) == stopped);
}
