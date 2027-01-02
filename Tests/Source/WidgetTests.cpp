#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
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
				_frame();    // hovered가 되는 프레임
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
	Test::TestContext context;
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

TEST(Image, FillsItsBoxAndSkipsMissingTexture)
{
	constexpr TextureId Texture = 7;

	Context context;
	Frame(context, [&]
	{
		Image(context, InvalidTexture, Size::Fixed(30), Size::Fixed(20));
		Image(context, Texture, Size::Grow(), Size::Fixed(40));
	});

	int images = 0;
	for (const DrawList* list : context.GetDrawData().lists)
	{
		for (const DrawCommand& command : list->GetCommands())
		{
			REQUIRE(command.texture != InvalidTexture);
			if (command.texture != Texture)
				continue;
			++images;
			REQUIRE(command.indexCount == 6);
			float left = 1e9f, top = 1e9f, right = 0.0f, bottom = 0.0f;
			for (std::uint32_t i = 0; i < command.indexCount; ++i)
			{
				const Vec2 at = list->GetVertices()[list->GetIndices()[command.firstIndex + i]].position;
				left = std::min(left, at.x);
				top = std::min(top, at.y);
				right = std::max(right, at.x);
				bottom = std::max(bottom, at.y);
			}
			CHECK(left == 100.0f && right == 312.0f);
			CHECK(top == 120.0f && bottom == 160.0f);    // 텍스처가 없는 것도 자리는 차지한다
		}
	}
	CHECK(images == 1);
}

