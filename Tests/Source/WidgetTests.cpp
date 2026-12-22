#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>

#include "ReverieGUI/ReverieGUI.h"
#include "TestFont.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::BuildTestFont;
using Reverie::Test::TestFontSize;

namespace
{
	// 위젯을 (100, 100)에서 시작하는 폭 212의 세로 상자에 놓는다.
	// Slider의 손잡이 자리는 12라서 글꼴이 없으면 손잡이 가운데가 106 ~ 306을 움직인다.
	template<typename Func>
	void Frame(Context& _context, Func _widgets)
	{
		_context.BeginFrame(0.0f, { 800, 600 });
		_context.BeginLayout("Test", { 100, 100, 212, 400 }, { .direction = Direction::Column });
		_widgets();
		_context.EndLayout();
		_context.EndFrame();
	}

	// 첫 위치에서 누르고 나머지 위치를 차례로 지난다. 한 위치가 한 프레임이다. 떼지는 않는다.
	void Drag(Context& _context, std::initializer_list<float> _xs, auto _frame)
	{
		bool first = true;
		for (const float x : _xs)
		{
			_context.AddMousePosition({ x, 105 });
			_frame();
			if (first)
			{
				_frame();    // hot이 되는 프레임
				_context.AddMouseButton(MouseButton::Left, true);
				_frame();
				first = false;
			}
		}
	}

	void Release(Context& _context, auto _frame)
	{
		_context.AddMouseButton(MouseButton::Left, false);
		_frame();
		_frame();
	}

	bool Near(float _a, float _b, float _tolerance = 0.0001f) { return std::abs(_a - _b) <= _tolerance; }

	// "Test" 레이아웃 안에 놓인 위젯의 위치. ID는 Frame 안에서 구해 둔다.
	Rect RectOf(const Context& _context, WidgetId _id)
	{
		const auto found = _context.GetLayoutRect(_id);
		return found ? found->rect : Rect{ -1, -1, -1, -1 };
	}
}

// ---------------------------------------------------------------- 입력

TEST(MouseDelta, AddsUpWithinFrameAndIgnoresEntering)
{
	Context context;
	const auto frame = [&] { Frame(context, [] {}); return context.GetInput().mouseDelta; };

	context.AddMousePosition({ 50, 60 });
	CHECK((frame() == Vec2{ 0, 0 }));       // 창에 들어온 것은 움직인 것이 아니다
	context.AddMousePosition({ 53, 58 });
	context.AddMousePosition({ 60, 50 });
	CHECK((frame() == Vec2{ 10, -10 }));
	CHECK((frame() == Vec2{ 0, 0 }));
	context.AddMouseLeave();
	frame();
	context.AddMousePosition({ 200, 200 });
	CHECK((frame() == Vec2{ 0, 0 }));
}

// ---------------------------------------------------------------- Checkbox

TEST(Checkbox, TogglesOnceFromBoxOrLabel)
{
	Context context;
	context.AddFont(BuildTestFont(), TestFontSize);
	bool value = false;
	int changes = 0;
	const auto frame = [&] { Frame(context, [&] { changes += Checkbox(context, "AAA", value); }); };

	// 네모 12 + 간격 8 + 글자 30 = 50
	Drag(context, { 105 }, frame);
	CHECK(!value);                          // 누르기만 해서는 바뀌지 않는다
	Release(context, frame);
	CHECK(value && changes == 1);

	Drag(context, { 149 }, frame);          // 라벨의 끝
	Release(context, frame);
	CHECK(!value && changes == 2);

	Drag(context, { 151 }, frame);          // 라벨 밖
	Release(context, frame);
	CHECK(!value && changes == 2);

	Drag(context, { 105, 300 }, frame);     // 밖에서 뗐다
	Release(context, frame);
	CHECK(!value && changes == 2);
}

// ---------------------------------------------------------------- Slider

TEST(Slider, FollowsMouseAndStopsAtEnds)
{
	Context context;
	float value = 0.0f;
	int changes = 0;
	const auto frame = [&] { Frame(context, [&] { changes += Slider(context, "##S", value, { .min = -100, .max = 100 }); }); };

	Drag(context, { 256 }, frame);
	CHECK(value == 50.0f);                  // 누른 곳으로 바로 온다
	CHECK(changes == 1);
	Drag(context, { 256, 226 }, frame);
	CHECK(value == 20.0f);
	Drag(context, { 226, 700 }, frame);     // 누른 채 밖으로 나가도 계속 따라온다
	CHECK(value == 100.0f);
	Drag(context, { 700, 0 }, frame);
	CHECK(value == -100.0f);
	Release(context, frame);
	context.AddMousePosition({ 206, 105 });
	frame();
	CHECK(value == -100.0f);                // 뗀 뒤에는 움직이지 않는다
}

