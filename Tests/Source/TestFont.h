// 네모난 글자만 든 TrueType 파일을 메모리에 만든다. 글자의 위치와 크기를 정확히 알아서 픽셀 단위로 비교할 수 있다.
//
// 16픽셀로 추가하면 글꼴 단위 64가 1픽셀이고 아래 값이 그대로 픽셀이 된다.
//   베이스라인 위 12, 줄 높이 16, 줄 간격 18
#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace Reverie::Test
{
	inline constexpr float TestFontSize = 16.0f;

	// 픽셀 단위(16픽셀 기준). y는 글꼴 파일처럼 위가 양수다. right <= left면 그림이 없다.
	struct TestGlyph
	{
		char32_t codepoint = 0;
		int      advance = 0;
		int      left = 0;
		int      bottom = 0;
		int      right = 0;
		int      top = 0;
	};

	// 코드포인트 순서로 정렬돼 있어야 한다
	inline std::vector<TestGlyph> DefaultGlyphs()
	{
		return
		{
			{ U' ', 5 },
			{ U'?', 6, 1, 0, 5, 8 },
			{ U'A', 10, 1, 0, 9, 10 },
			{ U'B', 8, 0, 0, 8, 4 },
			{ U'\uAC00', 16, 1, -1, 15, 11 },        // 가
			{ U'\U0001F600', 12, 0, 0, 12, 12 },     // 4바이트 글자
		};
	}

	inline std::vector<std::uint8_t> BuildTestFont(const std::vector<TestGlyph>& _glyphs = DefaultGlyphs())
	{
		using Bytes = std::vector<std::uint8_t>;
		constexpr int Unit = 64;

		const auto put16 = [](Bytes& _bytes, int _value)
		{
			_bytes.push_back(static_cast<std::uint8_t>(_value >> 8));
			_bytes.push_back(static_cast<std::uint8_t>(_value));
		};
		const auto put32 = [&](Bytes& _bytes, std::size_t _value)
		{
			put16(_bytes, static_cast<int>((_value >> 16) & 0xFFFF));
			put16(_bytes, static_cast<int>(_value & 0xFFFF));
		};

		const int count = static_cast<int>(_glyphs.size()) + 1;   // 0번은 "없는 글자"

		Bytes glyf, loca, hmtx;
		put32(loca, 0);
		put32(loca, 0);        // 0번은 그림이 없다
		put16(hmtx, 0);
		put16(hmtx, 0);
		for (const TestGlyph& glyph : _glyphs)
		{
			if (glyph.right > glyph.left)
			{
				const int left = glyph.left * Unit, bottom = glyph.bottom * Unit, right = glyph.right * Unit, top = glyph.top * Unit;
				for (int value : { 1, left, bottom, right, top, 3, 0 })    // 윤곽 1개, 범위, 마지막 점 번호, 명령 없음
					put16(glyf, value);
				glyf.insert(glyf.end(), 4, 0x01);                          // 점 4개 모두 윤곽 위
				for (int delta : { left, 0, right - left, 0 })
					put16(glyf, delta);
				for (int delta : { bottom, top - bottom, 0, bottom - top })
					put16(glyf, delta);
			}
			put32(loca, glyf.size());
			put16(hmtx, glyph.advance * Unit);
			put16(hmtx, glyph.left * Unit);
		}

		Bytes cmap;
		for (int value : { 0, 1, 3, 10 })    // 버전, 표 1개, Windows, 유니코드 전체
			put16(cmap, value);
		put32(cmap, 12);
		put16(cmap, 12);                     // 형식 12
		put16(cmap, 0);
		put32(cmap, 16 + _glyphs.size() * 12);
		put32(cmap, 0);
		put32(cmap, _glyphs.size());
		for (std::size_t i = 0; i < _glyphs.size(); ++i)
		{
			put32(cmap, _glyphs[i].codepoint);
			put32(cmap, _glyphs[i].codepoint);
			put32(cmap, i + 1);
		}

		const auto set16 = [](Bytes& _bytes, std::size_t _at, int _value)
		{
			_bytes[_at] = static_cast<std::uint8_t>(_value >> 8);
			_bytes[_at + 1] = static_cast<std::uint8_t>(_value);
		};
		Bytes head(54), hhea(36), maxp(6);
		set16(head, 18, 16 * Unit);          // 1em
		set16(head, 50, 1);                  // loca는 32비트
		set16(hhea, 4, 12 * Unit);           // 베이스라인 위
		set16(hhea, 6, -4 * Unit);           // 베이스라인 아래
		set16(hhea, 8, 2 * Unit);            // 줄 사이
		set16(hhea, 34, count);
		set16(maxp, 4, count);

		const std::pair<std::string_view, const Bytes*> tables[] =
		{
			{ "cmap", &cmap }, { "glyf", &glyf }, { "head", &head }, { "hhea", &hhea },
			{ "hmtx", &hmtx }, { "loca", &loca }, { "maxp", &maxp },
		};
		Bytes file;
		put32(file, 0x00010000);
		for (int value : { static_cast<int>(std::size(tables)), 0, 0, 0 })
			put16(file, value);
		std::size_t offset = 12 + std::size(tables) * 16;
		for (const auto& [name, bytes] : tables)
		{
			file.insert(file.end(), name.begin(), name.end());
			put32(file, 0);
			put32(file, offset);
			put32(file, bytes->size());
			offset += bytes->size();
		}
		for (const auto& [name, bytes] : tables)
			file.insert(file.end(), bytes->begin(), bytes->end());
		return file;
	}
}
