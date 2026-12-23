#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "ReverieGUI/ReverieGUI.h"
#include "TestContext.h"
#include "TestFont.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::BuildTestFont;
using Reverie::Test::TestFontSize;

namespace
{
	// (100, 100)에 있는 폭 200, 높이 100인 영역에 높이 30짜리 상자를 넣는다. 스크롤바의 폭은 10이다.
	// 글꼴이 없으면 휠 한 칸은 60픽셀이다.
	struct List
	{
		Test::TestContext    context;
		int        count = 20;
		ScrollDesc desc = { .height = Size::Fixed(100) };
		WidgetId   area = InvalidWidgetId;
		WidgetId   first = InvalidWidgetId;    // 첫 상자
		WidgetId   last = InvalidWidgetId;

		explicit List(int _count = 20) : count(_count)
		{
			context.AddMousePosition({ 150, 150 });
			Frame();
			Frame();    // 넘치는 것을 안 다음 프레임부터 스크롤바가 있다
		}

		void Frame()
		{
			context.BeginFrame(0.0f, { 800, 600 });
			context.BeginLayout("Test", { 100, 100, 200, 400 }, { .direction = Direction::Column });
			area = context.GetId("List");
			{
				const ScrollScope scroll(context, "List", desc);
				for (int i = 0; i < count; ++i)
				{
					const WidgetId id = context.GetId(static_cast<std::uint64_t>(i));
					if (i == 0)
						first = id;
					last = id;
					const BoxScope box(context, { .width = Size::Grow(), .height = Size::Fixed(30), .style = { .background = White } }, id);
				}
			}
			context.EndLayout();
			context.EndFrame();
		}

		void Wheel(float _steps)
		{
			context.AddMouseWheel(_steps);
			Frame();
		}

		Rect  RectOf(WidgetId _id) const { return context.GetLayoutRect(_id).value_or(LayoutRect{ { -1, -1, -1, -1 }, {}, {} }).rect; }
		float Offset() const { return context.GetScroll(area); }
	};
}

TEST(Scroll, WheelMovesInTheSameFrameAndStopsAtEnds)
{
	List list;
	CHECK((list.RectOf(list.first) == Rect{ 100, 100, 190, 30 }));
	list.Wheel(-1);
	CHECK(list.Offset() == 60.0f && list.RectOf(list.first).y == 40.0f);
	list.Wheel(-0.25f);
	CHECK(list.Offset() == 75.0f);
	list.Wheel(-100);
	CHECK(list.Offset() == 500.0f && list.RectOf(list.last).Bottom() == 200.0f);
	list.Wheel(100);
	CHECK(list.Offset() == 0.0f);
	list.context.AddMousePosition({ 150, 201 });    // 영역 밖
	list.Wheel(-1);
	CHECK(list.Offset() == 0.0f);
}

TEST(Scroll, NoScrollbarWhenContentFits)
{
	List list(3);
	CHECK(list.RectOf(list.first).w == 200.0f);
	list.Wheel(-1);
	CHECK(list.Offset() == 0.0f);
	list.count = 4;
	list.Frame();
	list.Frame();
	CHECK(list.RectOf(list.first).w == 190.0f);
	list.Wheel(-1);
	CHECK(list.Offset() == 20.0f);
	list.count = 3;
	list.Frame();
	CHECK(list.RectOf(list.first).y == 100.0f);     // 내용이 줄면 그 프레임에 바로 돌아온다
	list.Frame();
	CHECK(list.RectOf(list.first).w == 200.0f);
}

TEST(Scroll, HeightFitsContentUpToMax)
{
	List list(2);
	list.desc.height = Size::Fit(0, 150);
	list.desc.padding = Padding::All(5);
	list.desc.gap = 4;
	list.Frame();
	CHECK((list.RectOf(list.area) == Rect{ 100, 100, 200, 74 }));
	list.count = 10;
	list.Frame();
	list.Frame();
	CHECK((list.RectOf(list.area) == Rect{ 100, 100, 190, 150 }));
	list.Wheel(-100);
	CHECK(list.RectOf(list.last).Bottom() == 245.0f);    // 아래 여백까지 보인다
}

