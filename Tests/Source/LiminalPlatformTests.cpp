// 숨긴 Liminal 창에 이벤트를 직접 넣어 Context에 전달되는 입력을 본다. 실제 마우스는 쓰지 않는다.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <variant>

#include <Liminal/Liminal.h>

#include "ReverieGUI/ReverieGUI.h"
#include "ReverieLiminal.h"
#include "TestFramework.h"

using namespace Reverie;

namespace
{
	struct LiminalRuntime
	{
		bool started = Liminal::Initialize();
		~LiminalRuntime() { Liminal::Shutdown(); }
	};

	struct HiddenWindow
	{
		Liminal::Window* window = Create();

		~HiddenWindow() { Liminal::Window::Destroy(window); }

		static Liminal::Window* Create();
	};

	Liminal::Window* HiddenWindow::Create()
	{
		static const LiminalRuntime runtime;
		Liminal::WindowDesc desc;
		desc.title = "ReverieGUI.Tests";
		desc.width = 200;
		desc.height = 200;
		desc.visible = false;
		desc.systemImeUI = false;
		Liminal::Window* result = runtime.started ? Liminal::Window::Create(desc) : nullptr;
		if (result == nullptr)
		{
			std::fprintf(stderr, "Liminal 창을 만들지 못했다\n");
			std::abort();
		}
		return result;
	}

	struct TestWindow
	{
		Context          context;
		HiddenWindow     hidden;
		Liminal::Window* window = hidden.window;
		LiminalPlatform  platform{ context, *window };

		Liminal::Event Make(Liminal::EventType _type) const
		{
			Liminal::Event event;
			event.type = _type;
			event.window = window->GetID();
			event.text = {};    // 가장 큰 멤버라 나머지도 0이 된다
			return event;
		}

		void Send(Liminal::EventType _type) { platform.HandleEvent(Make(_type)); }

		// 픽셀 좌표. Liminal처럼 논리 좌표로 바꿔 보낸다
		void Move(float _x, float _y)
		{
			Liminal::Event event = Make(Liminal::EventType::MouseMove);
			event.motion.x = _x / window->GetContentScale();
			event.motion.y = _y / window->GetContentScale();
			platform.HandleEvent(event);
		}

		void Press(Liminal::MouseButton _button, bool _down, bool _canceled = false, Liminal::Modifiers _modifiers = Liminal::Mod::None)
		{
			Liminal::Event event = Make(_down ? Liminal::EventType::MouseButtonDown : Liminal::EventType::MouseButtonUp);
			event.button = { _button, _modifiers, _canceled };
			platform.HandleEvent(event);
		}

		void SendKey(Liminal::Key _key, Liminal::Modifiers _modifiers = Liminal::Mod::None, bool _usedByIme = false)
		{
			Liminal::Event event = Make(Liminal::EventType::KeyDown);
			event.key = { _key, 1, _modifiers, false, _usedByIme };
			platform.HandleEvent(event);
		}

		void SendText(char32_t _codepoint)
		{
			Liminal::Event event = Make(Liminal::EventType::TextInput);
			event.text.codepoint = _codepoint;
			platform.HandleEvent(event);
		}

		void Compose(const char* _text, int _cursor)
		{
			Liminal::Event event = Make(Liminal::EventType::TextComposition);
			std::snprintf(event.text.utf8, sizeof(event.text.utf8), "%s", _text);
			event.text.cursor = _cursor;
			platform.HandleEvent(event);
		}

		const InputState& Frame()
		{
			context.BeginFrame(0.0f, { 200, 200 });
			context.EndFrame();
			return context.GetInput();
		}
	};
}

TEST(Liminal, MoveAndButtons)
{
	TestWindow test;
	test.Move(31, 47);
	CHECK((test.Frame().mousePosition == Vec2{ 31, 47 }));    // 배율이 100%가 아니어도 픽셀 그대로다
	CHECK(test.context.GetInput().mouseInside);

	test.Press(Liminal::MouseButton::Right, true, false, Liminal::Mod::Control);
	CHECK(test.Frame().IsPressed(MouseButton::Right));
	CHECK(test.context.GetInput().mouseModifiers.ctrl && !test.context.GetInput().mouseModifiers.shift);
	test.Press(Liminal::MouseButton::X1, true);               // 위젯이 쓰지 않는 버튼
	CHECK(!test.Frame().IsDown(MouseButton::Left));
	test.Press(Liminal::MouseButton::Right, false);
	CHECK(test.Frame().IsReleased(MouseButton::Right));
}

TEST(Liminal, IgnoresOtherWindows)
{
	TestWindow test;
	Liminal::Event event = test.Make(Liminal::EventType::TextInput);
	event.text.codepoint = U'a';
	event.window += 1;
	test.platform.HandleEvent(event);
	CHECK(test.Frame().keyboard.empty());
}

