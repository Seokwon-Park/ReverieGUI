#include <type_traits>

#include "ReverieGUI/ReverieGUI.h"
#include "TestFramework.h"

using namespace Reverie;

static_assert(!std::is_copy_constructible_v<Context>);
static_assert(!std::is_move_constructible_v<Context>);

TEST(Context, StartsOutsideFrame)
{
	const Context context;
	CHECK(!context.IsInFrame());
	CHECK(context.GetFrameCount() == 0);
	CHECK(context.GetDisplayRect().IsEmpty());
}

TEST(Context, FrameStoresDisplayAndTime)
{
	Context context;
	context.BeginFrame(0.25f, { 800, 600 });
	CHECK(context.IsInFrame());
	CHECK(context.GetFrameCount() == 1);
	CHECK(context.GetDeltaTime() == 0.25f);
	CHECK((context.GetDisplaySize() == Vec2{ 800, 600 }));
	CHECK((context.GetDisplayRect() == Rect{ 0, 0, 800, 600 }));
	context.EndFrame();
	CHECK(!context.IsInFrame());
}

TEST(Context, ResizeAppliesOnNextFrame)
{
	Context context;
	context.BeginFrame(0.0f, { 800, 600 });
	context.EndFrame();
	context.BeginFrame(0.0f, { 1024, 768 });
	CHECK((context.GetDisplaySize() == Vec2{ 1024, 768 }));
	CHECK(context.GetFrameCount() == 2);
	context.EndFrame();
}

TEST(Context, NegativeInputsBecomeZero)
{
	Context context;
	context.BeginFrame(-1.0f, { -5, 600 });
	CHECK(context.GetDeltaTime() == 0.0f);
	CHECK((context.GetDisplaySize() == Vec2{ 0, 600 }));
	CHECK(context.GetDisplayRect().IsEmpty());
	context.EndFrame();
}

TEST(Context, ContextsAreIndependent)
{
	Context a;
	Context b;
	a.BeginFrame(0.0f, { 100, 100 });
	CHECK(a.IsInFrame());
	CHECK(!b.IsInFrame());
	CHECK(b.GetFrameCount() == 0);
	a.EndFrame();
}
