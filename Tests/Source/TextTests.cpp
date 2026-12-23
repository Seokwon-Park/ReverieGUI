#include <cmath>
#include <set>
#include <string>

#include "ReverieGUI/ReverieGUI.h"
#include "TestContext.h"
#include "TestFont.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::BuildTestFont;
using Reverie::Test::TestFontSize;

namespace
{
	constexpr Vec2 Screen = { 800, 600 };

	std::u32string Decode(std::string_view _text)
	{
		std::u32string result;
		for (std::size_t offset = 0; offset < _text.size();)
			result += DecodeUtf8(_text, offset);
		return result;
	}

	template<typename Func>
	const DrawData& Frame(Context& _context, Func _draw)
	{
		_context.BeginFrame(0.0f, Screen);
		_draw(_context.GetDrawList());
		_context.EndFrame();
		return _context.GetDrawData();
	}

	// 뒤에서 _fromEnd번째 네모 (0이 마지막)
	Rect QuadFromEnd(const DrawData& _data, std::size_t _fromEnd)
	{
		const auto vertices = _data.lists[0]->GetVertices();
		const std::size_t first = vertices.size() - (_fromEnd + 1) * 4;
		const Vec2 topLeft = vertices[first].position;
		const Vec2 bottomRight = vertices[first + 2].position;
		return { topLeft.x, topLeft.y, bottomRight.x - topLeft.x, bottomRight.y - topLeft.y };
	}
}

// ---------------------------------------------------------------- UTF-8

TEST(Utf8, DecodesEveryLength)
{
	CHECK(Decode("A\xC3\xA9\xEA\xB0\x80\xF0\x9F\x98\x80z") == U"A\u00E9\uAC00\U0001F600z");
	CHECK(Decode("").empty());
}

TEST(Utf8, BadBytesDoNotEatFollowingText)
{
	CHECK(Decode("\x80" "A") == U"\uFFFD" U"A");                      // 이어지는 바이트로 시작
	CHECK(Decode("\xEA\xB0") == U"\uFFFD\uFFFD");                     // 중간에 끝남
	CHECK(Decode("\xEA" "AB") == U"\uFFFD" U"AB");                    // 이어지지 않음
	CHECK(Decode("\xC0\x80") == U"\uFFFD\uFFFD");                     // 필요보다 길게 쓴 0
	CHECK(Decode("\xED\xA0\x80") == U"\uFFFD\uFFFD\uFFFD");           // 대리 코드
	CHECK(Decode("\xF4\x90\x80\x80") == U"\uFFFD\uFFFD\uFFFD\uFFFD"); // 범위 밖
}

// ---------------------------------------------------------------- Font

TEST(Font, MetricsAndMeasure)
{
	Test::TestContext context;
	Font* font = context.AddFont(BuildTestFont(), TestFontSize);
	REQUIRE(font != nullptr);
	CHECK(font->GetAscent() == 12.0f);
	CHECK(font->GetHeight() == 16.0f);
	CHECK(font->GetLineSpacing() == 18.0f);

	CHECK((font->MeasureText("A B") == Vec2{ 23, 16 }));
	CHECK((font->MeasureText("\xEA\xB0\x80") == Vec2{ 16, 16 }));
	CHECK((font->MeasureText("AA\nB") == Vec2{ 20, 34 }));    // 가장 긴 줄의 폭
	CHECK((font->MeasureText("B\nAA") == Vec2{ 20, 34 }));
	CHECK((font->MeasureText("") == Vec2{ 0, 16 }));
	CHECK((font->MeasureText("A\r\nA") == Vec2{ 10, 34 }));   // '\r'은 자리를 차지하지 않는다
	CHECK((font->MeasureText("\t") == Vec2{ 20, 16 }));       // 공백 4개
}

TEST(Font, MissingGlyphUsesQuestionMark)
{
	Test::TestContext context;
	Font* font = context.AddFont(BuildTestFont(), TestFontSize);
	REQUIRE(font != nullptr);
	const Glyph& missing = font->GetGlyph(U'Z');
	const Glyph& question = font->GetGlyph(U'?');
	CHECK(missing.advance == 6.0f);
	CHECK(missing.texture == question.texture && missing.uv == question.uv);
}

TEST(Font, BrokenFilesAreRejected)
{
	Test::TestContext context;
	const std::vector<std::uint8_t> file = BuildTestFont();
	int accepted = 0;
	for (std::size_t size = 0; size < file.size(); ++size)
		accepted += context.AddFont({ file.data(), size }, TestFontSize) != nullptr;
	CHECK(accepted == 0);
	CHECK(context.AddFont(std::vector<std::uint8_t>(4096, 0xFF), TestFontSize) == nullptr);
	CHECK(context.AddFont(file, 0.0f) == nullptr);
	CHECK(context.AddFont(file, NAN) == nullptr);
	CHECK(context.GetDefaultFont() == nullptr);

	Font* first = context.AddFont(file, TestFontSize);
	Font* second = context.AddFont(file, 32.0f);
	CHECK(first != nullptr && second != nullptr && first != second);
	CHECK(context.GetDefaultFont() == first);
}

