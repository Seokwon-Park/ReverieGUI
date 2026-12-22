#include <cstring>
#include <type_traits>

#include "ReverieGUI/Types.h"
#include "TestFramework.h"

using namespace Reverie;

// 정점 버퍼에 그대로 들어가므로 float 두 개와 배치가 같아야 한다
static_assert(sizeof(Vec2) == 2 * sizeof(float) && std::is_trivially_copyable_v<Vec2>);

// 컴파일 시점에 계산할 수 있어야 스타일 상수를 constexpr로 둘 수 있다
static_assert(Vec2(1.0f, 2.0f) + Vec2(3.0f, 4.0f) == Vec2(4.0f, 6.0f));
static_assert(Rect{ 0, 0, 10, 10 }.Contains(Vec2(5.0f, 5.0f)));

TEST(Vec2, Arithmetic)
{
	CHECK((Vec2{ 1, 2 } + Vec2{ 3, 4 } == Vec2{ 4, 6 }));
	CHECK((Vec2{ 3, 4 } - Vec2{ 1, 2 } == Vec2{ 2, 2 }));
	CHECK((Vec2{ 1, 2 } * 3.0f == Vec2{ 3, 6 }));

	Vec2 v = { 1, 1 };
	v += { 2, 3 };
	CHECK((v == Vec2{ 3, 4 }));
	v -= { 1, 1 };
	CHECK((v == Vec2{ 2, 3 }));
	CHECK((Vec2{ 3, 4 }.Length() == 5.0f));
}

TEST(Rect, ContainsIncludesTopLeftOnly)
{
	const Rect rect = { 10, 20, 30, 40 };
	CHECK(rect.Contains({ 10, 20 }));
	CHECK(rect.Contains({ 39.5f, 59.5f }));
	CHECK(!rect.Contains({ 40, 30 }));    // 오른쪽 경계
	CHECK(!rect.Contains({ 20, 60 }));    // 아래 경계
	CHECK(!rect.Contains({ 9, 30 }));
}

TEST(Rect, TouchingRectsDoNotShareBoundary)
{
	const Rect left = { 0, 0, 10, 10 };
	const Rect right = { 10, 0, 10, 10 };
	const Vec2 boundary = { 10, 5 };
	CHECK(!left.Contains(boundary));
	CHECK(right.Contains(boundary));
}

TEST(Rect, IntersectOverlapping)
{
	const Rect a = { 0, 0, 200, 200 };
	const Rect b = { 100, 150, 300, 300 };
	CHECK((a.Intersect(b) == Rect{ 100, 150, 100, 50 }));
	CHECK(a.Intersect(b) == b.Intersect(a));
}

TEST(Rect, IntersectDisjointIsEmpty)
{
	const Rect a = { 0, 0, 10, 10 };
	const Rect b = { 50, 50, 10, 10 };
	const Rect result = a.Intersect(b);
	CHECK(result.IsEmpty());
	CHECK(result.w == 0.0f && result.h == 0.0f);    // 음수 크기가 나오면 안 된다
}

TEST(Color, MemoryOrderIsRgba)
{
	const Color color = Color::FromBytes(1, 2, 3, 4);
	std::uint8_t bytes[4] = {};
	static_assert(sizeof(Color) == sizeof(bytes));
	std::memcpy(bytes, &color, sizeof(bytes));
	CHECK(bytes[0] == 1 && bytes[1] == 2 && bytes[2] == 3 && bytes[3] == 4);
	CHECK(color.R() == 1 && color.G() == 2 && color.B() == 3 && color.A() == 4);
}

TEST(Color, FromFloatsRoundsAndClamps)
{
	CHECK(Color::FromFloats(1, 1, 1) == White);
	CHECK(Color::FromFloats(0, 0, 0) == Black);
	CHECK((Color::FromFloats(2.0f, -1.0f, 0.5f) == Color::FromBytes(255, 0, 128)));
	CHECK(Color{} == White);
}
