#include <cstdint>
#include <string>
#include <string_view>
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
	constexpr KeyModifiers Ctrl = { .ctrl = true };
	constexpr KeyModifiers Shift = { .shift = true };
	constexpr KeyModifiers CtrlShift = { .ctrl = true, .shift = true };

	// 칸 하나가 (100, 100)에 있다. 폭 212에서 여백 8을 빼고 글자는 x = 108부터 196픽셀 안에 놓인다.
	// 글자 폭은 A 10, B 8, 가 16, 공백 5다.
	struct Field
	{
		Test::TestContext         context;
		std::string     text;
		InputTextDesc   desc;
		InputTextResult last;
		int             changes = 0;
		int             submits = 0;
		float           deltaTime = 0.0f;

		explicit Field(std::string_view _text = {}, bool _focus = true)
			: text(_text)
		{
			context.AddFont(BuildTestFont(), TestFontSize);
			Frame();
			if (_focus)
			{
				context.SetFocus(id);
				Frame();
				Press(Key::End);
			}
		}

		WidgetId id = InvalidWidgetId;

		void Frame()
		{
			context.BeginFrame(deltaTime, { 800, 600 });
			context.BeginLayout("Test", { 100, 100, 212, 400 }, { .direction = Direction::Column });
			id = context.GetId("##T");
			last = InputText(context, "##T", text, desc);
			changes += last.changed;
			submits += last.submitted;
			context.EndLayout();
			context.EndFrame();
		}

		void Press(Key _key, KeyModifiers _modifiers = {})
		{
			context.AddKey(_key, _modifiers);
			Frame();
		}

		void Type(std::string_view _characters)
		{
			for (std::size_t offset = 0; offset < _characters.size();)
				context.AddCharacter(DecodeUtf8(_characters, offset));
			Frame();
		}

		void Compose(std::string_view _composition)
		{
			context.AddComposition(_composition, _composition.size());
			Frame();
		}

		// 누르고 떼지 않는다
		void MouseDown(float _x, KeyModifiers _modifiers = {})
		{
			context.AddMousePosition({ _x, 110 });
			Frame();
			Frame();
			context.AddMouseButton(MouseButton::Left, true, _modifiers);
			Frame();
		}

		void MouseUp()
		{
			context.AddMouseButton(MouseButton::Left, false);
			Frame();
		}

		void Click(float _x, KeyModifiers _modifiers = {})
		{
			deltaTime = 1.0f;    // 앞의 클릭과 더블클릭으로 이어지지 않게 한다
			MouseDown(_x, _modifiers);
			MouseUp();
			deltaTime = 0.0f;
		}

		// 선택한 글자. 클립보드로 알아낸다.
		std::string Selected()
		{
			context.SetClipboardText("");
			Press(Key::C, Ctrl);
			return context.GetClipboardText();
		}

		bool IsFocused() const { return context.GetFocusId() == id; }
		float CaretX() const { return context.GetCaretRect().x; }
	};
}

// ---------------------------------------------------------------- UTF-8

TEST(Utf8, AppendMatchesDecode)
{
	for (const char32_t codepoint : { U'A', U'\x7F', U'\x80', U'\u07FF', U'\u0800', U'\uAC00', U'\uFFFF', U'\U00010000', U'\U0010FFFF' })
	{
		std::string text;
		AppendUtf8(text, codepoint);
		std::size_t offset = 0;
		CHECK(DecodeUtf8(text, offset) == codepoint);
		CHECK(offset == text.size());
	}
	std::string invalid;
	AppendUtf8(invalid, 0xD800);
	AppendUtf8(invalid, 0x110000);
	CHECK(invalid == "\xEF\xBF\xBD\xEF\xBF\xBD");
}

// ---------------------------------------------------------------- 입력과 이동

TEST(InputText, TypesInOrderWithinOneFrame)
{
	Field field;
	field.context.AddCharacter(U'a');
	field.context.AddCharacter(U'b');
	field.context.AddKey(Key::Left);
	field.context.AddCharacter(U'가');
	field.context.AddKey(Key::Home);
	field.context.AddKey(Key::Delete);
	field.Frame();
	CHECK(field.text == "가b");
	CHECK(field.changes == 1);
	field.Frame();
	CHECK(field.changes == 1);
}

TEST(InputText, IgnoresControlCharacters)
{
	Field field;
	for (const char32_t codepoint : { 0x01u, 0x08u, 0x0Du, 0x7Fu, 0x85u, 0xD800u, 0x110000u })
		field.context.AddCharacter(codepoint);
	field.Frame();
	CHECK(field.text.empty() && field.changes == 0);
}

