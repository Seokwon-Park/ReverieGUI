#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <variant>

#include "ReverieGUI/Types.h"

namespace Reverie
{
	enum class MouseButton : std::uint8_t
	{
		Left,
		Right,
		Middle,
		Count
	};

	inline constexpr std::size_t MouseButtonCount = static_cast<std::size_t>(MouseButton::Count);

	// ---------------------------------------------------------------- 이벤트

	// 백엔드가 Context::Add...로 넣는 것. 들어온 순서대로 쌓였다가 BeginFrame에서 처리된다.
	struct MousePositionEvent { Vec2 position; };
	struct MouseLeaveEvent {};
	struct MouseButtonEvent { MouseButton button; bool down; };
	struct MouseCancelEvent {};

	using InputEvent = std::variant<MousePositionEvent, MouseLeaveEvent, MouseButtonEvent, MouseCancelEvent>;

	// ---------------------------------------------------------------- 이번 프레임의 상태

	struct InputState
	{
		Vec2 mousePosition;
		Vec2 mouseDelta;            // 이번 프레임에 움직인 거리. 창에 막 들어온 프레임은 0
		bool mouseInside = false;   // false면 마우스가 창 밖에 있고 mousePosition은 뜻이 없다

		std::array<bool, MouseButtonCount> mouseDown = {};       // 눌려 있는 중
		std::array<bool, MouseButtonCount> mousePressed = {};    // 이번 프레임에 눌림
		std::array<bool, MouseButtonCount> mouseReleased = {};   // 이번 프레임에 뗌

		[[nodiscard]] bool IsDown(MouseButton _button) const { return mouseDown[static_cast<std::size_t>(_button)]; }
		[[nodiscard]] bool IsPressed(MouseButton _button) const { return mousePressed[static_cast<std::size_t>(_button)]; }
		[[nodiscard]] bool IsReleased(MouseButton _button) const { return mouseReleased[static_cast<std::size_t>(_button)]; }
	};
}
