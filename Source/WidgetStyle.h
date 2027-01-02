#pragma once
#include <cmath>
#include <string_view>

#include "ReverieGUI/Context.h"
#include "ReverieGUI/Widgets.h"

// 위젯의 .cpp들이 함께 쓰는 모양 규칙. 라이브러리 안에서만 쓴다.
namespace Reverie
{
	inline constexpr std::string_view MixedText = "\xE2\x80\x94";    // —. 한 칸이 대신하는 값들이 서로 다를 때

	// 불투명도는 _from을 따른다
	inline Color Mix(Color _from, Color _to, float _amount)
	{
		const auto channel = [&](std::uint8_t _a, std::uint8_t _b) { return static_cast<std::uint8_t>(static_cast<float>(_a) + (static_cast<float>(_b) - static_cast<float>(_a)) * _amount); };
		return Color::FromBytes(channel(_from.R(), _to.R()), channel(_from.G(), _to.G()), channel(_from.B(), _to.B()), _from.A());
	}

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

	inline Rect Expand(const Rect& _rect, float _amount)
	{
		return { _rect.x - _amount, _rect.y - _amount, _rect.w + _amount * 2.0f, _rect.h + _amount * 2.0f };
	}

	// 창을 끌어서 옮기는 곳. 탭으로 겹쳐 있으면 그 창의 탭이다
	inline WidgetId GetTitleId(WidgetId _window) { return HashId("##Title", _window); }

	// 창의 테두리를 따라 위쪽 모서리만 둥글다
	inline void DrawTitleBackground(DrawList& _draw, const Rect& _rect, Color _color, float _rounding, bool _roundRight)
	{
		const PixelGrid& pixels = _draw.GetPixelGrid();
		const float half = pixels.SnapDown(_rect.h * 0.5f);
		_draw.AddRectFilled(_rect, _color, _rounding);
		_draw.AddRectFilled({ _rect.x, _rect.y + half, _rect.w, _rect.h - half }, _color);
		if (!_roundRight)
		{
			const float left = pixels.SnapDown(_rect.w * 0.5f);
			_draw.AddRectFilled({ _rect.x + left, _rect.y, _rect.w - left, half }, _color);
		}
	}

	// 모든 창 위에 뜨는 상자
	inline BoxStyle GetPopupStyle(const Theme& _theme)
	{
		return { .background = _theme.panel, .border = _theme.border, .borderThickness = _theme.borderThickness, .rounding = _theme.rounding };
	}

	// 글자가 있는 위젯은 모두 높이가 같다
	inline float GetControlHeight(const Context& _context)
	{
		const Font* font = _context.GetDefaultFont();
		return (font != nullptr ? font->GetHeight() : 0.0f) + _context.GetPixelGrid().SnapLength(_context.GetTheme().paddingY) * 2.0f;
	}

	// 목록의 줄은 위젯보다 낮아서 더 많이 보인다
	inline Padding GetRowPadding(const Theme& _theme) { return Padding::Symmetric(_theme.paddingX, _theme.paddingY * 0.5f); }

	inline float GetRowHeight(const Context& _context)
	{
		const Font* font = _context.GetDefaultFont();
		return (font != nullptr ? font->GetHeight() : 0.0f) + _context.GetPixelGrid().SnapLength(GetRowPadding(_context.GetTheme()).top) * 2.0f;
	}

	// 가운데에 그리는 삼각형. Row면 오른쪽, Column이면 아래를 가리키고 _reversed면 그 반대다. 글꼴에 없을 수 있어서 직접 그린다
	inline void DrawArrow(DrawList& _draw, const Rect& _rect, Direction _direction, Color _color, bool _reversed = false)
	{
		// 화면 픽셀 한 줄씩 쌓는다
		const PixelGrid& pixels = _draw.GetPixelGrid();
		const Rect rect = pixels.ToPixels(_rect);
		const int length = static_cast<int>(pixels.ToPixelLength(4.0f));
		const bool isRow = _direction == Direction::Row;
		const float x = std::floor(rect.x + (rect.w - static_cast<float>(isRow ? length : 0)) * 0.5f);
		const float y = std::floor(rect.y + (rect.h - static_cast<float>(isRow ? 0 : length)) * 0.5f);
		for (int i = 0; i < length; ++i)
		{
			const float half = static_cast<float>(_reversed ? i + 1 : length - i);
			const float offset = static_cast<float>(i);
			_draw.AddRectFilled(pixels.FromPixels(isRow ? Rect{ x + offset, y - half, 1.0f, half * 2.0f } : Rect{ x - half, y + offset, half * 2.0f, 1.0f }), _color);
		}
	}

	// 가운데에 그리는 체크 표시. 배율이 100%면 폭은 9, 높이는 8이다
	inline void DrawCheck(DrawList& _draw, const Rect& _rect, Color _color)
	{
		const PixelGrid& pixels = _draw.GetPixelGrid();
		const Rect rect = pixels.ToPixels(_rect);
		const int corner = static_cast<int>(pixels.ToPixelLength(3.0f));    // 짧은 획이 끝나고 긴 획이 시작하는 칸. 획의 두께이기도 하다
		const int rise = static_cast<int>(pixels.ToPixelLength(5.0f));      // 긴 획이 올라가는 높이
		const int width = corner + rise + 1;
		const float x = std::floor(rect.x + (rect.w - static_cast<float>(width)) * 0.5f);
		const float y = std::floor(rect.y + (rect.h - static_cast<float>(rise + corner)) * 0.5f);
		for (int i = 0; i < width; ++i)
		{
			const int fromCorner = i < corner ? corner - i : i - corner;
			_draw.AddRectFilled(pixels.FromPixels({ x + static_cast<float>(i), y + static_cast<float>(rise - fromCorner), 1.0f, static_cast<float>(corner) }), _color);
		}
	}

	inline void AddButton(Context& _context, WidgetId _id, std::string_view _label, Size _width, const ButtonState& _state, Color _border)
	{
		const Theme& theme = _context.GetTheme();
		const BoxScope box(_context,
		{
			.width = _width,
			.padding = Padding::Symmetric(theme.paddingX, theme.paddingY),
			.alignX = Align::Center,
			.alignY = Align::Center,
			.style = { .background = GetButtonColor(theme, _state), .border = _border, .borderThickness = theme.borderThickness, .rounding = theme.rounding, .clip = true },
		}, _id);
		Text(_context, GetVisiblePart(_label));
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