// ---------------------------------------------------------------- 아틀라스

TEST(FontAtlas, OnlyNewGlyphsAreUploaded)
{
	Test::TestContext context;
	Font* font = context.AddFont(BuildTestFont(), TestFontSize);
	REQUIRE(font != nullptr);

	const auto drawA = [&](DrawList& _list) { _list.AddText(*font, { 0, 0 }, White, "A"); };
	const DrawData& first = Frame(context, drawA);
	REQUIRE(first.textureRequests.size() == 1);
	CHECK(first.textureRequests[0].kind == TextureRequestKind::Create);
	CHECK(Frame(context, drawA).textureRequests.empty());

	const DrawData& third = Frame(context, [&](DrawList& _list) { _list.AddText(*font, { 0, 0 }, White, "AB"); });
	REQUIRE(third.textureRequests.size() == 1);
	const TextureRequest& update = third.textureRequests[0];
	CHECK(update.kind == TextureRequestKind::Update);
	CHECK(update.id == font->GetGlyph(U'B').texture);
	CHECK(update.width == 8 && update.height == 4);    // B의 크기만큼만
	int notWhite = 0;
	for (std::uint32_t y = 0; y < update.height; ++y)
		for (std::uint32_t x = 0; x < update.width * 4; ++x)
			notWhite += update.pixels[y * update.rowPitch + x] != 255;
	CHECK(notWhite == 0);
}

TEST(FontAtlas, AddsPagesThenStops)
{
	std::vector<Reverie::Test::TestGlyph> glyphs;
	for (char32_t i = 0; i < 400; ++i)
		glyphs.push_back({ 0x4E00 + i, 10, 1, 0, 9, 10 });

	Test::TestContext context;
	Font* font = context.AddFont(BuildTestFont(glyphs), 256.0f);    // 글자 하나가 128x160
	REQUIRE(font != nullptr);

	std::set<TextureId> textures;
	std::vector<Glyph> drawn;
	int wrongAdvance = 0;
	for (const auto& glyph : glyphs)
	{
		const Glyph& result = font->GetGlyph(glyph.codepoint);
		wrongAdvance += result.advance != 160.0f;
		if (result.texture == InvalidTexture)
			continue;
		textures.insert(result.texture);
		drawn.push_back(result);
	}
	CHECK(textures.size() == 8);
	CHECK(drawn.size() == 8 * 42);     // 한 페이지에 7 x 6
	CHECK(wrongAdvance == 0);          // 그리지 못한 글자도 자리는 차지한다

	int overlaps = 0;
	for (std::size_t i = 0; i < drawn.size(); ++i)
		for (std::size_t j = i + 1; j < drawn.size(); ++j)
			overlaps += drawn[i].texture == drawn[j].texture && !drawn[i].uv.Intersect(drawn[j].uv).IsEmpty();
	CHECK(overlaps == 0);
	CHECK(Frame(context, [](DrawList&) {}).textureRequests.size() == 8);
}

TEST(FontAtlas, GlyphBiggerThanPageIsSkipped)
{
	Test::TestContext context;
	Font* font = context.AddFont(BuildTestFont(), 4096.0f);
	REQUIRE(font != nullptr);
	CHECK(font->GetGlyph(U'A').texture == InvalidTexture);
	CHECK(font->GetGlyph(U'A').advance == 2560.0f);
	CHECK(Frame(context, [](DrawList&) {}).textureRequests.size() == 1);    // 쓸모없는 페이지를 만들지 않는다
}

// ---------------------------------------------------------------- AddText

TEST(Text, PlacesGlyphsOnBaseline)
{
	Test::TestContext context;
	Font* font = context.AddFont(BuildTestFont(), TestFontSize);
	REQUIRE(font != nullptr);
	const DrawData& data = Frame(context, [&](DrawList& _list) { _list.AddText(*font, { 100, 50 }, White, "A \xEA\xB0\x80\nB"); });
	REQUIRE(data.totalVertices == 12);    // 공백은 그리지 않는다
	CHECK((QuadFromEnd(data, 2) == Rect{ 101, 52, 8, 10 }));
	CHECK((QuadFromEnd(data, 1) == Rect{ 116, 51, 14, 12 }));
	CHECK((QuadFromEnd(data, 0) == Rect{ 100, 76, 8, 4 }));
}