TEST(Scroll, BorderIsNotCovered)
{
	List list;
	list.desc.style = { .background = Black, .border = White, .borderThickness = 2 };
	list.Frame();
	CHECK((list.RectOf(list.area) == Rect{ 102, 102, 186, 96 }));
}

TEST(Scroll, ScrollbarAvoidsRoundedCorners)
{
	List list;
	list.desc.style = { .background = Black, .rounding = 12 };
	list.Frame();
	float top = 1000.0f;
	float bottom = 0.0f;
	const auto measure = [&]
	{
		top = 1000.0f;
		bottom = 0.0f;
		for (const Vertex& vertex : list.context.GetDrawData().lists[0]->GetVertices())
		{
			if (vertex.color == list.context.GetTheme().control)
			{
				top = std::min(top, vertex.position.y);
				bottom = std::max(bottom, vertex.position.y);
			}
		}
	};
	measure();
	CHECK(top == 106.0f && bottom == 130.0f);
	list.Wheel(-100);
	measure();
	CHECK(top == 170.0f && bottom == 194.0f);
}

TEST(Scroll, HiddenRowsAreNotDrawnOrClickable)
{
	List list(10000);
	list.Wheel(-10);
	const DrawData& data = list.context.GetDrawData();
	CHECK(data.totalVertices < 200);
	const auto hidden = list.context.GetLayoutRect(list.first);
	REQUIRE(hidden.has_value());
	CHECK(hidden->visible.IsEmpty() && hidden->rect.y == -500.0f);

	// 반쯤 걸친 줄은 보이는 부분만 남는다
	list.context.SetScroll(list.area, 10);
	list.Frame();
	CHECK((list.context.GetLayoutRect(list.first)->visible == Rect{ 100, 100, 190, 20 }));
}

TEST(Scroll, HiddenBoxDrawingIsSkipped)
{
	Test::TestContext context;
	int drawn = 0;
	const auto frame = [&]
	{
		drawn = 0;
		context.BeginFrame(0.0f, { 800, 600 });
		context.BeginLayout("Test", { 0, 0, 200, 100 });
		{
			const ScrollScope scroll(context, "List");
			for (int i = 0; i < 1000; ++i)
			{
				const BoxScope box(context, { .width = Size::Grow(), .height = Size::Fixed(30) });
				context.SetBoxDrawing([&drawn](DrawList&, const Rect&) { ++drawn; });
			}
		}
		context.EndLayout();
		context.EndFrame();
	};
	frame();
	CHECK(drawn == 4);
	context.AddMousePosition({ 50, 50 });
	context.AddMouseWheel(-1);
	frame();
	CHECK(drawn == 4);
}

TEST(Scroll, ButtonsWorkWhereTheyAreShown)
{
	Test::TestContext context;
	int clicked = -1;
	const auto frame = [&]
	{
		context.BeginFrame(0.0f, { 800, 600 });
		context.BeginLayout("Test", { 0, 0, 200, 100 });
		{
			const ScrollScope scroll(context, "List");
			for (int i = 0; i < 20; ++i)
			{
				if (Button(context, "Row##" + std::to_string(i), Size::Grow()))    // 글꼴이 없어서 높이는 12
					clicked = i;
			}
		}
		context.EndLayout();
		context.EndFrame();
	};
	frame();
	context.AddMousePosition({ 50, 30 });
	context.AddMouseWheel(-1);
	frame();
	context.AddMouseButton(MouseButton::Left, true);
	context.AddMouseButton(MouseButton::Left, false);
	for (int i = 0; i < 5; ++i)
		frame();
	CHECK(clicked == 7);    // (30 + 60) / 12
}

