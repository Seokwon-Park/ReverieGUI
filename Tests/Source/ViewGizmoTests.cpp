#include <cmath>

#include "ReverieGUI/ReverieGUI.h"
#include "TestDesk.h"
#include "TestFont.h"
#include "TestFramework.h"

using namespace Reverie;
using Reverie::Test::Desk;

namespace
{
	// 한 변이 200이라 큐브 한 변의 절반은 53.6, 축 끝의 공까지는 80.4이다. 가운데는 (300, 300)이다.
	struct GizmoDesk : Desk
	{
		ViewGizmoDesc       desc;
		ViewGizmoState      state;
		std::optional<Vec3> direction;    // 마지막으로 누른 곳
		int                 clicks = 0;
		Vec2                orbit;        // 끈 각도의 합
		int                 behindClicks = 0;

		GizmoDesk()
		{
			desc.size = 200.0f;
			draw = [this]
			{
				context.BeginLayout("Test", { 200, 200, 200, 200 });
				const WidgetId behind = context.GetId("Behind");
				behindClicks += context.ButtonBehavior(behind).clicked;
				{
					const BoxScope box(context, { .width = Size::Grow(), .height = Size::Grow() }, behind);
					state = ViewGizmo(context, "Gizmo", desc);
				}
				context.EndLayout();
				if (state.direction)
				{
					direction = state.direction;
					++clicks;
				}
				orbit += state.orbit;
			};
			Frame();
			Frame();
		}

		// 요와 피치(도). 왼손 좌표계이고 피치가 양수면 아래를 본다
		void Look(float _yaw, float _pitch)
		{
			const float yaw = _yaw * 3.14159265f / 180.0f;
			const float pitch = _pitch * 3.14159265f / 180.0f;
			desc.forward = { std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch) };
			desc.right = { std::cos(yaw), 0.0f, -std::sin(yaw) };
			desc.up = Vec3::Cross(desc.forward, desc.right);
		}

		bool Picks(float _x, float _y, Vec3 _expected)
		{
			direction.reset();
			Click(_x, _y);
			return direction && Vec3::Distance(*direction, _expected.Normalized()) < 0.001f;
		}
	};
}

TEST(ViewGizmo, ClickPicksFaceEdgeAndCorner)
{
	GizmoDesk desk;    // +Z를 보므로 -Z 면이 정면이다
	CHECK(desk.Picks(300, 300, { 0, 0, 1 }));
	CHECK(desk.Picks(335, 300, { -1, 0, 1 }));     // 오른쪽 모서리는 +X에서 본다
	CHECK(desk.Picks(300, 265, { 0, -1, 1 }));     // 위쪽 모서리는 위에서 내려다본다
	CHECK(desk.Picks(265, 335, { 1, 1, 1 }));      // 왼쪽 아래 꼭짓점
	CHECK(desk.Picks(317, 300, { 0, 0, 1 }));      // 조각은 면을 셋으로 똑같이 나눈다
	CHECK(desk.Picks(322, 300, { -1, 0, 1 }));
	CHECK(desk.clicks == 6);
	CHECK(desk.orbit == Vec2{});
}

TEST(ViewGizmo, PicksVisibleFacesFromAnyView)
{
	GizmoDesk desk;
	desk.Look(45.0f, 35.264f);    // 꼭짓점이 정면에 온다
	CHECK(desk.Picks(300, 258, { 0, -1, 0 }));     // 위
	CHECK(desk.Picks(262, 322, { 1, 0, 0 }));      // 왼쪽에 보이는 것은 -X 면
	CHECK(desk.Picks(338, 322, { 0, 0, 1 }));      // 오른쪽은 -Z 면
	CHECK(desk.Picks(300, 300, { 1, -1, 1 }));

	desk.Look(0.0f, 90.0f);
	CHECK(desk.Picks(300, 300, { 0, -1, 0 }));
	CHECK(desk.Picks(300, 265, { 0, -1, -1 }));    // 화면 위쪽은 +Z 쪽 모서리다
}

TEST(ViewGizmo, ClickPicksAxisEnd)
{
	GizmoDesk desk;
	CHECK(desk.Picks(380, 300, { -1, 0, 0 }));    // +X에서 본다
	CHECK(desk.Picks(300, 220, { 0, -1, 0 }));

	desk.Look(20.0f, 0.0f);    // +X는 큐브의 뒤로 돌아갔지만 옆으로 나와 있다
	CHECK(desk.Picks(375, 300, { -1, 0, 0 }));
	desk.Look(-20.0f, 0.0f);
	CHECK(desk.Picks(375, 300, { -1, 0, 0 }));

	desk.Look(180.0f, 0.0f);    // +Z의 끝이 정면의 가운데를 가린다
	CHECK(desk.Picks(300, 300, { 0, 0, -1 }));
}

