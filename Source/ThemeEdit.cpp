#include "ReverieGUI/ThemeEdit.h"

#include <algorithm>
#include <charconv>
#include <iterator>
#include <optional>

#include "ReverieGUI/ColorEdit.h"
#include "ReverieGUI/Context.h"
#include "ReverieGUI/Tree.h"
#include "ReverieGUI/Widgets.h"

namespace Reverie
{
	namespace
	{
		constexpr float AlphaWidth = 56.0f;

		constexpr ThemeField MakeColor(std::string_view _group, std::string_view _name, Color Theme::* _color, bool _hasAlpha = false)
		{
			return { .name = _name, .group = _group, .color = _color, .hasAlpha = _hasAlpha };
		}

		constexpr ThemeField MakeSize(std::string_view _group, std::string_view _name, float Theme::* _size, float _max, int _decimals = 0)
		{
			return { .name = _name, .group = _group, .size = _size, .max = _max, .decimals = _decimals };
		}

		// 코드로 옮기기 쉽도록 멤버의 이름을 그대로 보인다
		#define RV_MEMBER(name) #name, &Theme::name
		constexpr ThemeField Fields[] =
		{
			MakeColor("Surfaces", RV_MEMBER(background)),
			MakeColor("Surfaces", RV_MEMBER(panel)),
			MakeColor("Surfaces", RV_MEMBER(border)),
			MakeColor("Surfaces", RV_MEMBER(modalDim), true),

			MakeColor("Text and selection", RV_MEMBER(text)),
			MakeColor("Text and selection", RV_MEMBER(textDim)),
			MakeColor("Text and selection", RV_MEMBER(accent)),
			MakeColor("Text and selection", RV_MEMBER(selection)),
			MakeColor("Text and selection", RV_MEMBER(rowHovered)),

			MakeColor("Buttons and fields", RV_MEMBER(control)),
			MakeColor("Buttons and fields", RV_MEMBER(controlHovered)),
			MakeColor("Buttons and fields", RV_MEMBER(controlHeld)),
			MakeColor("Buttons and fields", RV_MEMBER(field)),
			MakeColor("Buttons and fields", RV_MEMBER(fieldHovered)),
			MakeColor("Buttons and fields", RV_MEMBER(fieldHeld)),

			MakeColor("Titles", RV_MEMBER(titleBar)),
			MakeColor("Titles", RV_MEMBER(titleBarActive)),
			MakeColor("Titles", RV_MEMBER(header)),

			MakeSize("Shape", RV_MEMBER(rounding), 16),
			MakeSize("Shape", RV_MEMBER(rowRounding), 16),
			MakeSize("Shape", RV_MEMBER(borderThickness), 4),
			MakeSize("Shape", RV_MEMBER(disabledOpacity), 1, 2),

			MakeSize("Spacing", RV_MEMBER(paddingX), 20),
			MakeSize("Spacing", RV_MEMBER(paddingY), 20),
			MakeSize("Spacing", RV_MEMBER(gap), 20),
			MakeSize("Spacing", RV_MEMBER(labelWidth), 240),
			MakeSize("Spacing", RV_MEMBER(indent), 40),

			MakeSize("Sliders and bars", RV_MEMBER(sliderTrackHeight), 24),
			MakeSize("Sliders and bars", RV_MEMBER(sliderHandleWidth), 24),
			MakeSize("Sliders and bars", RV_MEMBER(sliderHandleHeight), 32),
			MakeSize("Sliders and bars", RV_MEMBER(scrollbarWidth), 24),
			MakeSize("Sliders and bars", RV_MEMBER(splitterSize), 16),
			MakeSize("Sliders and bars", RV_MEMBER(splitterGrabSize), 16),

			MakeSize("Modal windows", RV_MEMBER(modalPadding), 40),
			MakeSize("Modal windows", RV_MEMBER(modalGap), 40),
			MakeSize("Modal windows", RV_MEMBER(modalButtonWidth), 200),

			MakeSize("Delays", RV_MEMBER(tooltipDelay), 2, 2),
			MakeSize("Delays", RV_MEMBER(submenuDelay), 2, 2),
		};
		#undef RV_MEMBER

		static_assert(sizeof(Color) == 4 && sizeof(float) == 4 && std::size(Fields) * 4 == sizeof(Theme), "Theme에 값을 더하거나 뺐으면 Fields도 고친다");

		bool IsSame(const ThemeField& _field, const Theme& _a, const Theme& _b)
		{
			return _field.color != nullptr ? _a.*_field.color == _b.*_field.color : _a.*_field.size == _b.*_field.size;
		}

		void Copy(const ThemeField& _field, const Theme& _from, Theme& _to)
		{
			if (_field.color != nullptr)
				_to.*_field.color = _from.*_field.color;
			else
				_to.*_field.size = _from.*_field.size;
		}

		template<typename T>
		void AppendNumber(std::string& _text, T _value)
		{
			char buffer[64];
			const std::to_chars_result result = std::to_chars(buffer, buffer + sizeof(buffer), _value);
			_text.append(buffer, result.ptr);
		}