TEST(Scroll, PressIsNotStarvedByMovingContent)
{
	// 매 프레임 늘어나는 로그 옆의 버튼도 눌려야 한다
	Test::TestContext context;
	int rows = 1;
	int clicks = 0;
	const auto frame = [&]
	{
		rows += 3;
		context.BeginFrame(0.0f, { 800, 600 });
		context.BeginLayout("Test", { 0, 0, 300, 100 });
		clicks += Button(context, "Button", Size::Fixed(100));
		{
			const ScrollScope scroll(context, "Log", { .stickToEnd = true });
			for (int i = 0; i < rows; ++i)
				const BoxScope box(context, { .height = Size::Fixed(30) });
		}
		context.EndLayout();
		context.EndFrame();
	};
	for (int i = 0; i < 5; ++i)
		frame();
	for (int i = 0; i < 2; ++i)
	{
		context.AddMousePosition({ 50, 5 });
		context.AddMouseButton(MouseButton::Left, true);
		context.AddMouseButton(MouseButton::Left, false);
	}
	for (int i = 0; i < 10; ++i)
		frame();
	CHECK(clicks == 2);
}

TEST(Scroll, InnerAreaTakesWheelFirst)
{
	Test::TestContext context;
	WidgetId outer = InvalidWidgetId;
	WidgetId inner = InvalidWidgetId;
	int innerRows = 10;
	const auto frame = [&]
	{
		context.BeginFrame(0.0f, { 800, 600 });
		context.BeginLayout("Test", { 0, 0, 200, 200 });
		{
			outer = context.GetId("Outer");
			const ScrollScope a(context, "Outer");
			{
				inner = context.GetId("Inner");
				const ScrollScope b(context, "Inner", { .height = Size::Fixed(100) });
				for (int i = 0; i < innerRows; ++i)
					const BoxScope box(context, { .height = Size::Fixed(30) });
			}
			const BoxScope rest(context, { .height = Size::Fixed(400) });
		}
		context.EndLayout();
		context.EndFrame();
	};
	frame();
	context.AddMousePosition({ 50, 50 });
	context.AddMouseWheel(-1);
	frame();
	CHECK(context.GetScroll(inner) == 60.0f && context.GetScroll(outer) == 0.0f);
	context.AddMousePosition({ 50, 150 });
	context.AddMouseWheel(-0.5f);
	frame();
	CHECK(context.GetScroll(inner) == 60.0f && context.GetScroll(outer) == 30.0f);
	innerRows = 1;                          // 넘치지 않으면 바깥이 받는다
	frame();
	context.AddMousePosition({ 50, 50 });
	context.AddMouseWheel(-0.5f);
	frame();
	CHECK(context.GetScroll(inner) == 0.0f && context.GetScroll(outer) == 60.0f);
}

TEST(Scroll, DraggingHandle)
{
	// 내용 600, 보이는 높이 100. 손잡이는 최소 24라서 움직이는 거리는 76이다.
	List list;
	const auto move = [&](float _y) { list.context.AddMousePosition({ 295, _y }); list.Frame(); };
	move(110);
	list.Frame();
	list.context.AddMouseButton(MouseButton::Left, true);
	list.Frame();
	CHECK(list.Offset() == 0.0f);           // 손잡이를 잡기만 해서는 움직이지 않는다
	move(148);
	CHECK(std::abs(list.Offset() - 250.0f) < 0.01f);
	move(500);
	CHECK(list.Offset() == 500.0f);
	move(129);
	CHECK(std::abs(list.Offset() - 125.0f) < 0.01f);
	list.context.AddMouseButton(MouseButton::Left, false);
	list.Frame();

	move(188);                              // 빈 곳을 누르면 손잡이의 가운데가 온다
	list.Frame();
	list.context.AddMouseButton(MouseButton::Left, true);
	list.Frame();
	CHECK(list.Offset() == 500.0f);
}