TEST(InputText, MovesAndDeletesWholeCharacters)
{
	Field field("a가😀");
	field.Press(Key::Left);
	field.Type("1");
	CHECK(field.text == "a가1😀");
	field.Press(Key::Left);
	field.Press(Key::Left);
	field.Type("2");
	CHECK(field.text == "a2가1😀");
	field.Press(Key::Delete);
	CHECK(field.text == "a21😀");
	field.Press(Key::End);
	field.Press(Key::Backspace);
	CHECK(field.text == "a21");
	field.Press(Key::Home);
	field.Press(Key::Backspace);    // 처음과 끝에서는 아무 일도 없다
	field.Press(Key::Left);
	field.Press(Key::End);
	field.Press(Key::Delete);
	field.Press(Key::Right);
	CHECK(field.text == "a21");
}

TEST(InputText, SurvivesBrokenUtf8)
{
	Field field("a\xEA\xB0" "b\x80\xF0");
	for (int i = 0; i < 6; ++i)
		field.Press(Key::Left);
	for (int i = 0; i < 6; ++i)
		field.Press(Key::Delete);
	CHECK(field.text.empty());
}

TEST(InputText, WordSteps)
{
	Field field("foo  bar.baz_1");
	field.Press(Key::Left, Ctrl);
	field.Type("|");
	CHECK(field.text == "foo  bar.|baz_1");
	field.Press(Key::Home);
	field.Press(Key::Right, Ctrl);
	field.Type("|");
	CHECK(field.text == "foo  |bar.|baz_1");
	field.Press(Key::Backspace, Ctrl);
	field.Press(Key::Backspace, Ctrl);
	CHECK(field.text == "bar.|baz_1");
	field.Press(Key::Delete, Ctrl);
	CHECK(field.text == ".|baz_1");
}

TEST(InputText, SelectionIsReplaced)
{
	Field field("abcdef");
	field.Press(Key::Left, Shift);
	field.Press(Key::Left, Shift);
	CHECK(field.Selected() == "ef");
	field.Type("X");
	CHECK(field.text == "abcdX");

	field.Press(Key::Left, Shift);
	field.Press(Key::Left, Shift);
	field.Press(Key::Left);         // 선택의 앞쪽 끝으로 간다
	field.Type("-");
	CHECK(field.text == "abc-dX");

	field.Press(Key::A, Ctrl);
	field.Press(Key::Backspace);
	CHECK(field.text.empty());
}

TEST(InputText, MaxLengthCountsCharacters)
{
	Field field;
	field.desc.maxLength = 3;
	field.Type("가나다라");
	CHECK(field.text == "가나다");
	field.Press(Key::Left, Shift);
	field.context.SetClipboardText("123");
	field.Press(Key::V, Ctrl);      // 선택한 한 글자 자리만 남는다
	CHECK(field.text == "가나1");
	field.changes = 0;
	field.Type("x");
	CHECK(field.changes == 0);
}

// ---------------------------------------------------------------- 클립보드와 되돌리기

TEST(InputText, CopyCutPaste)
{
	Field field("one two");
	field.Press(Key::Left, CtrlShift);
	field.Press(Key::X, Ctrl);
	CHECK(field.text == "one ");
	CHECK(field.context.GetClipboardText() == "two");
	field.Press(Key::X, Ctrl);      // 선택이 없으면 클립보드를 지우지 않는다
	CHECK(field.context.GetClipboardText() == "two");
	field.Press(Key::Home);
	field.Press(Key::V, Ctrl);
	CHECK(field.text == "twoone ");

	field.context.SetClipboardText("a\r\nb\tc\x01\r\n");
	field.Press(Key::A, Ctrl);
	field.Press(Key::V, Ctrl);
	CHECK(field.text == "a b c");
}

TEST(InputText, UsesGivenClipboard)
{
	Field field("abc");
	std::string outside = "XYZ";
	field.context.SetClipboard({ [&] { return outside; }, [&](std::string_view _text) { outside = _text; } });
	field.Press(Key::V, Ctrl);
	CHECK(field.text == "abcXYZ");
	field.Press(Key::A, Ctrl);
	field.Press(Key::C, Ctrl);
	CHECK(outside == "abcXYZ");
}