		// 다시 읽으면 같은 값이 되는 가장 짧은 글자. "6.0f"
		void AppendFloat(std::string& _text, float _value)
		{
			const std::size_t begin = _text.size();
			AppendNumber(_text, _value);
			if (_text.find_first_of(".e", begin) == std::string::npos)
				_text += ".0";
			_text += 'f';
		}

		bool ContainsText(std::string_view _text, std::string_view _part)
		{
			const auto lower = [](char _letter) { return _letter >= 'A' && _letter <= 'Z' ? static_cast<char>(_letter - 'A' + 'a') : _letter; };
			return !std::ranges::search(_text, _part, {}, lower, lower).empty() || _part.empty();
		}

		float MeasureWidth(const Context& _context, std::string_view _text)
		{
			Font* font = _context.GetDefaultFont();
			return font != nullptr ? font->MeasureText(_text).x : 0.0f;
		}

		bool EditField(Context& _context, const ThemeField& _field, Theme& _theme)
		{
			if (_field.size != nullptr)
				return Slider(_context, _field.name, _theme.*_field.size, { .max = _field.max, .decimals = _field.decimals });

			Color& color = _theme.*_field.color;
			float rgb[3] = { static_cast<float>(color.R()) / 255.0f, static_cast<float>(color.G()) / 255.0f, static_cast<float>(color.B()) / 255.0f };
			float alpha = static_cast<float>(color.A()) / 255.0f;
			bool changed = ColorEdit(_context, _field.name, rgb);
			if (_field.hasAlpha)
				changed |= DragFloat(_context, "##Alpha", alpha, { .speed = 0.01f, .min = 0.0f, .max = 1.0f, .width = Size::Fixed(AlphaWidth) });
			if (changed)
				color = Color::FromFloats(rgb[0], rgb[1], rgb[2], alpha);
			return changed;
		}
	}

	std::span<const ThemeField> GetThemeFields()
	{
		return Fields;
	}

	std::string WriteThemeCode(const Theme& _theme, const Theme& _from)
	{
		std::string code;
		for (const ThemeField& field : Fields)
		{
			if (IsSame(field, _theme, _from))
				continue;

			code += "theme.";
			code += field.name;
			code += " = ";
			if (field.size != nullptr)
			{
				AppendFloat(code, _theme.*field.size);
			}
			else
			{
				const Color color = _theme.*field.color;
				code += "Color::FromBytes(";
				AppendNumber(code, static_cast<int>(color.R()));
				code += ", ";
				AppendNumber(code, static_cast<int>(color.G()));
				code += ", ";
				AppendNumber(code, static_cast<int>(color.B()));
				if (color.A() != 255)
				{
					code += ", ";
					AppendNumber(code, static_cast<int>(color.A()));
				}
				code += ")";
			}
			code += ";\n";
		}
		return code;
	}

	bool ThemeEdit(Context& _context, Theme& _theme, const Theme& _default, const ThemeEditDesc& _desc)
	{
		// _theme이나 _default가 쓰고 있는 테마일 수 있다. 아래에서 라벨의 폭을 바꿨다가 되돌리므로 복사본을 고쳐서 마지막에 넣는다
		Theme edited = _theme;
		const Theme original = _default;
		bool changed = false;

		_context.PushId("ThemeEdit");
		{
			ThemeScope scope(_context);
			scope->labelWidth = 0.0f;
			for (const ThemeField& field : Fields)
				scope->labelWidth = std::max(scope->labelWidth, MeasureWidth(_context, field.name));
			const float resetWidth = MeasureWidth(_context, _desc.resetLabel) + scope->paddingX * 2.0f;

			const auto addField = [&](const ThemeField& _field)
			{
				_context.PushId(_field.name);
				{
					const BoxScope row(_context, { .width = Size::Grow(), .gap = scope->gap, .alignY = Align::Center });
					changed |= EditField(_context, _field, edited);

					// 버튼이 없어도 자리를 비워 둬서, 끄는 동안 칸의 폭이 바뀌지 않는다
					const BoxScope slot(_context, { .width = Size::Fixed(resetWidth) });
					if (!IsSame(_field, edited, original) && Button(_context, _desc.resetLabel, Size::Grow()))
					{
						Copy(_field, original, edited);
						changed = true;
					}
				}
				_context.PopId();
			};

			for (std::size_t begin = 0; begin < std::size(Fields);)
			{
				const std::string_view group = Fields[begin].group;
				std::size_t end = begin;
				while (end < std::size(Fields) && Fields[end].group == group)
					++end;

				const bool isGroupFound = ContainsText(group, _desc.filter);
				const auto isFound = [&](const ThemeField& _field) { return isGroupFound || ContainsText(_field.name, _desc.filter); };
				if (std::any_of(Fields + begin, Fields + end, isFound))
				{
					// 찾는 중에는 접어 둔 구역의 것도 보이게 제목 없이 늘어놓는다
					std::optional<SectionScope> section;
					if (_desc.filter.empty())
						section.emplace(_context, group);
					if (!section || *section)
					{
						for (std::size_t i = begin; i < end; ++i)
							if (isFound(Fields[i]))
								addField(Fields[i]);
					}
				}
				begin = end;
			}
		}
		_context.PopId();

		if (changed)
			_theme = edited;
		return changed;
	}
}