TEST(Text, AlwaysOnWholePixels)
{
	Test::TestContext context;
	Font* font = context.AddFont(BuildTestFont(), 13.0f);
	REQUIRE(font != nullptr);
	const DrawData& data = Frame(context, [&](DrawList& _list) { _list.AddText(*font, { 10.4f, 20.6f }, White, "ABAB?AB\nBA"); });
	REQUIRE(data.totalVertices > 0);
	int fractional = 0;
	for (const Vertex& vertex : data.lists[0]->GetVertices())
		fractional += vertex.position.x != std::round(vertex.position.x) || vertex.position.y != std::round(vertex.position.y);
	CHECK(fractional == 0);
}

TEST(Text, SharesDrawCallWithShapes)
{
	Test::TestContext context;
	Font* font = context.AddFont(BuildTestFont(), TestFontSize);
	REQUIRE(font != nullptr);
	const DrawData& data = Frame(context, [&](DrawList& _list)
	{
		_list.AddRectFilled({ 0, 0, 100, 20 }, Black);
		_list.AddText(*font, { 0, 0 }, White, "AB");
		_list.AddRectFilled({ 0, 30, 100, 20 }, Black, 5.0f);
	});
	REQUIRE(data.lists.size() == 1);
	CHECK(data.lists[0]->GetCommands().size() == 1);
}

TEST(Text, HiddenLinesAreSkipped)
{
	Test::TestContext context;
	Font* font = context.AddFont(BuildTestFont(), TestFontSize);
	REQUIRE(font != nullptr);
	Frame(context, [](DrawList&) {});    // 첫 프레임의 생성 요청을 치운다

	const DrawData& data = Frame(context, [&](DrawList& _list)
	{
		_list.PushClipRect({ 0, 18, 100, 16 });                    // 둘째 줄만 보인다
		_list.AddText(*font, { 0, 0 }, White, "A\nB\n\xEA\xB0\x80");
		_list.PopClipRect();
	});
	REQUIRE(data.totalVertices == 4);
	CHECK((QuadFromEnd(data, 0) == Rect{ 0, 26, 8, 4 }));
	REQUIRE(data.textureRequests.size() == 1);
	CHECK(data.textureRequests[0].width == 8 && data.textureRequests[0].height == 4);    // 숨은 줄의 글자는 굽지도 않는다
}

// ---------------------------------------------------------------- Button 라벨

TEST(ButtonLabel, IsCentered)
{
	Test::TestContext context;
	context.AddFont(BuildTestFont(), TestFontSize);
	const DrawData& data = Frame(context, [&](DrawList&) { (void)Button(context, "AA", { 20, 20, 100, 30 }); });
	REQUIRE(data.totalVertices > 8);
	CHECK((QuadFromEnd(data, 1) == Rect{ 61, 29, 8, 10 }));
	CHECK((QuadFromEnd(data, 0) == Rect{ 71, 29, 8, 10 }));
	CHECK(data.lists[0]->GetCommands().size() == 1);
}

TEST(ButtonLabel, HidesIdPart)
{
	CHECK(GetVisiblePart("Save") == "Save");
	CHECK(GetVisiblePart("Save##Menu") == "Save");
	CHECK(GetVisiblePart("Count 3###Hit") == "Count 3");
	CHECK(GetVisiblePart("##Icon").empty());

	Test::TestContext context;
	context.AddFont(BuildTestFont(), TestFontSize);
	const auto countVertices = [&](std::string_view _label)
	{
		return Frame(context, [&](DrawList&) { (void)Button(context, _label, { 20, 20, 100, 30 }); }).totalVertices;
	};
	CHECK(countVertices("AA##BBBB") == countVertices("AA"));
	CHECK(countVertices("AA") == countVertices("##BBBB") + 8);
}

TEST(ButtonLabel, TooLongIsClippedFromTheEnd)
{
	Test::TestContext context;
	context.AddFont(BuildTestFont(), TestFontSize);
	const DrawData& data = Frame(context, [&](DrawList&) { (void)Button(context, "BAAAAAAAAAAAAAAA", { 20, 20, 60, 30 }); });
	const auto commands = data.lists[0]->GetCommands();
	REQUIRE(commands.size() == 2);
	CHECK((commands[1].clipRect == Rect{ 28, 20, 44, 30 }));
	const auto indices = data.lists[0]->GetIndices();
	CHECK(data.lists[0]->GetVertices()[indices[commands[1].firstIndex]].position.x == 28.0f);
}

TEST(ButtonLabel, WorksWithoutFont)
{
	Test::TestContext context;
	const DrawData& data = Frame(context, [&](DrawList&) { (void)Button(context, "AA", { 20, 20, 100, 30 }); });
	CHECK(data.lists.size() == 1);
}