TEST(Slider, GrabbingHandleDoesNotJump)
{
	Context context;
	float value = 0.333f;                   // 손잡이 가운데는 106 + 66.6 = 172.6
	int changes = 0;
	const auto frame = [&] { Frame(context, [&] { changes += Slider(context, "##S", value); }); };

	Drag(context, { 177 }, frame);          // 손잡이의 오른쪽 부분
	frame();
	CHECK(value == 0.333f);                 // 잡기만 해서는 반올림도 하지 않는다
	CHECK(changes == 0);
	context.AddMousePosition({ 197, 105 });
	frame();
	CHECK(Near(value, 0.43f));              // 20픽셀 = 0.1만큼만 바뀐다
}

TEST(Slider, MoveAndReleaseInOneFrame)
{
	Context context;
	float value = 0.0f;
	const auto frame = [&] { Frame(context, [&] { Slider(context, "##S", value); }); };

	Drag(context, { 106 }, frame);
	context.AddMousePosition({ 256, 105 });
	context.AddMouseButton(MouseButton::Left, false);
	frame();
	CHECK(Near(value, 0.75f));
}

TEST(Slider, RoundsToShownDigits)
{
	Context context;
	float value = 0.0f;
	const auto frame = [&] { Frame(context, [&] { Slider(context, "##S", value, { .max = 10, .decimals = 0 }); }); };
	Drag(context, { 106, 153 }, frame);     // 47 / 200 * 10 = 2.35
	CHECK(value == 2.0f);
	Drag(context, { 153, 157 }, frame);     // 2.55
	CHECK(value == 3.0f);
}

TEST(Slider, HandleIsDrawnUnderMouse)
{
	// 그리는 위치와 입력을 계산하는 위치가 같은 식을 쓰는지 본다
	Context context;
	float value = 0.0f;
	const auto frame = [&] { Frame(context, [&] { Slider(context, "##S", value, { .decimals = 4 }); }); };
	for (const float x : { 106.0f, 131.0f, 206.0f, 299.0f, 306.0f })
	{
		Drag(context, { x }, frame);
		float left = 1000.0f;
		float right = 0.0f;
		for (const Vertex& vertex : context.GetDrawData().lists[0]->GetVertices())
		{
			if (vertex.color == context.GetTheme().text)    // 잡은 손잡이만 이 색이다
			{
				left = std::min(left, vertex.position.x);
				right = std::max(right, vertex.position.x);
			}
		}
		CHECK(Near((left + right) * 0.5f, x, 1.0f));
		Release(context, frame);
	}
}

TEST(Slider, StrangeValues)
{
	Context context;
	float value = 5.0f;
	const auto same = [&] { Frame(context, [&] { Slider(context, "##S", value, { .min = 5, .max = 5 }); }); };
	Drag(context, { 206, 250 }, same);
	CHECK(value == 5.0f);
	Release(context, same);

	value = 7.0f;
	const auto frame = [&] { Frame(context, [&] { Slider(context, "##S", value); }); };
	frame();
	CHECK(value == 7.0f);                   // 범위 밖이어도 건드리기 전에는 그대로 둔다
	value = std::numeric_limits<float>::quiet_NaN();
	Drag(context, { 206 }, frame);
	CHECK(Near(value, 0.5f));
}

// ---------------------------------------------------------------- DragFloat

TEST(DragFloat, MovesBySpeedAndOnlyWhenDragged)
{
	Context context;
	float value = 1.234f;
	int changes = 0;
	const auto frame = [&] { Frame(context, [&] { changes += DragFloat(context, "##D", value, { .speed = 0.5f }); }); };

	Drag(context, { 150 }, frame);
	frame();
	CHECK(value == 1.234f && changes == 0);
	context.AddMousePosition({ 160, 105 });
	frame();
	CHECK(Near(value, 6.23f) && changes == 1);
	context.AddMousePosition({ 700, 105 });    // 칸 밖
	frame();
	CHECK(Near(value, 276.23f));
	context.AddMousePosition({ 150, 105 });    // 움직임과 뗌이 한 프레임에 온다
	context.AddMouseButton(MouseButton::Left, false);
	frame();
	CHECK(Near(value, 1.23f));
	context.AddMousePosition({ 200, 105 });
	frame();
	CHECK(Near(value, 1.23f));
}

