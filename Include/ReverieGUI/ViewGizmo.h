#pragma once
#include <array>
#include <optional>
#include <string_view>

#include "ReverieGUI/Types.h"

namespace Reverie
{
	class Context;

	struct ViewGizmoDesc
	{
		// 카메라의 축. 월드에서의 방향이고 길이는 1이다. 왼손 좌표계와 오른손 좌표계를 모두 쓸 수 있다
		Vec3 right = { 1.0f, 0.0f, 0.0f };
		Vec3 up = { 0.0f, 1.0f, 0.0f };
		Vec3 forward = { 0.0f, 0.0f, 1.0f };

		float size = 80.0f;    // 큐브와 튀어나온 축이 어느 쪽으로 돌아도 들어가는 정사각형

		// 조각과 조각 사이의 색. 반투명해서 뒤의 씬이 비친다
		Color pieceColor = Color::FromBytes(244, 245, 248, 205);
		Color bodyColor = Color::FromBytes(24, 27, 32, 120);

		// 양수 쪽은 이 색의 축이 튀어나오고 끝에 X, Y, Z가 적힌다. 음수 쪽은 가운데 조각에 옅게 칠하기만 한다
		std::array<Color, 3> axisColors = { Color::FromBytes(228, 74, 74), Color::FromBytes(122, 196, 72), Color::FromBytes(74, 134, 236) };
	};

	struct ViewGizmoState
	{
		std::optional<Vec3> direction;    // 조각을 누른 프레임에만 있다. 카메라가 이쪽을 보게 하면 누른 조각이 정면에 온다
		Vec2                orbit;        // 이번 프레임에 끌어서 돌린 각도(라디안). 오른쪽과 아래로 끌면 양수다
		bool                held = false; // 누르고 있다. 끌기 시작한 때의 중심을 기억하는 데 쓴다
	};

	// 카메라가 어느 쪽을 보는지 보여 주는 3x3 큐브. 조각을 누르면 그쪽에서 보고 끌면 돌린다.
	// 튀어나온 축의 끝을 누르면 그 축에서 본다. 큐브 뒤로 나온 것도 누를 수 있다.
	// 가운데 조각은 면, 나머지는 모서리와 꼭짓점의 방향이다. 모서리와 꼭짓점의 조각은 이웃한 면의 것과 함께 하나다.
	// 카메라는 앱의 것이라 여기서 바꾸지 않는다. 큐브가 없는 빈 곳은 뒤의 위젯이 마우스를 받는다.
	//   const ViewGizmoState view = ViewGizmo(context, "Camera", { .right = camera.right, .up = camera.up, .forward = camera.forward });
	//   if (view.direction)
	//       camera.LookAlong(*view.direction);
	//   camera.Orbit(view.orbit.x, view.orbit.y);
	ViewGizmoState ViewGizmo(Context& _context, std::string_view _label, const ViewGizmoDesc& _desc);
}
