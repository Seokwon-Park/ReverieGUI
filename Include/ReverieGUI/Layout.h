#pragma once
#include <cstdint>

#include "ReverieGUI/Types.h"

namespace Reverie
{
	// 상자 한 축의 크기를 정하는 규칙
	struct Size
	{
		enum class Kind : std::uint8_t
		{
			Fit,     // 내용에 맞춘다
			Fixed,   // 정해진 픽셀
			Grow     // 형제들과 남은 공간을 나눈다
		};

		static constexpr float Unlimited = 1.0e9f;

		Kind  kind = Kind::Fit;
		float value = 0.0f;   // Fixed는 픽셀, Grow는 비율
		float min = 0.0f;
		float max = Unlimited;

		[[nodiscard]] static constexpr Size Fit(float _min = 0.0f, float _max = Unlimited) { return { Kind::Fit, 0.0f, _min, _max }; }
		[[nodiscard]] static constexpr Size Fixed(float _pixels) { return { Kind::Fixed, _pixels, _pixels, _pixels }; }

		// 비율이 같은 형제는 내용과 상관없이 같은 크기가 된다.
		// 내용보다 작아지지는 않는다. 더 줄어들어도 되면 BoxStyle::clip을 켠다.
		[[nodiscard]] static constexpr Size Grow(float _weight = 1.0f, float _min = 0.0f, float _max = Unlimited) { return { Kind::Grow, _weight, _min, _max }; }
	};

	struct Padding
	{
		float left = 0.0f;
		float top = 0.0f;
		float right = 0.0f;
		float bottom = 0.0f;

		[[nodiscard]] static constexpr Padding All(float _value) { return { _value, _value, _value, _value }; }
		[[nodiscard]] static constexpr Padding Symmetric(float _x, float _y) { return { _x, _y, _x, _y }; }
	};

	enum class Direction : std::uint8_t { Row, Column };
	enum class Align : std::uint8_t { Start, Center, End };

	struct BoxStyle
	{
		Color background = Transparent;
		Color border = Transparent;
		float borderThickness = 1.0f;   // 상자 안쪽으로 들어간다. 자식과 겹치지 않게 하려면 padding을 준다
		float rounding = 0.0f;
		bool  clip = false;             // 넘치는 자식을 자른다. Grow일 때 내용보다 작아질 수도 있게 된다
	};

	// 자식을 한 방향으로 늘어놓는 상자
	//   { .width = Size::Grow(), .direction = Direction::Column, .padding = Padding::All(8), .gap = 4 }
	struct BoxDesc
	{
		Size      width;
		Size      height;
		Direction direction = Direction::Row;
		Padding   padding;
		float     gap = 0.0f;                // 자식 사이 간격
		Align     alignX = Align::Start;     // 자식을 두는 쪽. direction과 상관없이 X는 가로, Y는 세로다
		Align     alignY = Align::Start;
		BoxStyle  style;
	};

	// 계산이 끝난 상자의 위치. 경계는 항상 정수 픽셀이다.
	struct LayoutRect
	{
		Rect rect;
		Rect visible;   // 클립에 잘리고 남은 부분. 전혀 안 보이면 비어 있다
		Vec2 content;   // 자식을 다 보이는 데 필요한 크기. 여백을 포함한다
	};
}
