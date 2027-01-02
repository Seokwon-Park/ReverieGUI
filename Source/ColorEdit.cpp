#include "ReverieGUI/ColorEdit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>

#include "ReverieGUI/Popup.h"
#include "WidgetStyle.h"

namespace Reverie
{
	namespace
	{
		constexpr float PadSize = 160.0f;
		constexpr float HueWidth = 18.0f;
		constexpr float SwatchWidth = 28.0f;

		// 모두 0~1
		struct Hsv
		{
			float hue = 0.0f;
			float saturation = 0.0f;
			float value = 0.0f;
		};

		// 회색은 색상이, 검은색은 채도까지 정해지지 않는다. 그럴 때는 _hsv에 있던 것을 그대로 둔다.
		void UpdateHsv(Hsv& _hsv, std::span<const float, 3> _rgb)
		{
			const float r = std::clamp(_rgb[0], 0.0f, 1.0f);
			const float g = std::clamp(_rgb[1], 0.0f, 1.0f);
			const float b = std::clamp(_rgb[2], 0.0f, 1.0f);
			const float high = std::max({ r, g, b });
			const float range = high - std::min({ r, g, b });

			_hsv.value = high;
			if (high > 0.0f)
				_hsv.saturation = range / high;
			if (range > 0.0f)
			{
				const float sector = high == r ? (g - b) / range : high == g ? (b - r) / range + 2.0f : (r - g) / range + 4.0f;
				_hsv.hue = (sector < 0.0f ? sector + 6.0f : sector) / 6.0f;
			}
		}

		std::array<float, 3> ToRgb(const Hsv& _hsv)
		{
			// 채널마다 색상환에서 1/3씩 떨어진 곳을 꼭대기로 하는 같은 모양의 곡선이다
			const auto channel = [&](float _sector)
			{
				const float position = std::fmod(_hsv.hue * 6.0f + _sector, 6.0f);
				const float strength = std::clamp(std::abs(position - 3.0f) - 1.0f, 0.0f, 1.0f);
				return _hsv.value * (1.0f - _hsv.saturation * (1.0f - strength));
			};
			return { channel(0.0f), channel(4.0f), channel(2.0f) };
		}

		Color ToColor(const std::array<float, 3>& _rgb) { return Color::FromFloats(_rgb[0], _rgb[1], _rgb[2]); }

		// 누르거나 끄는 동안 상자 안에서의 위치. 0~1이고 밖으로 나가면 가장자리에 멈춘다.
		std::optional<Vec2> DragInside(Context& _context, WidgetId _id)
		{
			(void)_context.ControlBehavior(_id);
			const std::optional<LayoutRect> last = _context.GetLayoutRect(_id);
			const InputState& input = _context.GetInput();
			if (!last || last->rect.IsEmpty() || _context.GetActiveId() != _id)
				return std::nullopt;
			if (!input.IsPressed(MouseButton::Left) && input.mouseDelta.x == 0.0f && input.mouseDelta.y == 0.0f)
				return std::nullopt;
			return Vec2{ std::clamp((input.mousePosition.x - last->rect.x) / last->rect.w, 0.0f, 1.0f), std::clamp((input.mousePosition.y - last->rect.y) / last->rect.h, 0.0f, 1.0f) };
		}

		// 방향키 하나로 움직이는 거리. 상자의 1%이고, Shift와 함께 누르면 10%다.
		float TakeStep(Context& _context, WidgetId _id, Key _less, Key _more)
		{
			for (const auto& [key, step] : { std::pair{ _less, -0.01f }, std::pair{ _more, 0.01f } })
			{
				if (const std::optional<KeyModifiers> modifiers = _context.TakeKey(_id, key))
					return modifiers->shift ? step * 10.0f : step;
			}
			return 0.0f;
		}

		// 어떤 색 위에서도 보이도록 흰 테두리를 검은 테두리로 감싼다
		void DrawMarker(DrawList& _draw, const Rect& _rect)
		{
			_draw.AddRect(Expand(_rect, _draw.GetPixelGrid().SnapLength(1.0f)), Black);
			_draw.AddRect(_rect, White);
		}

		void DrawPad(DrawList& _draw, const Rect& _rect, const Hsv& _hsv)
		{
			// 가로로 흰색에서 순색까지 칠하고, 그 위를 아래로 갈수록 검게 덮는다
			const Color pure = ToColor(ToRgb({ _hsv.hue, 1.0f, 1.0f }));
			_draw.AddRectGradient(_rect, White, pure, Direction::Row);
			_draw.AddRectGradient(_rect, Transparent, Black, Direction::Column);

			_draw.PushClipRect(_rect);
			const float x = _draw.GetPixelGrid().Snap(_rect.x + _hsv.saturation * _rect.w);
			const float y = _draw.GetPixelGrid().Snap(_rect.y + (1.0f - _hsv.value) * _rect.h);
			DrawMarker(_draw, { x - 4.0f, y - 4.0f, 8.0f, 8.0f });
			_draw.PopClipRect();
		}

