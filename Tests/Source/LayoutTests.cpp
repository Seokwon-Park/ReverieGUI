#include <cmath>
#include <initializer_list>
#include <limits>

#include "ReverieGUI/ReverieGUI.h"
#include "TestContext.h"
#include "TestFont.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::BuildTestFont;
using Reverie::Test::TestFontSize;

namespace
{
	constexpr Vec2 Screen = { 800, 600 };

	BoxDesc FixedBox(float _width, float _height) { return { .width = Size::Fixed(_width), .height = Size::Fixed(_height) }; }
	BoxDesc GrowBox(float _weight = 1, float _min = 0, float _max = Size::Unlimited) { return { .width = Size::Grow(_weight, _min, _max), .height = Size::Fixed(20) }; }

	void Leaf(Context& _context, WidgetId _id, const BoxDesc& _desc)
	{
		const BoxScope box(_context, _desc, _id);
	}

	template<typename Func>
	const DrawData& LayoutFrame(Context& _context, const Rect& _rect, const BoxDesc& _root, Func _content)
	{
		_context.BeginFrame(0.0f, Screen);
		_context.BeginLayout("Test", _rect, _root);
		_content();
		_context.EndLayout();
		_context.EndFrame();
		return _context.GetDrawData();
	}

	// 없는 ID면 어떤 기대값과도 다른 사각형을 돌려준다
	Rect RectOf(const Context& _context, WidgetId _id)
	{
		const auto found = _context.GetLayoutRect(_id);
		return found ? found->rect : Rect{ -1, -1, -1, -1 };
	}

	// 한 줄에 상자들을 놓는다. ID는 1부터 차례대로다.
	void LayoutRow(Context& _context, float _width, float _gap, std::initializer_list<BoxDesc> _boxes)
	{
		LayoutFrame(_context, { 0, 0, _width, 40 }, { .gap = _gap }, [&]
		{
			WidgetId id = 1;
			for (const BoxDesc& box : _boxes)
				Leaf(_context, id++, box);
		});
	}
}

// ---------------------------------------------------------------- 크기

TEST(Layout, GrowSharesRemainingSpace)
{
	Test::TestContext context;
	LayoutFrame(context, { 10, 20, 460, 40 }, { .padding = Padding::All(6), .gap = 4 }, [&]
	{
		Leaf(context, 1, FixedBox(100, 20));
		for (WidgetId id = 2; id <= 4; ++id)
			Leaf(context, id, GrowBox());
	});
	// (460 - 여백 12 - 라벨 100 - 간격 12) / 3 = 112
	CHECK((RectOf(context, 1) == Rect{ 16, 26, 100, 20 }));
	CHECK((RectOf(context, 2) == Rect{ 120, 26, 112, 20 }));
	CHECK((RectOf(context, 3) == Rect{ 236, 26, 112, 20 }));
	CHECK((RectOf(context, 4) == Rect{ 352, 26, 112, 20 }));
}

TEST(Layout, GrowUsesWeights)
{
	Test::TestContext context;
	LayoutRow(context, 400, 0, { GrowBox(2), GrowBox(1), GrowBox(1) });
	CHECK(RectOf(context, 1).w == 200.0f);
	CHECK(RectOf(context, 2).w == 100.0f);
	CHECK(RectOf(context, 3).w == 100.0f);
}

TEST(Layout, GrowStopsAtMinAndOverflows)
{
	Test::TestContext context;
	LayoutRow(context, 100, 0, { GrowBox(1, 48), GrowBox(1, 48), GrowBox(1, 48) });
	CHECK(RectOf(context, 1).w == 48.0f);
	CHECK((RectOf(context, 3) == Rect{ 96, 0, 48, 20 }));
}

TEST(Layout, GrowMaxGivesRestToSiblings)
{
	Test::TestContext context;
	LayoutRow(context, 300, 0, { GrowBox(1, 0, 50), GrowBox(), GrowBox() });
	CHECK(RectOf(context, 1).w == 50.0f);
	CHECK(RectOf(context, 2).w == 125.0f);
	CHECK(RectOf(context, 3).w == 125.0f);
}

TEST(Layout, GrowWithMinAndMaxTogetherFillsExactly)
{
	// 처음 몫은 100씩이다. 첫째를 최대 90에 먼저 고정해 버리면 전체가 340이 되어 넘친다.
	Test::TestContext context;
	LayoutRow(context, 300, 0, { GrowBox(1, 0, 90), GrowBox(1, 250), GrowBox() });
	CHECK(RectOf(context, 1).w == 25.0f);
	CHECK(RectOf(context, 2).w == 250.0f);
	CHECK(RectOf(context, 3).w == 25.0f);
}