TEST(InputText, UndoAndRedo)
{
	Field field("x");
	field.Type("ab");
	field.Type("c de");
	field.Press(Key::Backspace);
	field.Press(Key::Z, Ctrl);
	CHECK(field.text == "xabc de");
	field.Press(Key::Z, Ctrl);      // 단어 단위
	CHECK(field.text == "xabc");
	field.Press(Key::Z, Ctrl);
	CHECK(field.text == "x");
	field.changes = 0;
	field.Press(Key::Z, Ctrl);
	CHECK(field.text == "x" && field.changes == 0);

	field.Press(Key::Y, Ctrl);
	field.Press(Key::Z, CtrlShift);
	CHECK(field.text == "xabc de");
	field.Press(Key::Z, Ctrl);
	field.Type("!");
	field.Press(Key::Y, Ctrl);      // 새로 치면 다시 하기는 사라진다
	CHECK(field.text == "xabc!");
}

TEST(InputText, AppMayChangeTextWhileEditing)
{
	Field field("abcdef");
	field.text = "가";              // 커서 6은 이제 글자 밖이다
	field.Frame();
	field.Type("1");
	CHECK(field.text == "가1");
	field.Press(Key::Left);
	field.Press(Key::Left);
	field.Press(Key::Right);        // 커서 3
	field.text = "a가b";            // 3은 "가"의 가운데다
	field.Frame();
	field.Type("2");
	CHECK(field.text == "a2가b");
	field.Press(Key::Z, Ctrl);
	CHECK(field.text == "a가b");
	field.Press(Key::Z, Ctrl);      // 앱이 바꾸기 전으로는 돌아가지 않는다
	CHECK(field.text == "a가b");
}

// ---------------------------------------------------------------- 포커스

TEST(InputText, EnterSubmitsAndEscapeReverts)
{
	Field field("old");
	field.Type("!");
	field.Press(Key::Enter);
	CHECK(field.submits == 1 && field.text == "old!" && !field.IsFocused());
	field.Type("x");
	CHECK(field.text == "old!");

	field.context.SetFocus(field.id);
	field.Frame();
	field.changes = 0;
	field.Type("new");              // 들어오면 전체가 선택돼 있다
	CHECK(field.text == "new");
	field.Press(Key::Escape);
	CHECK(field.text == "old!" && field.changes == 2 && field.submits == 1 && !field.IsFocused());
}

TEST(InputText, TextAfterEnterWaitsForNextFocus)
{
	// 콘솔: Enter마다 비우고 계속 입력받는다. 한 프레임에 밀려 들어와도 잃지 않는다.
	Field field;
	std::string log;
	for (const char32_t codepoint : std::u32string_view(U"ab\ncd\n"))
	{
		if (codepoint == U'\n')
			field.context.AddKey(Key::Enter);
		else
			field.context.AddCharacter(codepoint);
	}
	for (int i = 0; i < 6; ++i)
	{
		field.Frame();
		if (field.last.submitted)
		{
			log += field.text + ";";
			field.text.clear();
			field.context.SetFocus(field.id);
		}
	}
	CHECK(log == "ab;cd;");
}

TEST(InputText, ClickMovesFocusAndTypingGoesToRightField)
{
	Test::TestContext context;
	std::string a;
	std::string b;
	bool showB = true;
	const auto frame = [&]
	{
		context.BeginFrame(0.0f, { 800, 600 });
		context.BeginLayout("Test", { 100, 100, 200, 400 }, { .direction = Direction::Column });
		InputText(context, "##A", a);
		if (showB)
			InputText(context, "##B", b);
		context.EndLayout();
		context.EndFrame();
	};
	const auto click = [&](Vec2 _position)
	{
		context.AddMousePosition(_position);
		context.AddMouseButton(MouseButton::Left, true);
		context.AddMouseButton(MouseButton::Left, false);
	};
	frame();
	// 글꼴이 없으면 칸의 높이는 12. 느린 프레임에 클릭과 글자가 모두 밀려 왔다.
	click({ 150, 106 });
	context.AddCharacter(U'1');
	click({ 150, 118 });
	context.AddCharacter(U'2');
	context.AddKey(Key::Tab);       // 끝에서 처음으로 돈다
	context.AddCharacter(U'3');
	context.AddKey(Key::Tab, Shift);
	context.AddCharacter(U'4');
	for (int i = 0; i < 20; ++i)
		frame();
	CHECK(a == "3");                // Tab으로 들어가면 전체가 선택돼 있어서 바뀐다
	CHECK(b == "4");
	CHECK(context.WantsTextInput());

	// 마우스를 A에 둔 채 B에 쓰고 바로 A를 눌렀다. 먼저 불리는 A가 포커스를 가져가도 글자는 B의 것이다.
	click({ 150, 106 });
	context.AddKey(Key::Tab);
	context.AddCharacter(U'5');
	click({ 150, 106 });
	for (int i = 0; i < 20; ++i)
		frame();
	CHECK(a == "3" && b == "5");

	context.AddKey(Key::Tab);
	frame();
	frame();
	showB = false;                  // 편집하던 위젯이 사라졌다
	frame();
	CHECK(!context.WantsTextInput());

	context.SetFocus(1234);         // 없는 위젯
	frame();
	frame();
	CHECK(!context.WantsTextInput());

	click({ 150, 106 });
	for (int i = 0; i < 5; ++i)
		frame();
	CHECK(context.WantsTextInput());
	click({ 700, 500 });
	for (int i = 0; i < 5; ++i)
		frame();
	CHECK(!context.WantsTextInput());
}

