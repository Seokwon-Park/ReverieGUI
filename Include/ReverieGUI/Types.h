#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

#include <DaydreamMath/DaydreamMath.h>

// (std::min), (std::max)의 괄호: NOMINMAX 없이 Windows.h를 먼저 include한 코드에서도 컴파일되게 한다

namespace Reverie
{
	// ---------------------------------------------------------------- Vec2

	// 엔진과 같은 타입이라 변환 없이 주고받는다
	using Vec2 = Daydream::Vector2;
	using Vec3 = Daydream::Vector3;

	// ---------------------------------------------------------------- Rect

	// 왼쪽 위가 원점이고 y는 아래로 커진다
	struct Rect
	{
		float x = 0.0f;
		float y = 0.0f;
		float w = 0.0f;
		float h = 0.0f;

		[[nodiscard]] constexpr bool operator==(const Rect&) const = default;

		[[nodiscard]] constexpr float Right() const { return x + w; }
		[[nodiscard]] constexpr float Bottom() const { return y + h; }
		[[nodiscard]] constexpr bool  IsEmpty() const { return w <= 0.0f || h <= 0.0f; }

		// 왼쪽/위 경계는 포함하고 오른쪽/아래 경계는 뺀다.
		// 맞닿은 두 사각형의 경계를 눌러도 하나만 반응한다.
		[[nodiscard]] constexpr bool Contains(Vec2 _point) const
		{
			return _point.x >= x && _point.y >= y && _point.x < Right() && _point.y < Bottom();
		}

		// 겹치지 않으면 IsEmpty()인 사각형을 돌려준다
		[[nodiscard]] constexpr Rect Intersect(const Rect& _other) const
		{
			const float left   = (std::max)(x, _other.x);
			const float top    = (std::max)(y, _other.y);
			const float right  = (std::min)(Right(), _other.Right());
			const float bottom = (std::min)(Bottom(), _other.Bottom());
			return { left, top, (std::max)(0.0f, right - left), (std::max)(0.0f, bottom - top) };
		}
	};

	// ---------------------------------------------------------------- PixelGrid

	// 위젯과 앱은 화면 배율이 100%일 때의 픽셀을 단위로 쓴다. 이것이 그 단위를 실제 화면 픽셀과 잇는다.
	// 배율이 150%면 단위 2가 화면의 3픽셀이다. 배율이 1이면 둘이 같다.
	struct PixelGrid
	{
		float scale = 1.0f;    // 화면 픽셀 / 단위

		[[nodiscard]] constexpr bool operator==(const PixelGrid&) const = default;

		// 가장 가까운 픽셀의 경계로 옮긴다. 위치에 쓴다
		[[nodiscard]] float Snap(float _value) const { return std::round(_value * scale) / scale; }
		[[nodiscard]] float SnapDown(float _value) const { return std::floor(ToPixel(_value)) / scale; }

		// 픽셀 수가 정수가 되게 한다. 두께, 간격, 크기에 쓴다. 놓인 자리에 따라 선의 굵기가 달라지지 않는다
		[[nodiscard]] float SnapLength(float _length) const { return ToPixelLength(_length) / scale; }

		// 가는 선이 갑자기 두 배로 굵어지지 않도록 딱 절반이면 내리고, 있던 것이 사라지지는 않게 한다.
		// 배율이 1이면 앱이 준 값을 그대로 쓴다
		[[nodiscard]] float ToPixelLength(float _length) const
		{
			if (scale == 1.0f || _length <= 0.0f)
				return _length * scale;
			return (std::max)(1.0f, std::ceil(_length * scale - 0.5f));
		}

		// 픽셀에 맞춰 둔 값은 단위로 나눴다가 되돌려도 정확히 정수가 된다
		[[nodiscard]] float ToPixel(float _value) const
		{
			const float value = _value * scale;
			const float nearest = std::round(value);
			return scale != 1.0f && std::abs(value - nearest) < 0.01f ? nearest : value;
		}

		[[nodiscard]] Rect ToPixels(const Rect& _rect) const
		{
			if (scale == 1.0f)
				return _rect;
			const float left = ToPixel(_rect.x);
			const float top = ToPixel(_rect.y);
			return { left, top, ToPixel(_rect.Right()) - left, ToPixel(_rect.Bottom()) - top };
		}

		[[nodiscard]] constexpr Rect FromPixels(const Rect& _rect) const { return { _rect.x / scale, _rect.y / scale, _rect.w / scale, _rect.h / scale }; }
	};

	// ---------------------------------------------------------------- Color

	// 정점에 그대로 넣는 색. 메모리 순서가 R, G, B, A라서 R8G8B8A8_UNORM과 맞는다.
	struct Color
	{
		std::uint32_t rgba = 0xFFFFFFFFu;   // 기본값은 불투명 흰색

		[[nodiscard]] constexpr bool operator==(const Color&) const = default;

		[[nodiscard]] static constexpr Color FromBytes(std::uint8_t _r, std::uint8_t _g, std::uint8_t _b, std::uint8_t _a = 255)
		{
			return { std::uint32_t(_r) | (std::uint32_t(_g) << 8) | (std::uint32_t(_b) << 16) | (std::uint32_t(_a) << 24) };
		}

		// 0~1 범위. 벗어난 값은 잘라낸다.
		[[nodiscard]] static constexpr Color FromFloats(float _r, float _g, float _b, float _a = 1.0f)
		{
			return FromBytes(ToByte(_r), ToByte(_g), ToByte(_b), ToByte(_a));
		}

		[[nodiscard]] constexpr std::uint8_t R() const { return static_cast<std::uint8_t>(rgba); }
		[[nodiscard]] constexpr std::uint8_t G() const { return static_cast<std::uint8_t>(rgba >> 8); }
		[[nodiscard]] constexpr std::uint8_t B() const { return static_cast<std::uint8_t>(rgba >> 16); }
		[[nodiscard]] constexpr std::uint8_t A() const { return static_cast<std::uint8_t>(rgba >> 24); }

	private:
		[[nodiscard]] static constexpr std::uint8_t ToByte(float _value)
		{
			return static_cast<std::uint8_t>(std::clamp(_value, 0.0f, 1.0f) * 255.0f + 0.5f);
		}
	};

	inline constexpr Color White = Color::FromBytes(255, 255, 255);
	inline constexpr Color Black = Color::FromBytes(0, 0, 0);
	inline constexpr Color Transparent = Color::FromBytes(0, 0, 0, 0);
}
