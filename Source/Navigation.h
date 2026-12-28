#pragma once
#include "ReverieGUI/Input.h"

// 라이브러리 안에서만 쓴다
namespace Reverie
{
	// 포커스를 옮기거나 포커스가 있는 위젯이 쓰는 키
	[[nodiscard]] constexpr bool IsNavigationKey(Key _key)
	{
		switch (_key)
		{
		case Key::Left: case Key::Right: case Key::Up: case Key::Down:
		case Key::Home: case Key::End: case Key::PageUp: case Key::PageDown:
		case Key::Enter: case Key::Space: case Key::Escape: case Key::Tab: case Key::F10:
			return true;
		default:
			return false;
		}
	}
}