// ---------------------------------------------------------------- 마우스

TEST(InputText, MousePlacesCaretAndSelects)
{
	Field field("AAAA BBB", false);         // A는 10씩, 공백 45까지, B는 8씩
	field.Click(108 + 14);                  // 둘째 글자의 왼쪽 절반
	CHECK(field.CaretX() == 118.0f);
	field.Click(108 + 16);
	CHECK(field.CaretX() == 128.0f);
	field.Click(300);
	CHECK(field.CaretX() == 108.0f + 69.0f);

	field.Click(108 + 10);
	field.Click(108 + 30, Shift);
	CHECK(field.Selected() == "AA");

	field.deltaTime = 1.0f;
	field.MouseDown(108 + 53);              // 끌어서 선택
	field.deltaTime = 0.0f;
	field.context.AddMousePosition({ 108 + 20, 300 });
	field.context.AddMouseButton(MouseButton::Left, false);
	field.Frame();
	CHECK(field.Selected() == "AA B");
	field.context.AddMousePosition({ 108, 110 });
	field.Frame();
	CHECK(field.Selected() == "AA B");      // 뗀 뒤에는 움직이지 않는다
}

TEST(InputText, DoubleClickSelectsWord)
{
	Field field("AAAA BBB", false);
	field.MouseDown(108 + 50);
	CHECK(field.Selected().empty());
	field.MouseUp();
	field.MouseDown(108 + 50);
	CHECK(field.Selected() == "BBB");
	field.MouseUp();
	field.MouseDown(108 + 50);
	CHECK(field.Selected() == "AAAA BBB");
	field.MouseUp();

	field.deltaTime = 0.3f;                 // 누름 사이가 0.4초를 넘으면 따로 누른 것이다
	field.Frame();
	field.Frame();
	field.MouseDown(108 + 50);
	CHECK(field.Selected().empty());
}

// ---------------------------------------------------------------- 한글 조합

TEST(InputText, CompositionIsShownButNotStoredUntilDone)
{
	Field field("AB");
	field.Press(Key::Left);
	field.changes = 0;
	const std::uint32_t before = field.context.GetDrawData().totalVertices;
	field.Compose("가");
	CHECK(field.text == "AB" && field.changes == 0);
	CHECK(field.CaretX() == 108.0f + 10 + 16);
	CHECK(field.context.GetDrawData().totalVertices == before + 8);    // 글자와 밑줄

	// 다음 글자를 치기 시작하면 완성된 글자와 새 조합이 함께 온다
	field.context.AddCharacter(U'가');
	field.context.AddComposition("가", 3);
	field.Frame();
	CHECK(field.text == "A가B" && field.changes == 1);
	CHECK(field.CaretX() == 108.0f + 10 + 32);
	field.Compose("");
	CHECK(field.text == "A가B" && field.changes == 1);
	CHECK(field.CaretX() == 108.0f + 10 + 16);
}

TEST(InputText, CompositionReplacesSelection)
{
	Field field("AAB");
	field.Press(Key::A, Ctrl);
	field.Compose("가");
	CHECK(field.text.empty());
	field.context.AddCharacter(U'가');
	field.context.AddComposition("", 0);
	field.Frame();
	CHECK(field.text == "가");
	field.Press(Key::Z, Ctrl);
	field.Press(Key::Z, Ctrl);
	CHECK(field.text == "AAB");
}

// ---------------------------------------------------------------- 그리기