TEST(Scroll, StickToEndFollowsNewRowsUntilUserScrollsUp)
{
	List list(2);
	list.desc.stickToEnd = true;
	for (list.count = 2; list.count < 15; ++list.count)
	{
		list.Frame();
		if (list.count > 3)
			CHECK(list.RectOf(list.last).Bottom() == 200.0f);    // 늘어난 바로 그 프레임에도 끝이 보인다
	}
	list.Wheel(-1);                         // 끝에서 더 내려도 계속 따라간다
	list.count += 5;
	list.Frame();
	CHECK(list.RectOf(list.last).Bottom() == 200.0f);

	list.Wheel(1);
	const float offset = list.Offset();
	list.count += 5;
	list.Frame();
	list.Frame();
	CHECK(list.Offset() == offset);
	list.Wheel(-100);
	list.count += 5;
	list.Frame();
	CHECK(list.RectOf(list.last).Bottom() == 200.0f);
}

TEST(Scroll, SetScrollIsClampedAndRemembered)
{
	List list;
	list.context.SetScroll(list.area, 1.0e9f);
	list.Frame();
	CHECK(list.Offset() == 500.0f);
	list.context.SetScroll(list.area, -50);
	list.Frame();
	CHECK(list.Offset() == 0.0f);

	list.context.SetScroll(list.area, 90);
	list.Frame();
	for (int i = 0; i < 3; ++i)             // 다른 탭을 보고 있어서 부르지 않았다
	{
		list.context.BeginFrame(0.0f, { 800, 600 });
		list.context.EndFrame();
	}
	list.Frame();
	CHECK(list.Offset() == 90.0f && list.RectOf(list.first).y == 10.0f);
}

TEST(Scroll, TabRevealsFocusedField)
{
	Test::TestContext context;
	context.AddFont(BuildTestFont(), TestFontSize);
	std::vector<std::string> texts(10);
	std::vector<WidgetId> ids(10);
	const auto frame = [&]
	{
		context.BeginFrame(0.0f, { 800, 600 });
		context.BeginLayout("Test", { 0, 0, 200, 100 });
		{
			const ScrollScope scroll(context, "List");
			for (std::size_t i = 0; i < texts.size(); ++i)    // 높이는 28씩
			{
				ids[i] = context.GetId("##" + std::to_string(i));
				InputText(context, "##" + std::to_string(i), texts[i]);
			}
		}
		context.EndLayout();
		context.EndFrame();
	};
	const auto isShown = [&](std::size_t _index)
	{
		const LayoutRect rect = context.GetLayoutRect(ids[_index]).value_or(LayoutRect{});
		return rect.rect.h == 28.0f && rect.rect == rect.visible;
	};
	frame();
	context.SetFocus(ids[0]);
	frame();
	for (std::size_t i = 1; i < 12; ++i)    // 끝에서 처음으로 돌아온다
	{
		context.AddKey(Key::Tab);
		frame();
		frame();
		CHECK(context.GetFocusId() == ids[i % 10]);
		CHECK(isShown(i % 10));
	}
	context.SetFocus(ids[8]);               // 앱이 옮겨도 보인다
	frame();
	frame();
	CHECK(isShown(8));

	context.AddMousePosition({ 50, 50 });    // 사용자가 다시 스크롤하면 붙잡지 않는다
	context.AddMouseWheel(100);
	frame();
	frame();
	CHECK(isShown(0) && context.GetFocusId() == ids[8]);
}

TEST(Scroll, TextStaysOnWholePixels)
{
	List list;
	list.context.SetScroll(list.area, 10.4f);
	list.Frame();
	CHECK(list.RectOf(list.first).y == 90.0f);
	CHECK(std::abs(list.Offset() - 10.4f) < 0.001f);    // 정밀 휠의 작은 움직임은 잃지 않는다
}