TEST(Layout, FitAddsChildrenGapAndPadding)
{
	Test::TestContext context;
	LayoutFrame(context, { 0, 0, 200, 400 }, { .direction = Direction::Column }, [&]
	{
		const BoxScope column(context, { .width = Size::Grow(), .direction = Direction::Column, .padding = Padding{ 1, 2, 3, 4 }, .gap = 5 }, 1);
		Leaf(context, 2, FixedBox(10, 20));
		Leaf(context, 3, FixedBox(30, 30));
		Leaf(context, 4, { .width = Size::Grow(), .height = Size::Fixed(1) });
	});
	CHECK((RectOf(context, 1) == Rect{ 0, 0, 200, 67 }));     // 2 + 20 + 5 + 30 + 5 + 1 + 4
	CHECK((RectOf(context, 3) == Rect{ 1, 27, 30, 30 }));
	CHECK((RectOf(context, 4) == Rect{ 1, 62, 196, 1 }));     // 방향과 수직이면 안쪽을 꽉 채운다
}

TEST(Layout, FitParentTakesWidestGrowChild)
{
	// 메뉴처럼 가장 긴 항목에 맞춰 모두 같은 폭이 된다
	Test::TestContext context;
	context.AddFont(BuildTestFont(), TestFontSize);
	WidgetId ids[2] = {};
	LayoutFrame(context, { 0, 0, 500, 500 }, {}, [&]
	{
		const BoxScope menu(context, { .direction = Direction::Column }, 1);
		ids[0] = context.GetId("A");
		ids[1] = context.GetId("AAAAA");
		(void)Button(context, "A", Size::Grow());
		(void)Button(context, "AAAAA", Size::Grow());
	});
	CHECK(RectOf(context, 1).w == 66.0f);    // 글자 50 + 여백 16
	CHECK(RectOf(context, ids[0]).w == 66.0f);
	CHECK(RectOf(context, ids[1]).w == 66.0f);
}

TEST(Layout, GrowKeepsContentUnlessClipped)
{
	for (const bool clip : { false, true })
	{
		Test::TestContext context;
		LayoutFrame(context, { 0, 0, 100, 40 }, {}, [&]
		{
			for (WidgetId id = 1; id <= 2; ++id)
			{
				const BoxScope box(context, { .width = Size::Grow(), .style = { .clip = clip } }, id);
				Leaf(context, id + 10, FixedBox(id == 1 ? 80.0f : 10.0f, 10));
			}
		});
		CHECK(RectOf(context, 1).w == (clip ? 50.0f : 80.0f));
		CHECK(RectOf(context, 2).w == (clip ? 50.0f : 20.0f));
	}
}

// ---------------------------------------------------------------- 위치

TEST(Layout, SpacerPushesToTheEnd)
{
	for (const Direction direction : { Direction::Row, Direction::Column })
	{
		Test::TestContext context;
		LayoutFrame(context, { 0, 0, 300, 200 }, { .direction = direction, .padding = Padding::All(4) }, [&]
		{
			Leaf(context, 1, FixedBox(50, 20));
			Spacer(context);
			Leaf(context, 2, FixedBox(60, 30));
		});
		CHECK((RectOf(context, 1) == Rect{ 4, 4, 50, 20 }));
		CHECK((RectOf(context, 2) == (direction == Direction::Row ? Rect{ 236, 4, 60, 30 } : Rect{ 4, 166, 60, 30 })));
	}
}

TEST(Layout, AlignsBothAxes)
{
	for (const Direction direction : { Direction::Row, Direction::Column })
	{
		Test::TestContext context;
		LayoutFrame(context, { 0, 0, 200, 100 }, { .direction = direction, .alignX = Align::Center, .alignY = Align::End }, [&]
		{
			Leaf(context, 1, FixedBox(50, 20));
		});
		CHECK((RectOf(context, 1) == Rect{ 75, 80, 50, 20 }));
	}

	// 자리가 모자라면 가운데 정렬이어도 앞에서부터 놓는다
	Test::TestContext context;
	LayoutFrame(context, { 0, 0, 100, 100 }, { .alignX = Align::Center }, [&] { Leaf(context, 1, FixedBox(150, 20)); });
	CHECK(RectOf(context, 1).x == 0.0f);
}