TEST(Liminal, LeaveWaitsForRelease)
{
	TestWindow test;
	test.Send(Liminal::EventType::MouseEnter);
	test.Move(10, 10);
	test.Press(Liminal::MouseButton::Left, true);
	test.Frame();
	test.Frame();
	test.Send(Liminal::EventType::MouseLeave);
	test.Move(-15, -20);
	CHECK(test.Frame().mouseInside);
	CHECK((test.context.GetInput().mousePosition == Vec2{ -15, -20 }));

	test.Press(Liminal::MouseButton::Left, false);
	test.Frame();
	CHECK(!test.Frame().mouseInside);
}

TEST(Liminal, CanceledReleaseIsNotClick)
{
	TestWindow test;
	test.Move(10, 10);
	test.Frame();
	test.Press(Liminal::MouseButton::Left, true);
	test.Press(Liminal::MouseButton::Right, true);
	CHECK(test.Frame().IsDown(MouseButton::Left));
	test.Press(Liminal::MouseButton::Left, false, true);
	test.Press(Liminal::MouseButton::Right, false, true);
	const InputState& input = test.Frame();
	CHECK(!input.IsDown(MouseButton::Left) && !input.IsDown(MouseButton::Right));
	CHECK(!input.IsReleased(MouseButton::Left) && !input.IsReleased(MouseButton::Right));
}

TEST(Liminal, WheelAndFocus)
{
	TestWindow test;
	Liminal::Event event = test.Make(Liminal::EventType::MouseWheel);
	event.wheel = { 3.0f, -1.5f, false };
	test.platform.HandleEvent(event);
	CHECK(test.Frame().mouseWheel == -1.5f);

	test.Send(Liminal::EventType::WindowBlur);
	CHECK(!test.Frame().windowFocused);
	test.Send(Liminal::EventType::WindowFocus);
	CHECK(test.Frame().windowFocused);
}

// ---------------------------------------------------------------- 키보드

namespace
{
	// 글자는 그대로, 키는 "<번호>"로 적는다
	std::string Describe(const InputState& _input)
	{
		std::string result;
		for (const KeyboardEvent& event : _input.keyboard)
		{
			if (const auto* character = std::get_if<CharacterEvent>(&event))
				AppendUtf8(result, character->codepoint);
			else
				result += "<" + std::to_string(static_cast<int>(std::get<KeyEvent>(event).key)) + ">";
		}
		return result;
	}
}

TEST(LiminalKeyboard, CharactersAndKeysKeepOrder)
{
	TestWindow test;
	test.SendText(U'a');
	test.SendKey(Liminal::Key::Left);
	test.SendText(U'한');
	test.SendKey(Liminal::Key::F5);                                              // 쓰지 않는 키
	test.SendKey(Liminal::Key::Backspace, Liminal::Mod::None, true);             // 입력기가 조합을 지우는 데 썼다
	test.SendKey(Liminal::Key::Backspace);
	test.SendKey(Liminal::Key::KP4, Liminal::Mod::NumLock);                      // 숫자 4는 글자로 따로 온다
	test.SendKey(Liminal::Key::KP4);
	CHECK(Describe(test.Frame()) == "a<0>한<6><0>");
}

TEST(LiminalKeyboard, ReadsModifiers)
{
	TestWindow test;
	test.SendKey(Liminal::Key::C, Liminal::Mod::Control | Liminal::Mod::CapsLock);
	const InputState& input = test.Frame();
	REQUIRE(input.keyboard.size() == 1);
	const KeyEvent key = std::get<KeyEvent>(input.keyboard[0]);
	CHECK(key.key == Key::C && key.modifiers.ctrl && !key.modifiers.shift && !key.modifiers.alt);
}

TEST(LiminalKeyboard, CompositionCursorIsInBytes)
{
	TestWindow test;
	test.context.SetFocus(1);
	test.Compose("にほん", 2);
	CHECK(test.Frame().composition == "にほん");
	CHECK(test.context.GetInput().compositionCursor == 6);
	test.Compose("", 0);
	CHECK(test.Frame().composition.empty());
}

TEST(LiminalKeyboard, TextInputFollowsFocus)
{
	TestWindow test;
	test.Frame();
	test.platform.Update();
	CHECK(!test.window->IsTextInputActive());
	test.context.SetFocus(1);
	test.platform.Update();
	CHECK(test.window->IsTextInputActive());
	test.context.SetFocus(InvalidWidgetId);
	test.platform.Update();
	CHECK(!test.window->IsTextInputActive());
}

TEST(LiminalKeyboard, MovingFocusDropsComposition)
{
	TestWindow test;
	test.context.SetFocus(1);
	test.platform.Update();
	test.Compose("하", 1);
	test.platform.Update();
	test.context.BeginFrame(0.0f, { 200, 200 });
	CHECK(test.context.GetInput().composition == "하");
	test.context.EndFrame();

	test.context.SetFocus(2);
	test.platform.Update();
	CHECK(test.Frame().composition.empty());
}