TEST(Checkbox, TogglesOnceFromBoxOrLabel)
{
	Test::TestContext context;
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
	Test::TestContext context;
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
	Test::TestContext context;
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
	Test::TestContext context;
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
	Test::TestContext context;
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
	Test::TestContext context;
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
	Test::TestContext context;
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
	Test::TestContext context;
	float value = 1.234f;
	int changes = 0;
	const auto frame = [&] { Frame(context, [&] { changes += DragFloat(context, "##D", value, { .speed = 0.5f }); }); };

	Drag(context, { 150 }, frame);
	frame();
	CHECK(value == 1.234f && changes == 0);
	context.AddMousePosition({ 152, 105 });    // 손떨림은 끈 것이 아니다
	frame();
	CHECK(value == 1.234f && changes == 0);
	context.AddMousePosition({ 160, 105 });    // 끌기로 인정되면 처음 누른 곳부터 센다
	frame();
	CHECK(Near(value, 6.23f) && changes == 1);
	context.AddMousePosition({ 161, 105 });    // 그 뒤로는 1픽셀씩 따라온다
	frame();
	CHECK(Near(value, 6.73f) && changes == 2);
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
	Test::TestContext context;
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
	Test::TestContext context;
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
	Test::TestContext context;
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
	Test::TestContext context;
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

// ---------------------------------------------------------------- DragFloat에 숫자 치기

namespace
{
	// 칸 두 개. A는 x = 100 ~ 206, B는 206 ~ 312
	struct NumberFields
	{
		Test::TestContext       context;
		float         a = 1.234f;
		float         b = 5.0f;
		int           changes = 0;
		DragFloatDesc desc = { .speed = 1 };

		NumberFields() { Step(); }

		void Step(float _deltaTime = 0.0f)
		{
			context.BeginFrame(_deltaTime, { 800, 600 });
			context.BeginLayout("Test", { 100, 100, 212, 400 });
			changes += DragFloat(context, "##A", a, desc);
			changes += DragFloat(context, "##B", b, desc);
			context.EndLayout();
			context.EndFrame();
		}

		void Click(float _x, KeyModifiers _modifiers = {})
		{
			context.AddMousePosition({ _x, 105 });
			context.AddMouseButton(MouseButton::Left, true, _modifiers);
			context.AddMouseButton(MouseButton::Left, false);
			Flush();
		}

		void DoubleClick(float _x)
		{
			Click(_x);
			Click(_x);
		}

		void Type(std::string_view _text)
		{
			for (const char character : _text)
				context.AddCharacter(static_cast<char32_t>(character));
			Flush();
		}

		void Press(Key _key, KeyModifiers _modifiers = {})
		{
			context.AddKey(_key, _modifiers);
			Flush();
		}

		void Flush()
		{
			for (int i = 0; i < 6; ++i)
				Step();
		}
	};
}

TEST(DragFloatInput, DoubleClickReplacesValue)
{
	NumberFields test;
	test.Click(150);
	CHECK(!test.context.WantsTextInput());      // 한 번 누른 것은 끌기의 시작이다
	test.Step(1.0f);
	test.DoubleClick(150);
	CHECK(test.context.WantsTextInput());
	CHECK(test.a == 1.234f && test.changes == 0);

	test.Type("-7.5");                          // 전체가 선택돼 있어서 바로 바뀐다
	CHECK(test.a == -7.5f);
	test.Press(Key::Enter);
	CHECK(test.a == -7.5f && !test.context.WantsTextInput());
	test.Type("9");
	CHECK(test.a == -7.5f);
}

TEST(DragFloatInput, LeavingWithoutTypingKeepsExactValue)
{
	NumberFields test;
	test.Click(150, { .ctrl = true });
	CHECK(test.context.WantsTextInput());
	test.Press(Key::Enter);
	CHECK(test.a == 1.234f);                    // 1.23으로 보여도 바꾸지 않는다

	test.Click(150, { .ctrl = true });
	test.Press(Key::End);
	test.Type("9");
	CHECK(Near(test.a, 1.24f));                 // 1.239
	test.Press(Key::Backspace);
	CHECK(test.a == 1.234f);                    // 처음 글자로 돌아오면 처음 값이다
}

TEST(DragFloatInput, EscapeAndInvalidTextRestoreValue)
{
	for (const std::string_view text : { "", "-", "abc", "1.2.3", "12x", "inf", "nan", "1e999", "+-5", "0x10", "1 2" })
	{
		NumberFields test;
		test.Click(150, { .ctrl = true });
		test.Type("42");
		CHECK(test.a == 42.0f);
		test.Press(Key::A, { .ctrl = true });
		test.Press(Key::Backspace);
		test.Type(text);
		CHECK(test.a == 1.234f);
		test.Press(Key::Enter);
		CHECK(test.a == 1.234f);
	}

	NumberFields test;
	test.Click(150, { .ctrl = true });
	test.Type("42");
	test.Press(Key::Escape);
	CHECK(test.a == 1.234f && !test.context.WantsTextInput());
}

TEST(DragFloatInput, AcceptsNumberForms)
{
	const std::pair<std::string_view, float> cases[] = { { "+3", 3.0f }, { ".5", 0.5f }, { "-.25", -0.25f }, { "7.", 7.0f }, { "1e2", 100.0f }, { "  8 ", 8.0f }, { "1.239", 1.24f }, { "-0", 0.0f } };
	for (const auto& [text, expected] : cases)
	{
		NumberFields test;
		test.Click(150, { .ctrl = true });
		test.Type(text);
		CHECK(Near(test.a, expected));
	}
}

TEST(DragFloatInput, ClampsButLetsUserKeepTyping)
{
	NumberFields test;
	test.desc.min = 10;
	test.desc.max = 60;
	test.a = 20;
	test.Click(150, { .ctrl = true });
	test.Type("5");
	CHECK(test.a == 10.0f);
	test.Type("0");                             // 칸의 글자는 "10"이 아니라 "5"였다
	CHECK(test.a == 50.0f);
	test.Type("0");
	CHECK(test.a == 60.0f);
}

TEST(DragFloatInput, MovingToOtherFieldKeepsBothValues)
{
	NumberFields test;
	test.Click(150, { .ctrl = true });
	test.Type("11");
	test.Press(Key::Tab);
	test.Type("22");
	CHECK(test.a == 11.0f && test.b == 22.0f);
	test.Press(Key::Tab, { .shift = true });
	test.Type("33");
	CHECK(test.a == 33.0f && test.b == 22.0f);

	test.Step(1.0f);
	test.Click(250, { .ctrl = true });          // A를 편집하다가 바로 B를 편집한다
	test.Type("44");
	CHECK(test.a == 33.0f && test.b == 44.0f);
	test.Step(1.0f);
	test.Click(150);                            // 뒤의 칸을 편집하다가 앞의 칸을 한 번만 누른다
	CHECK(test.a == 33.0f && test.b == 44.0f && !test.context.WantsTextInput());
}

TEST(DragFloatInput, SecondPressAfterDragIsNotDoubleClick)
{
	NumberFields test;
	test.b = 0;
	for (int i = 0; i < 2; ++i)                 // 제자리로 빠르게 돌아와 다시 끈다
	{
		test.context.AddMousePosition({ 250, 105 });
		test.context.AddMouseButton(MouseButton::Left, true);
		test.Flush();
		test.context.AddMousePosition({ 260, 105 });
		test.context.AddMouseButton(MouseButton::Left, false);
		test.Flush();
	}
	CHECK(test.b == 20.0f && !test.context.WantsTextInput());
}

TEST(DragFloatInput, ShakyDoubleClickDoesNotChangeValue)
{
	NumberFields test;
	test.context.AddMousePosition({ 150, 105 });
	test.context.AddMouseButton(MouseButton::Left, true);
	test.context.AddMousePosition({ 152, 106 });
	test.context.AddMouseButton(MouseButton::Left, false);
	test.context.AddMouseButton(MouseButton::Left, true);
	test.context.AddMousePosition({ 151, 105 });
	test.context.AddMouseButton(MouseButton::Left, false);
	test.Flush();
	test.Flush();
	CHECK(test.context.WantsTextInput());
	CHECK(test.a == 1.234f && test.changes == 0);
}

TEST(DragFloatInput, MixedStartsEmptyAndTakesSameValue)
{
	NumberFields test;
	test.a = 4.0f;
	test.desc.mixed = true;
	test.DoubleClick(150);
	CHECK(test.context.WantsTextInput());
	CHECK(test.a == 4.0f && test.changes == 0);
	test.Press(Key::Enter);
	CHECK(test.a == 4.0f && test.changes == 0);    // 아무것도 안 쳤으면 그대로다

	test.Step(1.0f);
	test.DoubleClick(150);
	test.context.AddCharacter(U'4');
	test.Step();
	CHECK(test.a == 4.0f && test.changes == 1);    // 보여 주던 값과 같아도 나머지 값들이 바뀌어야 한다
}

TEST(DragFloat, MixedChangesOnlyWhenMoved)
{
	NumberFields test;
	test.desc.mixed = true;
	test.desc.max = 5.0f;
	test.b = 5.0f;
	test.Click(250);
	CHECK(test.changes == 0);

	test.context.AddMouseButton(MouseButton::Left, true);
	test.Step();
	test.context.AddMousePosition({ 260, 105 });
	test.Step();
	CHECK(test.b == 5.0f && test.changes == 1);    // 이미 끝에 있어도 나머지 값들은 끝으로 온다
}

TEST(DragFloatInput, FieldKeepsItsPlaceWhileEditing)
{
	Test::TestContext context;
	context.AddFont(BuildTestFont(), TestFontSize);
	float value = 1;
	WidgetId id = InvalidWidgetId;
	const auto frame = [&] { Frame(context, [&] { id = context.GetId("Name"); DragFloat(context, "Name", value); }); };
	frame();
	const Rect before = RectOf(context, id);
	CHECK((before == Rect{ 208, 100, 104, 28 }));
	context.SetFocus(id);
	frame();
	CHECK(RectOf(context, id) == before);
}

TEST(DragFloat, NumbersNeverShowNegativeZero)
{
	// 부호가 붙으면 글자 하나만큼 정점이 늘어난다. 칸을 넘은 글자는 그리지 않으므로 글자를 작게 한다.
	const auto count = [](float _value)
	{
		Test::TestContext context;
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
	Test::TestContext context;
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

TEST(Checkbox, MarkIsInsideBox)
{
	Test::TestContext context;
	context.GetTheme().paddingY = 10.0f;    // 줄이 16칸 상자보다 높아야 상자가 가운데에 온다
	bool value = false;
	const auto frame = [&] { Frame(context, [&] { Checkbox(context, "##C", value); }); };
	const auto getMark = [&]
	{
		Rect bounds;
		for (const Vertex& vertex : context.GetDrawData().lists[0]->GetVertices())
		{
			if (vertex.color != context.GetTheme().text)
				continue;
			const Vec2 point = { vertex.position.x, vertex.position.y };
			if (bounds.w == 0.0f && bounds.h == 0.0f && bounds.x == 0.0f)
				bounds = { point.x, point.y, 0.0f, 0.0f };
			const float right = std::max(bounds.Right(), point.x);
			const float bottom = std::max(bounds.Bottom(), point.y);
			bounds.x = std::min(bounds.x, point.x);
			bounds.y = std::min(bounds.y, point.y);
			bounds.w = right - bounds.x;
			bounds.h = bottom - bounds.y;
		}
		return bounds;
	};
	frame();
	CHECK(getMark().w == 0.0f);
	value = true;
	frame();
	CHECK((getMark() == Rect{ 103, 106, 9, 8 }));    // (100, 102)에 있는 상자의 가운데
}

TEST(Theme, ChangesWidgetColors)
{
	Test::TestContext context;
	constexpr Color Custom = Color::FromBytes(1, 2, 3);
	context.GetTheme().control = Custom;
	Frame(context, [&] { (void)Button(context, "Button", Size::Fixed(50)); });
	REQUIRE(context.GetDrawData().totalVertices > 0);
	CHECK(context.GetDrawData().lists[0]->GetVertices()[0].color == Custom);
}

TEST(Theme, ScopeAppliesOnlyInside)
{
	Test::TestContext context;
	const Theme before = context.GetTheme();
	constexpr Color Outer = Color::FromBytes(1, 2, 3);
	constexpr Color Inner = Color::FromBytes(4, 5, 6);
	const auto drawEarlyReturn = [&](bool _return)
	{
		ThemeScope theme(context);
		theme->control = Outer;
		if (_return)
			return;
		{
			ThemeScope inner(context, Theme::Light());
			inner->control = Inner;
			CHECK(context.GetTheme().text == Theme::Light().text);
			(void)Button(context, "Inner", Size::Fixed(50));
		}
		CHECK(context.GetTheme().control == Outer && context.GetTheme().text == before.text);    // 안쪽 것만 되돌아온다
		(void)Button(context, "Outer", Size::Fixed(50));
	};
	Frame(context, [&]
	{
		drawEarlyReturn(true);
		CHECK(context.GetTheme() == before);
		drawEarlyReturn(false);
		CHECK(context.GetTheme() == before);
		(void)Button(context, "After", Size::Fixed(50));
	});

	std::vector<Color> colors;    // 버튼 세 개의 바탕을 그린 순서대로
	for (const Vertex& vertex : context.GetDrawData().lists[0]->GetVertices())
	{
		const bool isButton = vertex.color == Inner || vertex.color == Outer || vertex.color == before.control;
		if (isButton && (colors.empty() || colors.back() != vertex.color))
			colors.push_back(vertex.color);
	}
	CHECK((colors == std::vector<Color>{ Inner, Outer, before.control }));
}

TEST(Theme, ChangesBorderThickness)
{
	Test::TestContext context;
	std::string text;
	constexpr Color Border = Color::FromBytes(1, 2, 3);
	const auto countInside = [&](float _thickness)    // 칸(100, 100, 212, 12)의 테두리 안쪽 윤곽이 _thickness만큼 들어왔는지 본다
	{
		context.GetTheme().rounding = 0.0f;
		context.GetTheme().border = Border;
		context.GetTheme().borderThickness = _thickness;
		Frame(context, [&] { InputText(context, "##T", text); });
		return std::ranges::count_if(context.GetDrawData().lists[0]->GetVertices(), [&](const Vertex& _vertex) { return _vertex.color == Border && _vertex.position.x == 100.0f + _thickness; });
	};
	CHECK(countInside(1.0f) == 2);
	CHECK(countInside(3.0f) == 2);
	CHECK(countInside(0.0f) == 0);    // 없앨 수도 있다
}

TEST(Theme, ChangesSliderHandle)
{
	// 손잡이가 넓어지면 가운데가 움직이는 범위도 바뀐다. 폭이 14면 자리는 20이라서 110 ~ 302다.
	Test::TestContext context;
	context.GetTheme().sliderHandleWidth = 14.0f;
	float value = 0.0f;
	const auto frame = [&] { Frame(context, [&] { Slider(context, "##S", value, { .decimals = 4 }); }); };
	Drag(context, { 206 }, frame);
	CHECK(Near(value, 0.5f));
	Drag(context, { 206, 254 }, frame);
	CHECK(Near(value, 0.75f));
	float left = 1000.0f;
	float right = 0.0f;
	for (const Vertex& vertex : context.GetDrawData().lists[0]->GetVertices())
	{
		if (vertex.color != context.GetTheme().text)
			continue;
		left = std::min(left, vertex.position.x);
		right = std::max(right, vertex.position.x);
	}
	CHECK(left == 247.0f && right == 261.0f);
}
