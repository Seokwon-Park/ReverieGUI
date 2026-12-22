#pragma once
#include <cstddef>
#include <string>
#include <string_view>

namespace Reverie
{
	// 잘못된 UTF-8 자리에 대신 나오는 글자
	inline constexpr char32_t ReplacementCharacter = 0xFFFD;

	// _text[_offset]에서 글자 하나를 읽고 _offset을 다음 글자로 옮긴다. _offset은 _text 안이어야 한다.
	// 잘못된 바이트는 ReplacementCharacter로 바꾸고 한 바이트만 건너뛰어 뒤의 글자를 살린다.
	[[nodiscard]] constexpr char32_t DecodeUtf8(std::string_view _text, std::size_t& _offset)
	{
		const auto byteAt = [&](std::size_t _index) { return static_cast<unsigned char>(_text[_index]); };

		const unsigned char first = byteAt(_offset);
		if (first < 0x80)
		{
			++_offset;
			return first;
		}

		// 110xxxxx 2바이트, 1110xxxx 3바이트(한글), 11110xxx 4바이트
		const std::size_t length = (first >> 5) == 0x06 ? 2 : (first >> 4) == 0x0E ? 3 : (first >> 3) == 0x1E ? 4 : 0;
		if (length == 0 || length > _text.size() - _offset)
		{
			++_offset;
			return ReplacementCharacter;
		}

		char32_t codepoint = first & (0x7Fu >> length);
		for (std::size_t i = 1; i < length; ++i)
		{
			const unsigned char next = byteAt(_offset + i);
			if ((next & 0xC0) != 0x80)
			{
				++_offset;
				return ReplacementCharacter;
			}
			codepoint = (codepoint << 6) | (next & 0x3Fu);
		}

		// 필요보다 길게 쓴 것, UTF-16용 대리 코드, 유니코드 범위 밖은 올바른 UTF-8이 아니다
		constexpr char32_t Smallest[5] = { 0, 0, 0x80, 0x800, 0x10000 };
		if (codepoint < Smallest[length] || (codepoint >= 0xD800 && codepoint <= 0xDFFF) || codepoint > 0x10FFFF)
		{
			++_offset;
			return ReplacementCharacter;
		}

		_offset += length;
		return codepoint;
	}

	// 글자 하나를 UTF-8로 덧붙인다. 유니코드가 아닌 값은 ReplacementCharacter가 된다.
	inline void AppendUtf8(std::string& _text, char32_t _codepoint)
	{
		if ((_codepoint >= 0xD800 && _codepoint <= 0xDFFF) || _codepoint > 0x10FFFF)
			_codepoint = ReplacementCharacter;

		const auto append = [&](char32_t _byte) { _text += static_cast<char>(static_cast<unsigned char>(_byte)); };
		if (_codepoint < 0x80)
		{
			append(_codepoint);
			return;
		}
		if (_codepoint < 0x800)
		{
			append(0xC0 | (_codepoint >> 6));
		}
		else
		{
			if (_codepoint < 0x10000)
			{
				append(0xE0 | (_codepoint >> 12));
			}
			else
			{
				append(0xF0 | (_codepoint >> 18));
				append(0x80 | ((_codepoint >> 12) & 0x3F));
			}
			append(0x80 | ((_codepoint >> 6) & 0x3F));
		}
		append(0x80 | (_codepoint & 0x3F));
	}
}