TEST(DragFloat, SmallStepsAreNotLost)
{
	// 1픽셀은 0.001이라 보이는 자릿수보다 작고, 백만 근처의 float 간격(0.0625)보다도 작다
	Context context;
	for (const float start : { 0.0f, 1000000.0f })
	{
		float value = start;
		const auto frame = [&] { Frame(context, [&] { DragFloat(context, "##D", value, { .speed = 0.001f }); }); };
		Drag(context, { 150 }, frame);
		for (int i = 1; i <= 500; ++i)
		{
			context.AddMousePosition({ 150.0f + static_cast<float>(i), 105 });
			frame();
		}
		CHECK(Near(value, start + 0.5f));
		Release(context, frame);
	}
}

TEST(DragFloat, TurnsBackImmediatelyAtLimit)
{
	Context context;
	float value = 0.0f;
	const auto frame = [&] { Frame(context, [&] { DragFloat(context, "##D", value, { .speed = 1, .min = -5, .max = 5 }); }); };
	Drag(context, { 150, 400 }, frame);
	CHECK(value == 5.0f);
	context.AddMousePosition({ 398, 105 });
	frame();
	CHECK(value == 3.0f);
}

TEST(DragFloat, KeepsValueChangedByApp)
{
	Context context;
	float value = 0.0f;
	const auto frame = [&] { Frame(context, [&] { DragFloat(context, "##D", value, { .speed = 1 }); }); };
	Drag(context, { 150, 160 }, frame);
	CHECK(value == 10.0f);
	value = 50.0f;
	frame();
	CHECK(value == 50.0f);
	context.AddMousePosition({ 161, 105 });
	frame();
	CHECK(value == 51.0f);
}

TEST(DragFloat, StartsFreshEachTime)
{
	Context context;
	float a = 100.0f;
	float b = 0.0f;
	const auto frame = [&]
	{
		Frame(context, [&]
		{
			const BoxScope row(context, { .width = Size::Grow() });
			DragFloat(context, "##A", a, { .speed = 1 });
			DragFloat(context, "##B", b, { .speed = 1 });
		});
	};
	Drag(context, { 150, 250 }, frame);     // B 위로 지나가도 A만 바뀐다
	CHECK(a == 200.0f && b == 0.0f);
	Release(context, frame);
	Drag(context, { 250, 253 }, frame);
	CHECK(a == 200.0f && b == 3.0f);
}

TEST(DragFloat, NumbersNeverShowNegativeZero)
{
	// 부호가 붙으면 글자 하나만큼 정점이 늘어난다. 칸을 넘은 글자는 그리지 않으므로 글자를 작게 한다.
	const auto count = [](float _value)
	{
		Context context;
		context.AddFont(BuildTestFont(), TestFontSize * 0.5f);
		Frame(context, [&] { DragFloat(context, "##D", _value); });
		return context.GetDrawData().totalVertices;
	};
	CHECK(count(-0.001f) == count(0.0f));
	CHECK(count(-0.01f) == count(0.0f) + 4);
	CHECK(count(std::numeric_limits<float>::lowest()) == count(0.0f) + 4 * 39);    // 정수 39자리와 부호
}

// ---------------------------------------------------------------- 배치와 테마

TEST(WidgetLayout, FieldsLineUp)
{
	Context context;
	context.AddFont(BuildTestFont(), TestFontSize);
	float values[5] = { 0, 0, 0, 12345, -1 };
	WidgetId ids[5] = {};
	Frame(context, [&]
	{
		context.GetTheme().labelWidth = 60;
		const char* labels[5] = { "A", "AAAAAAAAAAAA", "##X", "##Y", "##Z" };
		for (int i = 0; i < 5; ++i)
			ids[i] = context.GetId(labels[i]);
		Slider(context, labels[0], values[0]);
		DragFloat(context, labels[1], values[1]);
		const BoxScope row(context, { .width = Size::Grow(), .gap = 4 });
		for (int i = 2; i < 5; ++i)
			DragFloat(context, labels[i], values[i]);
	});
	CHECK(RectOf(context, ids[0]).x == 168.0f);                  // 라벨의 길이와 상관없이 100 + 60 + 8
	CHECK((RectOf(context, ids[1]) == Rect{ 168, 128, 144, 28 }));
	for (int i = 2; i < 5; ++i)
		CHECK((RectOf(context, ids[i]) == Rect{ 100.0f + 72.0f * static_cast<float>(i - 2), 156, 68, 28 }));
}

TEST(Theme, ChangesWidgetColors)
{
	Context context;
	constexpr Color Custom = Color::FromBytes(1, 2, 3);
	context.GetTheme().control = Custom;
	Frame(context, [&] { (void)Button(context, "Button", Size::Fixed(50)); });
	REQUIRE(context.GetDrawData().totalVertices > 0);
	CHECK(context.GetDrawData().lists[0]->GetVertices()[0].color == Custom);
}
