#include <algorithm>
#include <cmath>
#include <memory>
#include <span>
#include <vector>

#include "ReverieGUI/ReverieGUI.h"
#include "TestFont.h"
#include "TestFramework.h"

using namespace Reverie;

namespace
{
	constexpr TextureId White1 = LibraryTextureBit | 1;
	constexpr TextureId UserTexture = 42;
	constexpr Rect Screen = { 0, 0, 800, 600 };

	DrawList MakeList()
	{
		DrawList list;
		list.Reset({ White1, { 0.5f, 0.5f } }, Screen);
		return list;
	}

	// 명령이 인덱스 전체를 빈틈없이 나누고, 인덱스가 정점 범위 안에 있는지
	bool IsConsistent(const DrawList& _list)
	{
		std::uint32_t next = 0;
		for (const DrawCommand& command : _list.GetCommands())
		{
			if (command.firstIndex != next || command.indexCount == 0 || command.indexCount % 3 != 0)
				return false;
			next += command.indexCount;
		}
		for (Index index : _list.GetIndices())
		{
			if (index >= _list.GetVertices().size())
				return false;
		}
		return next == _list.GetIndices().size();
	}

	bool AllVerticesInside(const DrawList& _list, const Rect& _rect)
	{
		constexpr float Tolerance = 0.001f;
		for (const Vertex& v : _list.GetVertices())
		{
			if (v.position.x < _rect.x - Tolerance || v.position.x > _rect.Right() + Tolerance ||
				v.position.y < _rect.y - Tolerance || v.position.y > _rect.Bottom() + Tolerance)
				return false;
		}
		return true;
	}

	float TotalArea(const DrawList& _list)
	{
		const auto vertices = _list.GetVertices();
		const auto indices = _list.GetIndices();
		float area = 0.0f;
		for (std::size_t i = 0; i + 2 < indices.size(); i += 3)
		{
			const Vec2 a = vertices[indices[i]].position;
			const Vec2 b = vertices[indices[i + 1]].position;
			const Vec2 c = vertices[indices[i + 2]].position;
			area += std::abs(Vec2::Cross(b - a, c - a)) * 0.5f;
		}
		return area;
	}

	bool IsNear(float _a, float _b, float _tolerance) { return std::abs(_a - _b) <= _tolerance; }
}

TEST(DrawList, SameTextureAndClipShareOneCommand)
{
	DrawList list = MakeList();
	list.AddRectFilled({ 10, 10, 100, 20 }, White);
	list.AddRectFilled({ 10, 40, 100, 20 }, Black, 6.0f);
	list.AddRect({ 10, 70, 100, 20 }, White, 4.0f, 2.0f);
	CHECK(list.GetCommands().size() == 1);
	CHECK(list.GetCommands()[0].texture == White1);
	CHECK(IsConsistent(list));
}

TEST(DrawList, TextureChangeSplitsCommand)
{
	DrawList list = MakeList();
	list.AddRectFilled({ 0, 0, 10, 10 }, White);
	list.AddImage(UserTexture, { 20, 0, 64, 64 });
	list.AddRectFilled({ 0, 80, 10, 10 }, White);
	REQUIRE(list.GetCommands().size() == 3);
	CHECK(list.GetCommands()[1].texture == UserTexture);
	CHECK(IsConsistent(list));
}

TEST(DrawList, ClipsIntersectAndSplitCommands)
{
	DrawList list = MakeList();
	list.PushClipRect({ 0, 0, 200, 200 });
	list.PushClipRect({ 100, 100, 300, 300 });
	CHECK((list.GetClipRect() == Rect{ 100, 100, 100, 100 }));
	list.AddRectFilled({ 120, 120, 10, 10 }, White);
	list.PopClipRect();
	list.AddRectFilled({ 10, 10, 10, 10 }, White);
	list.PopClipRect();
	CHECK(list.GetClipDepth() == 1);
	REQUIRE(list.GetCommands().size() == 2);
	CHECK((list.GetCommands()[0].clipRect == Rect{ 100, 100, 100, 100 }));
	CHECK((list.GetCommands()[1].clipRect == Rect{ 0, 0, 200, 200 }));
	CHECK(IsConsistent(list));
}

TEST(DrawList, InvisibleShapesAddNothing)
{
	DrawList list = MakeList();
	list.PushClipRect({ 0, 0, 100, 100 });
	list.AddRectFilled({ 500, 500, 10, 10 }, White);          // 클립 밖
	list.AddRectFilled({ 10, 10, 0, 10 }, White);             // 크기 없음
	list.AddRectFilled({ 10, 10, -5, 10 }, White, 4.0f);      // 음수 크기
	list.AddRectFilled({ 10, 10, 10, 10 }, Color::FromBytes(255, 0, 0, 0));
	list.AddRect({ 10, 10, 10, 10 }, White, 0.0f, 0.0f);      // 두께 없음
	list.PopClipRect();
	CHECK(list.IsEmpty());
	CHECK(list.GetVertices().empty());
	CHECK(list.GetCommands().empty());
}

