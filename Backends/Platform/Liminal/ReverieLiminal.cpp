#include "ReverieLiminal.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

#include <Liminal/Liminal.h>

#include "ReverieGUI/Context.h"
#include "ReverieGUI/Utf8.h"

namespace Reverie
{
	namespace
	{
		std::optional<MouseButton> ToButton(Liminal::MouseButton _button)
		{
			switch (_button)
			{
			case Liminal::MouseButton::Left: return MouseButton::Left;
			case Liminal::MouseButton::Right: return MouseButton::Right;
			case Liminal::MouseButton::Middle: return MouseButton::Middle;
			default: return std::nullopt;
			}
		}

		KeyModifiers ToModifiers(Liminal::Modifiers _modifiers)
		{
			return { (_modifiers & Liminal::Mod::Control) != 0, (_modifiers & Liminal::Mod::Shift) != 0, (_modifiers & Liminal::Mod::Alt) != 0 };
		}

		// Liminal의 키는 글자가 아니라 자리다. Ctrl+C 같은 단축키는 미국 배열(한글 두벌식도 같다)의 자리로 판정한다.
		std::optional<Key> ToKey(const Liminal::KeyData& _key)
		{
			// NumLock이 꺼져 있으면 숫자판은 방향키다
			if ((_key.mods & Liminal::Mod::NumLock) == 0)
			{
				switch (_key.key)
				{
				case Liminal::Key::KP4: return Key::Left;
				case Liminal::Key::KP6: return Key::Right;
				case Liminal::Key::KP8: return Key::Up;
				case Liminal::Key::KP2: return Key::Down;
				case Liminal::Key::KP7: return Key::Home;
				case Liminal::Key::KP1: return Key::End;
				case Liminal::Key::KPDecimal: return Key::Delete;
				default: break;
				}
			}

			switch (_key.key)
			{
			case Liminal::Key::Left: return Key::Left;
			case Liminal::Key::Right: return Key::Right;
			case Liminal::Key::Up: return Key::Up;
			case Liminal::Key::Down: return Key::Down;
			case Liminal::Key::Home: return Key::Home;
			case Liminal::Key::End: return Key::End;
			case Liminal::Key::Backspace: return Key::Backspace;
			case Liminal::Key::Delete: return Key::Delete;
			case Liminal::Key::Enter: case Liminal::Key::KPEnter: return Key::Enter;
			case Liminal::Key::Escape: return Key::Escape;
			case Liminal::Key::Tab: return Key::Tab;
			case Liminal::Key::A: return Key::A;
			case Liminal::Key::C: return Key::C;
			case Liminal::Key::V: return Key::V;
			case Liminal::Key::X: return Key::X;
			case Liminal::Key::Y: return Key::Y;
			case Liminal::Key::Z: return Key::Z;
			default: return std::nullopt;
			}
		}

		Liminal::CursorShape ToCursorShape(MouseCursor _cursor)
		{
			switch (_cursor)
			{
			case MouseCursor::Arrow: return Liminal::CursorShape::Arrow;
			case MouseCursor::Text: return Liminal::CursorShape::IBeam;
			case MouseCursor::ResizeHorizontal: return Liminal::CursorShape::ResizeEW;
			case MouseCursor::ResizeVertical: return Liminal::CursorShape::ResizeNS;
			case MouseCursor::ResizeDiagonalDown: return Liminal::CursorShape::ResizeNWSE;
			case MouseCursor::ResizeDiagonalUp: return Liminal::CursorShape::ResizeNESW;
			}
			return Liminal::CursorShape::Arrow;
		}
	}

	LiminalPlatform::LiminalPlatform(Context& _context, Liminal::Window& _window)
		: context(_context)
		, window(_window)
	{
		context.SetClipboard({ [] { return std::string(Liminal::GetClipboardText()); }, [](std::string_view _text) { Liminal::SetClipboardText(std::string(_text).c_str()); } });
	}

	LiminalPlatform::~LiminalPlatform()
	{
		context.SetClipboard({});
		window.StartTextInput();    // Liminal의 기본값
	}

