#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <unordered_map>

#include "ReverieGUI/Texture.h"
#include "ReverieGUI/Types.h"

namespace Reverie
{
	class FontAtlas;

	// 화면 픽셀 단위다. 배율이 바뀌면 그 크기로 새로 굽는다
	struct Glyph
	{
		float     advance = 0.0f;              // 다음 글자까지의 거리
		Rect      box;                         // 그림의 위치와 크기. 원점은 베이스라인 위의 펜 위치이고 위쪽이 음수다
		TextureId texture = InvalidTexture;    // 공백처럼 그릴 것이 없으면 InvalidTexture
		Rect      uv;
	};

	// 크기가 정해진 글꼴 하나. Context::AddFont로 만들고 Context가 소유한다.
	// 글자는 처음 쓸 때 아틀라스에 그려 둔다. 그래서 읽는 것처럼 보이는 함수도 const가 아니다.
	class Font
	{
	public:
		~Font();
		Font(const Font&) = delete;
		Font& operator=(const Font&) = delete;

		// 글꼴에 없는 글자는 '?'로 대신한다. 돌려준 참조는 다음 BeginFrame까지 유효하다.
		[[nodiscard]] const Glyph& GetGlyph(char32_t _codepoint);

		// UTF-8 텍스트가 차지하는 크기. '\n'으로 줄을 나눈다. 빈 텍스트도 높이는 한 줄이다.
		[[nodiscard]] Vec2 MeasureText(std::string_view _text);

		// 화면에서 모두 정수 픽셀이라 글자가 픽셀에 맞아 번지지 않는다
		[[nodiscard]] float GetAscent() const { return ascent / pixels.scale; }           // 줄 위쪽 끝에서 베이스라인까지
		[[nodiscard]] float GetHeight() const { return height / pixels.scale; }           // 한 줄의 높이
		[[nodiscard]] float GetLineSpacing() const { return lineSpacing / pixels.scale; } // 줄 시작에서 다음 줄 시작까지

		// 화면 픽셀로 바꾸는 비율. GetGlyph의 값을 이것으로 나누면 다른 함수와 단위가 같아진다
		[[nodiscard]] const PixelGrid& GetPixelGrid() const { return pixels; }

	private:
		friend class FontAtlas;
		struct Face;   // stb_truetype 상태. 공개 헤더에 드러내지 않는다

		Font(FontAtlas& _atlas, std::unique_ptr<Face> _face, float _size);
		[[nodiscard]] static std::unique_ptr<Font> Load(FontAtlas& _atlas, std::span<const std::uint8_t> _file, float _size);
		void SetPixelGrid(const PixelGrid& _pixels);    // 구운 글자를 모두 잊는다

		FontAtlas&            atlas;
		std::unique_ptr<Face> face;
		float                 size = 0.0f;    // AddFont에 준 크기
		PixelGrid             pixels;

		// 여기부터 모두 화면 픽셀
		float                 scale = 0.0f;   // 글꼴 단위 -> 픽셀
		float                 ascent = 0.0f;
		float                 height = 0.0f;
		float                 lineSpacing = 0.0f;

		std::unordered_map<char32_t, Glyph> glyphs;
	};
}