TEST(DrawList, RoundedRectCoversExpectedArea)
{
	DrawList list = MakeList();
	const Rect rect = { 100, 100, 200, 100 };
	list.AddRectFilled(rect, White, 20.0f);
	const float expected = 200 * 100 - (4 - 3.14159265f) * 20 * 20;
	CHECK(IsNear(TotalArea(list), expected, 15.0f));
	CHECK(AllVerticesInside(list, rect));
}

TEST(DrawList, RoundingIsLimitedToHalfSize)
{
	DrawList list = MakeList();
	const Rect rect = { 100, 100, 40, 40 };
	list.AddRectFilled(rect, White, 1000.0f);    // 원이 된다
	CHECK(IsNear(TotalArea(list), 3.14159265f * 20 * 20, 15.0f));
	CHECK(AllVerticesInside(list, rect));
}

TEST(DrawList, BorderStaysInsideWithoutOverlap)
{
	// 띠의 넓이가 정확하면 겹친 삼각형이 없다는 뜻이다. 겹치면 반투명 색에 얼룩이 생긴다.
	DrawList list = MakeList();
	const Rect rect = { 100, 100, 200, 100 };
	list.AddRect(rect, White, 0.0f, 3.0f);
	CHECK(IsNear(TotalArea(list), 200 * 100 - 194 * 94, 0.5f));
	CHECK(AllVerticesInside(list, rect));

	DrawList rounded = MakeList();
	rounded.AddRect(rect, White, 20.0f, 3.0f);
	const float outer = 200 * 100 - (4 - 3.14159265f) * 20 * 20;
	const float inner = 194 * 94 - (4 - 3.14159265f) * 17 * 17;
	CHECK(IsNear(TotalArea(rounded), outer - inner, 5.0f));
	CHECK(AllVerticesInside(rounded, rect));
	CHECK(IsConsistent(rounded));
}

TEST(DrawList, ThickBorderBecomesFilled)
{
	DrawList list = MakeList();
	list.AddRect({ 0, 0, 10, 10 }, White, 0.0f, 50.0f);
	CHECK(IsNear(TotalArea(list), 100.0f, 0.01f));
}

TEST(DrawList, ResetClearsEverything)
{
	DrawList list = MakeList();
	list.PushClipRect({ 0, 0, 10, 10 });
	list.AddRectFilled({ 0, 0, 5, 5 }, White);
	list.Reset({ White1, { 0.5f, 0.5f } }, Screen);
	CHECK(list.IsEmpty());
	CHECK(list.GetCommands().empty());
	CHECK(list.GetClipRect() == Screen);
}

TEST(DrawData, WhiteTextureIsRequestedOnce)
{
	Context context;
	context.BeginFrame(0.0f, { 800, 600 });
	context.EndFrame();
	REQUIRE(context.GetDrawData().textureRequests.size() == 1);
	const TextureRequest request = context.GetDrawData().textureRequests[0];
	CHECK(IsLibraryTexture(request.id));
	CHECK(request.pixels != nullptr && request.rowPitch == request.width * 4);

	context.BeginFrame(0.0f, { 800, 600 });
	context.GetDrawList().AddRectFilled({ 0, 0, 10, 10 }, White);
	context.EndFrame();
	CHECK(context.GetDrawData().textureRequests.empty());
}

TEST(DrawData, CollectsFrameResult)
{
	Context context;
	context.BeginFrame(0.0f, { 800, 600 });
	context.GetDrawList().AddRectFilled({ 0, 0, 10, 10 }, White);
	context.GetDrawList().AddRectFilled({ 900, 0, 10, 10 }, White);    // 화면 밖
	context.EndFrame();
	const DrawData& data = context.GetDrawData();
	REQUIRE(data.lists.size() == 1);
	CHECK(data.totalVertices == 4);
	CHECK(data.totalIndices == 6);
	CHECK((data.displaySize == Vec2{ 800, 600 }));

	context.BeginFrame(0.0f, { 800, 600 });
	context.EndFrame();
	CHECK(context.GetDrawData().lists.empty());
	CHECK(context.GetDrawData().totalIndices == 0);
}