		void DrawHueBar(DrawList& _draw, const Rect& _rect, float _hue)
		{
			// 순색은 색상환의 1/6마다 꺾이므로 그 사이만 이으면 정확하다
			constexpr int Sectors = 6;
			const PixelGrid& pixels = _draw.GetPixelGrid();
			for (int i = 0; i < Sectors; ++i)
			{
				const float top = pixels.Snap(_rect.h * static_cast<float>(i) / Sectors);
				const float bottom = pixels.Snap(_rect.h * static_cast<float>(i + 1) / Sectors);
				const Color from = ToColor(ToRgb({ static_cast<float>(i) / Sectors, 1.0f, 1.0f }));
				const Color to = ToColor(ToRgb({ static_cast<float>((i + 1) % Sectors) / Sectors, 1.0f, 1.0f }));
				_draw.AddRectGradient({ _rect.x, _rect.y + top, _rect.w, bottom - top }, from, to, Direction::Column);
			}

			_draw.PushClipRect(_rect);
			const float outline = pixels.SnapLength(1.0f);
			DrawMarker(_draw, { _rect.x + outline, pixels.Snap(_rect.y + _hue * _rect.h) - 2.0f, _rect.w - outline * 2.0f, 4.0f });
			_draw.PopClipRect();
		}

		// 열려 있는 상자의 내용
		bool PickColor(Context& _context, Hsv& _hsv)
		{
			const WidgetId padId = _context.GetId("##Pad");
			const WidgetId hueId = _context.GetId("##Hue");
			const std::optional<Vec2> pad = DragInside(_context, padId);
			const Vec2 padStep = { TakeStep(_context, padId, Key::Left, Key::Right), TakeStep(_context, padId, Key::Up, Key::Down) };
			const std::optional<Vec2> hue = DragInside(_context, hueId);
			const float hueStep = TakeStep(_context, hueId, Key::Up, Key::Down);
			if (pad)
			{
				_hsv.saturation = pad->x;
				_hsv.value = 1.0f - pad->y;
			}
			if (hue)
				_hsv.hue = hue->y;
			_hsv.saturation = std::clamp(_hsv.saturation + padStep.x, 0.0f, 1.0f);
			_hsv.value = std::clamp(_hsv.value - padStep.y, 0.0f, 1.0f);
			_hsv.hue = std::clamp(_hsv.hue + hueStep, 0.0f, 1.0f);

			const BoxScope row(_context, { .gap = _context.GetTheme().gap });
			{
				const BoxScope box(_context, { .width = Size::Fixed(PadSize), .height = Size::Fixed(PadSize) }, padId);
				_context.SetBoxDrawing([hsv = _hsv](DrawList& _draw, const Rect& _rect) { DrawPad(_draw, _rect, hsv); });
			}
			{
				const BoxScope box(_context, { .width = Size::Fixed(HueWidth), .height = Size::Fixed(PadSize) }, hueId);
				_context.SetBoxDrawing([value = _hsv.hue](DrawList& _draw, const Rect& _rect) { DrawHueBar(_draw, _rect, value); });
			}
			return pad || hue || padStep != Vec2{} || hueStep != 0.0f;
		}
	}

	bool ColorEdit(Context& _context, std::string_view _label, std::span<float, 3> _rgb, const ColorEditDesc& _desc)
	{
		constexpr std::string_view PopupName = "##Popup";
		constexpr std::string_view Names[3] = { "##R", "##G", "##B" };

		const Theme& theme = _context.GetTheme();
		bool changed = false;

		const BoxScope row(_context, { .width = _desc.width, .gap = theme.gap, .alignY = Align::Center });
		AddFieldLabel(_context, _label);
		_context.PushId(_label);

		// 칸에 바로 보이도록 상자를 먼저 처리한다
		if (const PopupScope popup(_context, PopupName, { .padding = Padding::All(theme.gap) }); popup)
		{
			Context::PickedColor& picked = _context.pickedColor;
			const WidgetId id = _context.GetId(PopupName);
			const std::array<float, 3> current = { _rgb[0], _rgb[1], _rgb[2] };
			Hsv hsv = picked.id == id ? Hsv{ picked.hue, picked.saturation, picked.value } : Hsv{};

			// 앱이 색을 바이트로 줄여 저장해도 같은 색으로 본다. 다시 계산하면 끄는 동안 색상이 조금씩 어긋난다.
			const auto isSame = [](float _a, float _b) { return std::abs(_a - _b) < 1.0f / 255.0f; };
			if (picked.id != id || !std::ranges::equal(picked.rgb, current, isSame))
				UpdateHsv(hsv, _rgb);

			if (PickColor(_context, hsv))
			{
				const std::array<float, 3> next = ToRgb(hsv);
				changed = next != current || _desc.mixed;
				std::ranges::copy(next, _rgb.begin());
			}
			picked = { id, { _rgb[0], _rgb[1], _rgb[2] }, hsv.hue, hsv.saturation, hsv.value };
		}

		for (int i = 0; i < 3; ++i)
			changed |= DragFloat(_context, Names[i], _rgb[static_cast<std::size_t>(i)], { .speed = 0.01f, .min = 0.0f, .max = 1.0f, .mixed = _desc.mixed && !changed });

		const WidgetId swatchId = _context.GetId("##Swatch");
		const WidgetId popupId = _context.GetId(PopupName);
		if (_context.ControlBehavior(swatchId).clicked)
			_context.OpenPopup(popupId, _context.GetLayoutRect(swatchId).value_or(LayoutRect{}).rect);
		{
			const bool mixed = _desc.mixed && !changed;
			const BoxScope swatch(_context,
			{
				.width = Size::Fixed(SwatchWidth),
				.height = Size::Fixed(GetControlHeight(_context)),
				.alignX = Align::Center,
				.alignY = Align::Center,
				.style = { .background = mixed ? theme.field : Color::FromFloats(_rgb[0], _rgb[1], _rgb[2]), .border = _context.IsPopupOpen(popupId) ? theme.accent : theme.border, .borderThickness = theme.borderThickness, .rounding = theme.rounding },
			}, swatchId);
			if (mixed)
				Text(_context, MixedText, theme.textDim);
		}
		_context.PopId();
		return changed;
	}
}