TEST(Layout, EdgesAreWholePixelsWithoutSeams)
{
	Test::TestContext context;
	LayoutRow(context, 100, 0, { GrowBox(), GrowBox(), GrowBox(), GrowBox(), GrowBox(), GrowBox(), GrowBox() });
	float edge = 0.0f;
	for (WidgetId id = 1; id <= 7; ++id)
	{
		const Rect rect = RectOf(context, id);
		CHECK(rect.x == edge);
		CHECK(rect.w == 14.0f || rect.w == 15.0f);
		edge = rect.Right();
	}
	CHECK(edge == 100.0f);
}

TEST(Layout, StrangeSizesDoNotHang)
{
	Test::TestContext context;
	LayoutRow(context, -50, 4, { GrowBox(), GrowBox(1, 10) });
	CHECK(RectOf(context, 1).w == 0.0f);
	CHECK(RectOf(context, 2).w == 10.0f);
	LayoutRow(context, std::numeric_limits<float>::infinity(), 0, { GrowBox(), GrowBox(1, 10) });
	LayoutRow(context, 100, 0, {});
#if !defined(_DEBUG)   // Debug에서는 assert가 먼저 잡는다
	LayoutRow(context, std::numeric_limits<float>::quiet_NaN(), 0, { GrowBox(), GrowBox(1, 10) });
#endif
}

// ---------------------------------------------------------------- 글자

TEST(LayoutText, WrapsAtSpacesAndPushesNextBox)
{
	Test::TestContext context;
	context.AddFont(BuildTestFont(), TestFontSize);
	const auto heightOf = [&](std::string_view _text, float _width)
	{
		LayoutFrame(context, { 0, 0, _width, 500 }, { .direction = Direction::Column }, [&]
		{
			TextWrapped(context, _text);
			Leaf(context, 1, FixedBox(10, 10));
		});
		return RectOf(context, 1).y;    // 바로 아래 상자의 위치 = 글자의 높이
	};
	// A는 10, 공백은 5. 한 줄은 16이고 줄마다 18씩 는다.
	CHECK(heightOf("AA AA AA", 70) == 16.0f);
	CHECK(heightOf("AA AA AA", 69) == 34.0f);
	CHECK(heightOf("AA AA AA", 45) == 34.0f);    // 줄 끝의 공백은 폭에 넣지 않는다
	CHECK(heightOf("AA AA AA", 30) == 52.0f);
	CHECK(heightOf("AAAAA", 25) == 52.0f);       // 공백이 없으면 글자 사이에서 끊는다
	CHECK(heightOf("A AAAAA", 25) == 70.0f);     // A / AA / AA / A
	CHECK(heightOf("A\nA", 500) == 34.0f);
	CHECK(heightOf("AA", 1) == 34.0f);           // 한 글자도 안 들어가면 한 줄에 하나씩
	CHECK(heightOf("", 100) == 16.0f);
}

TEST(LayoutText, WrappedLinesStayInsideWidth)
{
	Test::TestContext context;
	context.AddFont(BuildTestFont(), TestFontSize);
	const DrawData& data = LayoutFrame(context, { 100, 0, 47, 500 }, { .direction = Direction::Column }, [&]
	{
		TextWrapped(context, "AB ABABAB A B \xEA\xB0\x80\xEA\xB0\x80\xEA\xB0\x80 ABA");
	});
	REQUIRE(data.totalVertices == 16 * 4);    // 글자를 잃지 않는다
	int outside = 0;
	for (const Vertex& vertex : data.lists[0]->GetVertices())
		outside += vertex.position.x < 100.0f || vertex.position.x > 147.0f;
	CHECK(outside == 0);
}

// ---------------------------------------------------------------- 그리기와 클립

TEST(LayoutDraw, ParentIsBehindChildren)
{
	Test::TestContext context;
	constexpr Color Back = Color::FromBytes(1, 2, 3);
	constexpr Color Front = Color::FromBytes(4, 5, 6);
	const DrawData& data = LayoutFrame(context, { 0, 0, 100, 100 }, { .style = { .background = Back } }, [&]
	{
		Leaf(context, 1, { .width = Size::Fixed(10), .height = Size::Fixed(10), .style = { .background = Front } });
	});
	REQUIRE(data.totalVertices == 8);
	CHECK(data.lists[0]->GetVertices()[0].color == Back);
	CHECK(data.lists[0]->GetVertices()[4].color == Front);
}

