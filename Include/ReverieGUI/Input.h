#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "ReverieGUI/Types.h"

namespace Reverie
{
	// 위젯이 바라는 마우스 커서의 모양. 백엔드가 운영체제의 커서로 바꾼다.
	enum class MouseCursor : std::uint8_t
	{
		Arrow,
		Text,
		ResizeHorizontal,
		ResizeVertical,
		ResizeDiagonalDown,   // 왼쪽 위와 오른쪽 아래를 잇는 화살표
		ResizeDiagonalUp      // 왼쪽 아래와 오른쪽 위를 잇는 화살표
	};

	enum class MouseButton : std::uint8_t
	{
		Left,
		Right,
		Middle,
		Count
	};

	inline constexpr std::size_t MouseButtonCount = static_cast<std::size_t>(MouseButton::Count);

	// 위젯과 단축키가 쓰는 키. 입력한 글자는 키가 아니라 Context::AddCharacter로 들어온다.
	// 이름은 Shortcut.h의 KeyNames에 같은 순서로 있다.
	enum class Key : std::uint8_t
	{
		Left, Right, Up, Down, Home, End, PageUp, PageDown,
		Insert, Backspace, Delete, Enter, Escape, Tab, Space,
		A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
		D0, D1, D2, D3, D4, D5, D6, D7, D8, D9,
		F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
		Minus, Equal, LeftBracket, RightBracket, Backslash, Semicolon, Apostrophe, Grave, Comma, Period, Slash,    // 미국 배열의 자리
		Count
	};

	struct KeyModifiers
	{
		bool ctrl = false;
		bool shift = false;
		bool alt = false;

		[[nodiscard]] constexpr bool operator==(const KeyModifiers&) const = default;
	};

	// ---------------------------------------------------------------- 이벤트

	// 백엔드가 Context::Add...로 넣는 것. 들어온 순서대로 쌓였다가 BeginFrame에서 처리된다.
	struct MousePositionEvent { Vec2 position; };
	struct MouseLeaveEvent {};
	struct MouseButtonEvent { MouseButton button; bool down; KeyModifiers modifiers; };
	struct MouseCancelEvent {};
	struct MouseWheelEvent { float steps; };
	struct KeyEvent { Key key; KeyModifiers modifiers; bool repeated = false; };    // repeated면 누르고 있어서 반복된 것이다
	struct CharacterEvent { char32_t codepoint; };
	struct CompositionEvent { std::string text; std::size_t cursor; };
	struct WindowFocusEvent { bool focused; };

	using InputEvent = std::variant<MousePositionEvent, MouseLeaveEvent, MouseButtonEvent, MouseCancelEvent, MouseWheelEvent,
		KeyEvent, CharacterEvent, CompositionEvent, WindowFocusEvent>;

	// 키와 글자는 섞인 순서가 중요하므로 따로 모으지 않는다. "ab" 왼쪽 "c"는 "acb"다.
	using KeyboardEvent = std::variant<KeyEvent, CharacterEvent>;

	// ---------------------------------------------------------------- 이번 프레임의 상태

	struct InputState
	{
		Vec2 mousePosition;
		Vec2 mouseDelta;            // 이번 프레임에 움직인 거리. 창에 막 들어온 프레임은 0
		Vec2 dragDelta;             // 왼쪽 버튼으로 이번 프레임에 끈 거리. 손떨림과 구별하려고 3픽셀을 넘을 때부터 한꺼번에 센다
		float mouseWheel = 0.0f;    // 이번 프레임에 굴린 휠. 위로 굴리면 양수다. 쓴 위젯이 0으로 만든다
		bool mouseInside = false;   // false면 마우스가 창 밖에 있고 mousePosition은 뜻이 없다

		std::array<bool, MouseButtonCount> mouseDown = {};       // 눌려 있는 중
		std::array<bool, MouseButtonCount> mousePressed = {};    // 이번 프레임에 눌림
		std::array<bool, MouseButtonCount> mouseReleased = {};   // 이번 프레임에 뗌

		int          mouseClickCount = 0;   // 왼쪽 버튼을 같은 곳에서 연달아 누른 횟수. 2면 더블클릭
		KeyModifiers mouseModifiers;        // 마지막으로 버튼을 누르거나 뗄 때 눌려 있던 키

		std::vector<KeyboardEvent> keyboard;    // 이번 프레임에 들어온 순서대로

		// 한글처럼 여러 번 눌러 만드는 글자의 아직 끝나지 않은 부분. 끝나면 keyboard에 글자로 들어온다.
		std::string composition;
		std::size_t compositionCursor = 0;      // composition 안에서 커서의 바이트 위치

		bool windowFocused = true;

		[[nodiscard]] bool IsDown(MouseButton _button) const { return mouseDown[static_cast<std::size_t>(_button)]; }
		[[nodiscard]] bool IsPressed(MouseButton _button) const { return mousePressed[static_cast<std::size_t>(_button)]; }
		[[nodiscard]] bool IsReleased(MouseButton _button) const { return mouseReleased[static_cast<std::size_t>(_button)]; }
	};
}
