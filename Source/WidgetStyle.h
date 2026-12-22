#pragma once
#include "ReverieGUI/Context.h"

// 위젯의 .cpp들이 함께 쓰는 모양 규칙. 라이브러리 안에서만 쓴다.
namespace Reverie
{
	// 누른 채 밖으로 나가면 떼도 클릭이 아니므로 눌린 색을 풀어 알려 준다
	inline Color GetButtonColor(const Theme& _theme, const ButtonState& _state)
	{
		if (_state.held && _state.hovered)
			return _theme.controlHeld;
		return _state.held || _state.hovered ? _theme.controlHovered : _theme.control;
	}

	// 글자가 있는 위젯은 모두 높이가 같다
	inline float GetControlHeight(const Context& _context)
	{
		const Font* font = _context.GetDefaultFont();
		return (font != nullptr ? font->GetHeight() : 0.0f) + _context.GetTheme().paddingY * 2.0f;
	}
}