TEST(LayoutDraw, ClipOnlyWhenChildrenOverflow)
{
	Test::TestContext context;
	const auto draw = [&](float _childWidth) -> const DrawData&
	{
		return LayoutFrame(context, { 0, 0, 800, 600 }, {}, [&]
		{
			const BoxScope clip(context, { .width = Size::Fixed(100), .height = Size::Fixed(50), .style = { .background = White, .clip = true } }, 1);
			const BoxScope middle(context, FixedBox(50, 20));    // 손자가 넘치는 것도 알아채야 한다
			Leaf(context, 2, { .width = Size::Fixed(_childWidth), .height = Size::Fixed(20), .style = { .background = Black } });
		});
	};
	CHECK(draw(100).lists[0]->GetCommands().size() == 1);

	const auto commands = draw(300).lists[0]->GetCommands();
	REQUIRE(commands.size() == 2);
	CHECK((commands[1].clipRect == Rect{ 0, 0, 100, 50 }));
	const auto child = context.GetLayoutRect(2);
	REQUIRE(child.has_value());
	CHECK((child->rect == Rect{ 0, 0, 300, 20 }));
	CHECK((child->visible == Rect{ 0, 0, 100, 20 }));
}

// ---------------------------------------------------------------- 입력

namespace
{
	int ClickAndCount(Context& _context, Vec2 _position, auto _frame)
	{
		_context.AddMousePosition(_position);
		_context.AddMouseButton(MouseButton::Left, true);
		_context.AddMouseButton(MouseButton::Left, false);
		int clicks = 0;
		for (int i = 0; i < 5; ++i)
			clicks += _frame();
		return clicks;
	}
}

TEST(LayoutInput, ButtonIsClickedWhereItIsDrawn)
{
	Test::TestContext context;
	context.AddFont(BuildTestFont(), TestFontSize);
	const auto frame = [&]
	{
		bool clicked = false;
		LayoutFrame(context, { 100, 100, 200, 100 }, { .direction = Direction::Column }, [&]
		{
			Text(context, "A");                 // 높이 16
			clicked = Button(context, "AB");    // (100, 116) 34 x 28
		});
		return static_cast<int>(clicked);
	};
	frame();
	CHECK(ClickAndCount(context, { 133, 143 }, frame) == 1);
	CHECK(ClickAndCount(context, { 134, 143 }, frame) == 0);
	CHECK(ClickAndCount(context, { 133, 144 }, frame) == 0);
	CHECK(ClickAndCount(context, { 110, 110 }, frame) == 0);
}

TEST(LayoutInput, ClippedPartIsNotClickable)
{
	Test::TestContext context;
	const auto frame = [&]
	{
		bool clicked = false;
		LayoutFrame(context, { 0, 0, 400, 100 }, {}, [&]
		{
			const BoxScope clip(context, { .width = Size::Fixed(50), .height = Size::Fixed(50), .style = { .clip = true } });
			clicked = Button(context, "Wide", Size::Fixed(200));
		});
		return static_cast<int>(clicked);
	};
	frame();
	CHECK(ClickAndCount(context, { 60, 5 }, frame) == 0);
	CHECK(ClickAndCount(context, { 40, 5 }, frame) == 1);
}

TEST(LayoutInput, ChangingLabelKeepsHold)
{
	// 누르는 동안 글자와 폭이 바뀌어도 ###ID가 같으면 같은 버튼이다
	Test::TestContext context;
	context.AddFont(BuildTestFont(), TestFontSize);
	int count = 0;
	const auto frame = [&]
	{
		bool clicked = false;
		LayoutFrame(context, { 0, 0, 400, 100 }, {}, [&]
		{
			clicked = Button(context, ++count % 2 == 0 ? "A###Toggle" : "AAAA###Toggle");
		});
		return static_cast<int>(clicked);
	};
	frame();
	CHECK(ClickAndCount(context, { 10, 10 }, frame) == 1);
}

TEST(LayoutInput, SameLabelInTwoLayouts)
{
	Test::TestContext context;
	int left = 0;
	int right = 0;
	const auto frame = [&]
	{
		context.BeginFrame(0.0f, Screen);
		context.BeginLayout("Left", { 0, 0, 100, 100 });
		left += Button(context, "Save", Size::Fixed(50));
		context.EndLayout();
		context.BeginLayout("Right", { 200, 0, 100, 100 });
		right += Button(context, "Save", Size::Fixed(50));
		context.EndLayout();
		context.EndFrame();
		return 0;
	};
	frame();
	ClickAndCount(context, { 210, 5 }, frame);
	CHECK(left == 0);
	CHECK(right == 1);
}

TEST(LayoutInput, RectIsForgottenWhenWidgetIsGone)
{
	Test::TestContext context;
	LayoutRow(context, 100, 0, { GrowBox() });
	CHECK(context.GetLayoutRect(1).has_value());
	LayoutRow(context, 100, 0, {});
	CHECK(!context.GetLayoutRect(1).has_value());
}