TEST(ViewGizmo, WorksInRightHandedWorld)
{
	GizmoDesk desk;    // -Z를 보고 +X가 오른쪽이다
	desk.desc.forward = { 0.0f, 0.0f, -1.0f };
	CHECK(desk.Picks(300, 300, { 0, 0, -1 }));
	CHECK(desk.Picks(335, 300, { -1, 0, -1 }));
	CHECK(desk.Picks(300, 265, { 0, -1, -1 }));
}

TEST(ViewGizmo, DragOrbitsWithoutClick)
{
	GizmoDesk desk;
	desk.Drag({ 300, 300 }, { 342, 279 });
	CHECK(desk.state.held);
	CHECK(std::abs(desk.orbit.x - 0.504f) < 0.001f && std::abs(desk.orbit.y + 0.252f) < 0.001f);

	desk.context.AddMousePosition({ 500, 279 });    // 큐브 밖으로 나가도 계속 돈다
	desk.Frame();
	CHECK(desk.orbit.x > 2.0f);
	desk.context.AddMousePosition({ 300, 300 });    // 제자리로 돌아와서 떼어도 누른 것이 아니다
	desk.Frame();
	desk.Release();
	CHECK(desk.clicks == 0);
	CHECK(!desk.state.held);
}

TEST(ViewGizmo, SmallMoveIsStillClick)
{
	GizmoDesk desk;
	desk.Drag({ 300, 300 }, { 302, 301 });
	desk.Release();
	CHECK(desk.clicks == 1);
	CHECK(desk.orbit == Vec2{});
}

TEST(ViewGizmo, EmptySpaceLeavesMouseToWidgetBehind)
{
	GizmoDesk desk;
	desk.Click(230, 230);
	CHECK(desk.behindClicks == 1 && desk.clicks == 0);
	desk.Click(300, 300);
	CHECK(desk.behindClicks == 1 && desk.clicks == 1);
}

TEST(ViewGizmo, SamePiecesAtAnyScale)
{
	for (const float scale : { 1.25f, 1.5f, 2.0f })
	{
		GizmoDesk desk;
		desk.display = { 1600, 1200 };    // 배율이 2여도 큐브가 화면 안에 있다
		desk.context.SetScale(scale);
		desk.Frame();
		desk.Frame();
		CHECK(desk.Picks(300 * scale, 300 * scale, { 0, 0, 1 }));    // 마우스의 위치는 화면 픽셀이다
		CHECK(desk.Picks(335 * scale, 300 * scale, { -1, 0, 1 }));
		CHECK(desk.Picks(265 * scale, 335 * scale, { 1, 1, 1 }));
	}
}

TEST(ViewGizmo, StaysInsideItsBox)
{
	GizmoDesk desk;
	int outside = 0;
	for (int yaw = 0; yaw < 360; yaw += 15)
	{
		for (int pitch = -90; pitch <= 90; pitch += 15)
		{
			desk.Look(static_cast<float>(yaw), static_cast<float>(pitch));
			desk.Frame();
			for (const DrawList* list : desk.context.GetDrawData().lists)
				for (const Vertex& vertex : list->GetVertices())
					outside += !Rect{ 200, 200, 200, 200 }.Contains(vertex.position);
		}
	}
	CHECK(outside == 0);
}

TEST(Text, OnPlaneFollowsAxes)
{
	Test::TestContext context;
	Font* font = context.AddFont(Test::BuildTestFont(), Test::TestFontSize);
	REQUIRE(font != nullptr);
	context.BeginFrame(0.0f, { 800, 600 });
	context.GetDrawList().AddTextOnPlane(*font, { 100, 50 }, { 0, 2 }, { -1, 0 }, White, "AB");    // 오른쪽으로 90도 돌리고 두 배로 늘린다
	context.EndFrame();
	const auto vertices = context.GetDrawData().lists[0]->GetVertices();
	REQUIRE(vertices.size() == 8);
	CHECK((vertices[0].position == Vec2{ 98, 52 }));     // A는 왼쪽 1, 위쪽 2에서 시작한다
	CHECK((vertices[2].position == Vec2{ 88, 68 }));
	CHECK((vertices[4].position == Vec2{ 92, 70 }));     // B는 10만큼 뒤에 온다
}