TEST(InputText, LongTextScrollsToKeepCaretVisible)
{
	Field field(std::string(40, 'A'));       // 400픽셀. 보이는 폭은 196
	CHECK(field.CaretX() == 108.0f + 195.0f);
	field.Press(Key::Left);
	CHECK(field.CaretX() == 108.0f + 185.0f);    // 보이는 동안에는 밀지 않는다
	field.Press(Key::Home);
	CHECK(field.CaretX() == 108.0f);
	field.Press(Key::End);
	for (int i = 0; i < 30; ++i)
		field.Press(Key::Backspace);
	CHECK(field.CaretX() == 108.0f + 100.0f);    // 오른쪽에 빈 곳을 남기지 않고 당긴다

	field.Type(std::string(40, 'B'));
	int outside = 0;
	for (const DrawCommand& command : field.context.GetDrawData().lists[0]->GetCommands())
	{
		for (std::uint32_t i = 0; i < command.indexCount; ++i)
		{
			const Vertex& vertex = field.context.GetDrawData().lists[0]->GetVertices()[field.context.GetDrawData().lists[0]->GetIndices()[command.firstIndex + i]];
			outside += command.clipRect.w > 196.0f && (vertex.position.x < 100.0f || vertex.position.x > 312.0f);
		}
	}
	CHECK(outside == 0);                         // 칸 밖으로 나가는 것은 모두 클립 안에 있다

	field.Click(108 + 3);                        // 밀린 상태에서도 누른 글자에 커서가 선다
	CHECK(field.CaretX() >= 108.0f && field.CaretX() <= 108.0f + 8.0f);
	field.Type("가");
	CHECK(field.text.find("가") > 10 && field.text.find("가") < 40);
}

TEST(InputText, FocusDoesNotMoveText)
{
	// 편집할 때와 아닐 때 그리는 길이 다르다. 글자의 위치는 같아야 한다.
	Field field("AB\tA", false);
	const auto glyphs = [&]
	{
		std::vector<Vec2> positions;
		const DrawList& list = *field.context.GetDrawData().lists[0];
		for (const Vertex& vertex : list.GetVertices())
		{
			if (vertex.color == field.context.GetTheme().text)
				positions.push_back(vertex.position);
		}
		return positions;
	};
	const auto before = glyphs();
	CHECK(before.size() == 12);
	field.context.SetFocus(field.id);
	field.context.AddWindowFocus(false);         // 커서를 숨긴다
	field.Frame();
	CHECK(glyphs() == before);
}

TEST(InputText, CaretBlinksAndRestartsOnInput)
{
	Field field("A");
	const auto visible = [&](float _deltaTime)
	{
		field.deltaTime = _deltaTime;
		field.Frame();
		field.deltaTime = 0.0f;
		field.Frame();
		return field.context.GetDrawData().totalVertices;
	};
	const std::uint32_t on = visible(0.0f);
	CHECK(visible(0.6f) == on - 4);
	CHECK(visible(0.5f) == on);
	CHECK(visible(0.6f) == on - 4);
	field.Press(Key::Home);
	CHECK(visible(0.0f) == on);
}

TEST(InputText, HintIsShownOnlyWhenEmpty)
{
	Field field("", false);
	const std::uint32_t empty = field.context.GetDrawData().totalVertices;
	field.desc.hint = "AA";
	field.Frame();
	CHECK(field.context.GetDrawData().totalVertices == empty + 8);
	field.text = "A";
	field.Frame();
	CHECK(field.context.GetDrawData().totalVertices == empty + 4);
}

TEST(Layout, BoxDrawingRunsBetweenBackgroundAndChildren)
{
	Test::TestContext context;
	Rect drawn;
	context.BeginFrame(0.0f, { 800, 600 });
	context.BeginLayout("Test", { 10, 10, 100, 100 }, { .padding = Padding::All(5) });
	{
		const BoxScope box(context, { .width = Size::Fixed(40), .height = Size::Fixed(30), .style = { .background = White } });
		context.SetBoxDrawing([&](DrawList& _draw, const Rect& _rect) { drawn = _rect; _draw.AddRectFilled(_rect, Black); });
		const BoxScope child(context, { .width = Size::Fixed(5), .height = Size::Fixed(5), .style = { .background = White } });
	}
	context.EndLayout();
	context.EndFrame();
	CHECK((drawn == Rect{ 15, 15, 40, 30 }));
	REQUIRE(context.GetDrawData().totalVertices == 12);
	CHECK(context.GetDrawData().lists[0]->GetVertices()[4].color == Black);
	CHECK(context.GetDrawData().lists[0]->GetVertices()[8].color == White);
}
