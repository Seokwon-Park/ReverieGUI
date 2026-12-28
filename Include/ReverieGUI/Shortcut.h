#pragma once
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "ReverieGUI/Input.h"

namespace Reverie
{
	inline constexpr std::array<std::string_view, static_cast<std::size_t>(Key::Count)> KeyNames =
	{
		"Left", "Right", "Up", "Down", "Home", "End", "PageUp", "PageDown",
		"Ins", "Backspace", "Del", "Enter", "Esc", "Tab", "Space",
		"A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
		"0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
		"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
		"-", "=", "[", "]", "\\", ";", "'", "`", ",", ".", "/",
	};

	// 키 하나와 함께 누르는 키. Context::TakeShortcut으로 처리하고 MenuItemDesc::shortcut으로 메뉴에 보인다.
	//   constexpr Shortcut SaveShortcut = "Ctrl+S";
	// 코드에 쓴 글자는 컴파일할 때 검사하므로 틀리면 컴파일되지 않는다. 설정 파일에서 읽은 것은 Parse로 바꾼다.
	struct Shortcut
	{
		Key          key = Key::Count;    // Count면 단축키가 없다
		KeyModifiers modifiers;

		constexpr Shortcut() = default;
		constexpr Shortcut(Key _key, KeyModifiers _modifiers = {}) : key(_key), modifiers(_modifiers) {}

		template <std::size_t Size>
		consteval Shortcut(const char (&_text)[Size])
		{
			const std::optional<Shortcut> parsed = Parse({ _text, Size - 1 });
			if (!parsed)
				UnknownShortcutText();    // 컴파일 오류가 여기를 가리키면 단축키의 글자가 틀렸다
			*this = *parsed;
		}

		// "Ctrl+Shift+S"처럼 KeyNames의 이름 앞에 Ctrl, Shift, Alt를 붙인 글자. 모르는 것이 있으면 값이 없다.
		[[nodiscard]] static constexpr std::optional<Shortcut> Parse(std::string_view _text)
		{
			Shortcut result;
			for (std::size_t plus = _text.find('+'); plus != std::string_view::npos; plus = _text.find('+'))
			{
				const std::string_view name = _text.substr(0, plus);
				bool KeyModifiers::* modifier = name == "Ctrl" ? &KeyModifiers::ctrl : name == "Shift" ? &KeyModifiers::shift : name == "Alt" ? &KeyModifiers::alt : nullptr;
				if (modifier == nullptr || result.modifiers.*modifier)
					return std::nullopt;
				result.modifiers.*modifier = true;
				_text.remove_prefix(plus + 1);
			}
			for (std::size_t i = 0; i < KeyNames.size(); ++i)
			{
				if (KeyNames[i] == _text)
				{
					result.key = static_cast<Key>(i);
					return result;
				}
			}
			return std::nullopt;
		}

		[[nodiscard]] constexpr bool IsEmpty() const { return key == Key::Count; }
		[[nodiscard]] constexpr bool operator==(const Shortcut&) const = default;

	private:
		static void UnknownShortcutText() {}
	};

	// Parse가 다시 읽을 수 있는 글자. 비어 있으면 빈 글자다.
	[[nodiscard]] std::string ToText(const Shortcut& _shortcut);
}