	void LiminalPlatform::HandleEvent(const Liminal::Event& _event)
	{
		if (_event.window != window.GetID())
			return;

		switch (_event.type)
		{
		case Liminal::EventType::MouseMove:
		{
			// 논리 좌표로 바꾸며 생긴 소수점 오차를 없앤다
			const float scale = window.GetContentScale();
			context.AddMousePosition({ std::round(_event.motion.x * scale), std::round(_event.motion.y * scale) });
			break;
		}

		case Liminal::EventType::MouseEnter:
			mouseInside = true;
			break;

		case Liminal::EventType::MouseLeave:
			mouseInside = false;
			if (buttonsDown == 0)   // 끌고 있는 중에는 밖에서도 위치를 계속 받는다
				context.AddMouseLeave();
			break;

		case Liminal::EventType::MouseButtonDown: OnButton(_event, true); break;
		case Liminal::EventType::MouseButtonUp: OnButton(_event, false); break;
		case Liminal::EventType::MouseWheel: context.AddMouseWheel(_event.wheel.dy); break;

		case Liminal::EventType::KeyDown: OnKey(_event); break;
		case Liminal::EventType::TextInput: context.AddCharacter(_event.text.codepoint); break;
		case Liminal::EventType::TextComposition: OnComposition(_event); break;

		case Liminal::EventType::WindowFocus: context.AddWindowFocus(true); break;
		case Liminal::EventType::WindowBlur: context.AddWindowFocus(false); break;
		default: break;
		}
	}

	void LiminalPlatform::Update()
	{
		if (context.GetMouseCursor() != shownCursor)
		{
			shownCursor = context.GetMouseCursor();
			window.SetCursorShape(ToCursorShape(shownCursor));
		}
		UpdateTextInput();
	}

	void LiminalPlatform::OnButton(const Liminal::Event& _event, bool _down)
	{
		const std::optional<MouseButton> button = ToButton(_event.button.button);
		if (!button)
			return;

		const std::uint32_t before = buttonsDown;
		const std::uint32_t bit = 1u << static_cast<int>(*button);
		if (!_down && _event.button.canceled)
		{
			// 빼앗긴 것은 모든 버튼에 한꺼번에 일어난다. 나머지 버튼의 이벤트가 이어서 와도 한 번만 알린다.
			buttonsDown = 0;
			if (before != 0)
				context.AddMouseCancel();
		}
		else
		{
			buttonsDown = _down ? (before | bit) : (before & ~bit);
			context.AddMouseButton(*button, _down, ToModifiers(_event.button.mods));
		}

		if (before != 0 && buttonsDown == 0 && !mouseInside)
			context.AddMouseLeave();    // 창 밖에서 뗐다
	}

	void LiminalPlatform::OnKey(const Liminal::Event& _event)
	{
		if (_event.key.usedByIme)
			return;
		if (const std::optional<Key> key = ToKey(_event.key))
			context.AddKey(*key, ToModifiers(_event.key.mods));
	}

	// ---------------------------------------------------------------- 글자와 한글 조합

	void LiminalPlatform::OnComposition(const Liminal::Event& _event)
	{
		const std::string_view text = _event.text.utf8;
		if (!text.empty() && !composing)
			composingId = context.GetFocusId();
		composing = !text.empty();

		// Liminal의 커서는 글자 단위이고 Context는 바이트 단위다
		std::size_t offset = 0;
		for (std::int32_t i = 0; i < _event.text.cursor && offset < text.size(); ++i)
			(void)DecodeUtf8(text, offset);
		context.AddComposition(text, offset);
	}

	void LiminalPlatform::UpdateTextInput()
	{
		// 앱이 포커스를 옮겼으면 조합하던 글자가 다른 위젯에 들어가지 않게 버린다.
		// 마우스로 옮긴 것이면 누르기 전에 Liminal이 이미 확정했다.
		if (composing && context.GetFocusId() != composingId)
		{
			window.StopTextInput();
			context.AddComposition({}, 0);
			composing = false;
		}

		if (!context.WantsTextInput())
		{
			window.StopTextInput();
			return;
		}
		window.StartTextInput();

		// 한자 후보 창이 뜰 곳. Liminal은 논리 좌표를 받는다.
		const float scale = window.GetContentScale();
		const Rect& rect = context.GetCaretRect();
		const std::int32_t next[4] =
		{
			static_cast<std::int32_t>(std::floor(rect.x / scale)), static_cast<std::int32_t>(std::floor(rect.y / scale)),
			static_cast<std::int32_t>(std::ceil(rect.w / scale)), static_cast<std::int32_t>(std::ceil(rect.h / scale)),
		};
		if (!std::equal(std::begin(next), std::end(next), std::begin(caret)))
		{
			std::copy(std::begin(next), std::end(next), std::begin(caret));
			window.SetTextInputRect(next[0], next[1], next[2], next[3]);
		}
	}
}