// 렌더 스레드에 넘긴 뒤 원본이 다음 프레임으로 넘어가거나 사라져도 그대로여야 한다
TEST(DrawData, SnapshotOutlivesFrame)
{
	auto context = std::make_unique<Context>();
	Font* font = context->AddFont(Test::BuildTestFont(), Test::TestFontSize);
	REQUIRE(font != nullptr);
	const auto build = [&](Vec2 _size, const char* _text)
	{
		context->BeginFrame(0.0f, _size);
		context->GetDrawList().AddRectFilled({ 0, 0, 10, 10 }, White);
		context->GetDrawList().PushClipRect({ 5, 5, 50, 50 });
		context->GetDrawList().AddText(*font, { 5, 5 }, White, _text);
		context->GetDrawList().PopClipRect();
		if (const WindowScope window(*context, "W"); window)
			Text(*context, _text);
		context->EndFrame();
	};
	const auto packPixels = [](const TextureRequest& _request)
	{
		std::vector<std::uint8_t> packed;
		for (std::uint32_t y = 0; y < _request.height; ++y)
		{
			const std::uint8_t* row = _request.pixels + static_cast<std::size_t>(y) * _request.rowPitch;
			packed.insert(packed.end(), row, row + _request.width * 4);
		}
		return packed;
	};

	build({ 800, 600 }, "A");    // 텍스처를 만든다
	build({ 800, 600 }, "AB?");  // 텍스처의 일부만 바꾸므로 줄 간격이 영역의 너비와 다르다
	const DrawData& source = context->GetDrawData();
	REQUIRE(source.lists.size() >= 2 && source.textureRequests.size() == 1);
	REQUIRE(source.textureRequests[0].rowPitch != source.textureRequests[0].width * 4);

	std::vector<std::vector<Vertex>> vertices;
	std::vector<std::vector<Index>> indices;
	std::vector<std::vector<DrawCommand>> commands;
	for (const DrawList* list : source.lists)
	{
		vertices.emplace_back(list->GetVertices().begin(), list->GetVertices().end());
		indices.emplace_back(list->GetIndices().begin(), list->GetIndices().end());
		commands.emplace_back(list->GetCommands().begin(), list->GetCommands().end());
	}
	const TextureRequest request = source.textureRequests[0];
	const std::vector<std::uint8_t> pixels = packPixels(request);
	const std::uint32_t totalVertices = source.totalVertices, totalIndices = source.totalIndices;

	DrawDataSnapshot snapshot(source);
	build({ 100, 100 }, "?");
	context.reset();

	const DrawData& copy = snapshot.Get();
	CHECK((copy.displaySize == Vec2{ 800, 600 }));
	CHECK(copy.totalVertices == totalVertices && copy.totalIndices == totalIndices);
	REQUIRE(copy.lists.size() == vertices.size());
	for (std::size_t i = 0; i < copy.lists.size(); ++i)
	{
		const DrawList& list = *copy.lists[i];
		CHECK(std::ranges::equal(list.GetVertices(), vertices[i], [](const Vertex& _a, const Vertex& _b) { return _a.position == _b.position && _a.uv == _b.uv && _a.color == _b.color; }));
		CHECK(std::ranges::equal(list.GetIndices(), indices[i]));
		CHECK(std::ranges::equal(list.GetCommands(), commands[i], [](const DrawCommand& _a, const DrawCommand& _b)
			{ return _a.texture == _b.texture && _a.clipRect == _b.clipRect && _a.firstIndex == _b.firstIndex && _a.indexCount == _b.indexCount; }));
	}
	REQUIRE(copy.textureRequests.size() == 1);
	const TextureRequest& copied = copy.textureRequests[0];
	CHECK(copied.kind == request.kind && copied.id == request.id && copied.x == request.x && copied.y == request.y);
	CHECK(copied.width == request.width && copied.height == request.height && copied.rowPitch == request.width * 4);
	CHECK(packPixels(copied) == pixels);

	snapshot.SetDisplaySize({ 640, 480 });
	CHECK((snapshot.Get().displaySize == Vec2{ 640, 480 }));
}

TEST(DrawList, GradientChangesAlongDirection)
{
	constexpr Rect Box = { 10, 20, 30, 40 };
	for (const Direction direction : { Direction::Row, Direction::Column })
	{
		DrawList list = MakeList();
		list.AddRectGradient(Box, White, Black, direction);
		CHECK(IsConsistent(list));
		CHECK(list.GetVertices().size() == 4);
		for (const Vertex& vertex : list.GetVertices())
		{
			const bool isEnd = direction == Direction::Row ? vertex.position.x == Box.Right() : vertex.position.y == Box.Bottom();
			CHECK(vertex.color == (isEnd ? Black : White));
		}
	}

	// 한쪽만 투명하면 그린다
	DrawList list = MakeList();
	list.AddRectGradient(Box, Transparent, Transparent, Direction::Row);
	CHECK(list.IsEmpty());
	list.AddRectGradient(Box, Transparent, Black, Direction::Row);
	CHECK(!list.IsEmpty());
}

