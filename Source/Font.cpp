#include "ReverieGUI/Font.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

#include "FontAtlas.h"
#include "ReverieGUI/Utf8.h"

// STBTT_STATIC: 구현이 이 파일 안에만 있어서 엔진이나 ImGui의 stb_truetype과 심볼이 겹치지 않는다
#if defined(_MSC_VER)
	#pragma warning(push)
	#pragma warning(disable : 4505)   // 쓰지 않는 static 함수
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb/imstb_truetype.h>
#if defined(_MSC_VER)
	#pragma warning(pop)
#endif

namespace Reverie
{
	namespace
	{
		constexpr float TabSpaces = 4.0f;

		// stb_truetype은 파일 안의 위치를 검사하지 않는다. 잘린 파일이나 글꼴이 아닌 파일을 여기서 거른다.
		// 표 안의 내용까지 믿을 수 있게 하지는 못하므로 출처를 모르는 글꼴은 쓰면 안 된다.
		bool HasValidTables(std::span<const std::uint8_t> _file, std::size_t _start)
		{
			const auto read16 = [&](std::size_t _at) { return (std::size_t(_file[_at]) << 8) | _file[_at + 1]; };
			const auto read32 = [&](std::size_t _at) { return (read16(_at) << 16) | read16(_at + 2); };

			constexpr std::size_t HeaderSize = 12;
			constexpr std::size_t RecordSize = 16;
			if (_start > _file.size() || _file.size() - _start < HeaderSize)
				return false;

			const std::size_t count = read16(_start + 4);
			if (count == 0 || _file.size() - _start - HeaderSize < count * RecordSize)
				return false;

			for (std::size_t i = 0; i < count; ++i)
			{
				const std::size_t record = _start + HeaderSize + i * RecordSize;
				const std::size_t offset = read32(record + 8);
				const std::size_t length = read32(record + 12);
				if (offset > _file.size() || length > _file.size() - offset)
					return false;
			}
			return true;
		}
	}

	struct Font::Face
	{
		std::vector<std::uint8_t> file;    // info가 이 메모리를 계속 읽는다
		stbtt_fontinfo            info = {};
		std::vector<std::uint8_t> coverage;   // 글자를 그릴 때 쓰는 임시 버퍼
	};

	std::unique_ptr<Font> Font::Load(FontAtlas& _atlas, std::span<const std::uint8_t> _file, float _size)
	{
		constexpr std::size_t CollectionHeaderSize = 16;
		if (!(_size > 0.0f) || _file.size() < CollectionHeaderSize)   // NaN도 거른다
			return nullptr;

		// .ttc처럼 여러 글꼴이 든 파일은 첫 번째를 쓴다
		const int start = stbtt_GetFontOffsetForIndex(_file.data(), 0);
		if (start < 0 || !HasValidTables(_file, static_cast<std::size_t>(start)))
			return nullptr;

		auto face = std::make_unique<Face>();
		face->file.assign(_file.begin(), _file.end());
		if (stbtt_InitFont(&face->info, face->file.data(), start) == 0)
			return nullptr;
		return std::unique_ptr<Font>(new Font(_atlas, std::move(face), _size));
	}

	Font::Font(FontAtlas& _atlas, std::unique_ptr<Face> _face, float _size)
		: atlas(_atlas)
		, face(std::move(_face))
		, size(_size)
	{
		SetPixelGrid({});
	}

	Font::~Font() = default;

	void Font::SetPixelGrid(const PixelGrid& _pixels)
	{
		pixels = _pixels;
		glyphs.clear();
		scale = stbtt_ScaleForPixelHeight(&face->info, size * pixels.scale);

		int up = 0;
		int down = 0;   // 음수
		int gap = 0;
		stbtt_GetFontVMetrics(&face->info, &up, &down, &gap);

		ascent = std::round(static_cast<float>(up) * scale);
		height = ascent + std::round(static_cast<float>(-down) * scale);
		lineSpacing = height + std::round(static_cast<float>(gap) * scale);
	}

	const Glyph& Font::GetGlyph(char32_t _codepoint)
	{
		if (const auto found = glyphs.find(_codepoint); found != glyphs.end())
			return found->second;

		Glyph glyph;
		if (_codepoint < U' ')
		{
			// 제어 문자는 그리지 않는다. 탭만 자리를 차지한다.
			if (_codepoint == U'\t')
				glyph.advance = GetGlyph(U' ').advance * TabSpaces;
			return glyphs.emplace(_codepoint, glyph).first->second;
		}

		const int index = stbtt_FindGlyphIndex(&face->info, static_cast<int>(_codepoint));
		if (index == 0 && _codepoint != U'?')
		{
			glyph = GetGlyph(U'?');
			return glyphs.emplace(_codepoint, glyph).first->second;
		}

		int advance = 0;
		int leftBearing = 0;
		stbtt_GetGlyphHMetrics(&face->info, index, &advance, &leftBearing);
		glyph.advance = static_cast<float>(advance) * scale;

		int left = 0;
		int top = 0;
		int right = 0;
		int bottom = 0;
		stbtt_GetGlyphBitmapBox(&face->info, index, scale, scale, &left, &top, &right, &bottom);
		const int width = right - left;
		const int rows = bottom - top;
		if (width > 0 && rows > 0)
		{
			face->coverage.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(rows), 0);
			stbtt_MakeGlyphBitmap(&face->info, face->coverage.data(), width, rows, width, scale, scale, index);

			// 아틀라스가 꽉 찼으면 texture가 비어 있어서 자리만 차지하고 그려지지 않는다
			if (atlas.AddImage(face->coverage, width, rows, glyph.texture, glyph.uv))
				glyph.box = { static_cast<float>(left), static_cast<float>(top), static_cast<float>(width), static_cast<float>(rows) };
		}
		return glyphs.emplace(_codepoint, glyph).first->second;
	}

	Vec2 Font::MeasureText(std::string_view _text)
	{
		float width = 0.0f;
		float lineWidth = 0.0f;
		float lastLineTop = 0.0f;
		for (std::size_t offset = 0; offset < _text.size();)
		{
			const char32_t codepoint = DecodeUtf8(_text, offset);
			if (codepoint == U'\n')
			{
				lineWidth = 0.0f;
				lastLineTop += lineSpacing;
				continue;
			}
			lineWidth += GetGlyph(codepoint).advance;
			width = std::max(width, lineWidth);
		}
		return { std::ceil(width) / pixels.scale, (lastLineTop + height) / pixels.scale };
	}
}
