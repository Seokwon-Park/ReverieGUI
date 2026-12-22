#pragma once
#include "ReverieGUI/Context.h"
#include "ReverieGUI/Widgets.h"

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

	// 끄는 위젯은 밖으로 나가도 계속 움직이므로 눌린 색을 유지한다
	inline Color GetFieldColor(const Theme& _theme, const ButtonState& _state)
	{
		if (_state.held)
			return _theme.fieldHeld;
		return _state.hovered ? _theme.fieldHovered : _theme.field;
	}

	// 글자가 있는 위젯은 모두 높이가 같다
	inline float GetControlHeight(const Context& _context)
	{
		const Font* font = _context.GetDefaultFont();
		return (font != nullptr ? font->GetHeight() : 0.0f) + _context.GetTheme().paddingY * 2.0f;
	}

	// [라벨 | 칸]으로 그리는 위젯의 라벨
	inline void AddFieldLabel(Context& _context, std::string_view _label)
	{
		const std::string_view visible = GetVisiblePart(_label);
		if (visible.empty())
			return;
		const BoxScope box(_context, { .width = Size::Fixed(_context.GetTheme().labelWidth), .style = { .clip = true } });
		Text(_context, visible);
	}
}
