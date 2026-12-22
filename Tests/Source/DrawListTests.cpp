#include <cmath>

#include "ReverieGUI/ReverieGUI.h"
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