namespace
{
	// 흐려지는 가장자리까지 색의 짙기로 센 넓이. 삼각형 안에서는 세 점의 평균이다.
	float CoveredArea(const DrawList& _list)
	{
		const auto vertices = _list.GetVertices();
		const auto indices = _list.GetIndices();
		float area = 0.0f;
		for (std::size_t i = 0; i + 2 < indices.size(); i += 3)
		{
			const Vertex& a = vertices[indices[i]];
			const Vertex& b = vertices[indices[i + 1]];
			const Vertex& c = vertices[indices[i + 2]];
			const float alpha = static_cast<float>(a.color.A() + b.color.A() + c.color.A()) / (3.0f * 255.0f);
			area += std::abs(Vec2::Cross(b.position - a.position, c.position - a.position)) * 0.5f * alpha;
		}
		return area;
	}
}

TEST(DrawList, LineCoversLengthTimesThickness)
{
	DrawList list = MakeList();
	list.AddLine({ 100, 100 }, { 160, 180 }, White, 4.0f);    // 길이 100
	CHECK(IsNear(CoveredArea(list), 400.0f, 1.0f));
	CHECK(IsConsistent(list));

	DrawList thin = MakeList();
	thin.AddLine({ 100, 100 }, { 200, 100 }, White, 0.2f);
	CHECK(IsNear(CoveredArea(thin), 100.0f, 1.0f));    // 1픽셀보다 가늘어지지 않는다
}

TEST(DrawList, ClosedPolylineKeepsWidthAtCorners)
{
	const Vec2 square[] = { { 100, 100 }, { 200, 100 }, { 200, 200 }, { 100, 200 } };
	DrawList list = MakeList();
	list.AddPolyline(square, White, 2.0f, true);
	CHECK(IsNear(CoveredArea(list), 102.0f * 102.0f - 98.0f * 98.0f, 1.0f));
	CHECK(AllVerticesInside(list, { 98.5f, 98.5f, 103, 103 }));

	const Vec2 repeated[] = { { 100, 100 }, { 100, 100 }, { 200, 100 }, { 200, 200 }, { 200, 200 }, { 100, 200 }, { 100, 100 } };
	DrawList same = MakeList();
	same.AddPolyline(repeated, White, 2.0f, true);    // 겹친 점은 없는 것과 같다
	CHECK(same.GetVertices().size() == list.GetVertices().size());
	CHECK(IsNear(CoveredArea(same), CoveredArea(list), 0.01f));
}

TEST(DrawList, SharpPolylineCornerIsLimited)
{
	const Vec2 spike[] = { { 100, 100 }, { 300, 101 }, { 100, 102 } };
	DrawList list = MakeList();
	list.AddPolyline(spike, White, 4.0f);
	CHECK(AllVerticesInside(list, { 90, 90, 220, 22 }));

	const Vec2 back[] = { { 100, 100 }, { 300, 100 }, { 100, 100 } };
	DrawList turned = MakeList();
	turned.AddPolyline(back, White, 4.0f);
	CHECK(AllVerticesInside(turned, { 90, 90, 220, 22 }));
}

TEST(DrawList, ConvexFillIgnoresWinding)
{
	const Vec2 clockwise[] = { { 100, 100 }, { 200, 100 }, { 100, 200 } };
	const Vec2 counterClockwise[] = { { 100, 100 }, { 100, 200 }, { 200, 100 } };
	for (const std::span<const Vec2> points : { std::span<const Vec2>(clockwise), std::span<const Vec2>(counterClockwise) })
	{
		DrawList list = MakeList();
		list.AddConvexFilled(points, White);
		CHECK(IsNear(CoveredArea(list), 5000.0f, 5.0f));
		CHECK(IsConsistent(list));
	}
}

TEST(DrawList, InvisiblePathsAddNothing)
{
	DrawList list = MakeList();
	const Vec2 same[] = { { 10, 10 }, { 10, 10 }, { 10, 10 } };
	const Vec2 outside[] = { { -50, 10 }, { -10, 10 }, { -10, 50 } };
	list.AddPolyline(same, White, 2.0f, true);
	list.AddPolyline({}, White);
	list.AddConvexFilled(same, White);
	list.AddPolyline(outside, White);
	list.AddConvexFilled(outside, White);
	list.AddLine({ 0, 0 }, { 10, 10 }, Transparent);
	CHECK(list.IsEmpty());
	CHECK(list.GetVertices().empty());
}
