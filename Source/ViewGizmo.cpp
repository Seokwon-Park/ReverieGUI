#include "ReverieGUI/ViewGizmo.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <ranges>
#include <utility>
#include <vector>

#include "WidgetStyle.h"

namespace Reverie
{
	namespace
	{
		// 큐브 한 변의 절반을 1로 본 길이
		constexpr float PieceEdge = 1.0f / 3.0f;    // 가운데 조각이 끝나는 곳
		constexpr float PieceGap = 0.05f;           // 조각과 그 칸의 경계 사이
		constexpr float PieceRounding = 0.09f;
		constexpr float BodyRounding = 0.14f;

		constexpr float AxisLength = 1.5f;          // 큐브의 중심에서 축 끝의 공까지
		constexpr float BallRadius = 0.34f;
		constexpr float StickWidth = 0.18f;

		constexpr float HalfSize = 0.268f;      // 전체 크기에 대한 큐브 한 변의 절반
		constexpr float DragStart = 4.0f;       // 이만큼 움직이면 누른 것이 아니라 끄는 것이다
		constexpr float DragSpeed = 0.012f;     // 1만큼 끌 때 도는 각도(라디안)

		// 누를 수 있는 곳 26개 중 하나. 축마다 -1, 0, 1이고, 0이 아닌 축이 하나면 면, 둘이면 모서리, 셋이면 꼭짓점이다
		using Region = std::array<int, 3>;
		constexpr Region NoRegion = { 0, 0, 0 };

		Vec3 ToVector(const Region& _region) { return { static_cast<float>(_region[0]), static_cast<float>(_region[1]), static_cast<float>(_region[2]) }; }
		int ToSide(float _value) { return _value > PieceEdge ? 1 : _value < -PieceEdge ? -1 : 0; }

		Color Mix(Color _from, Color _to, float _amount)
		{
			const auto channel = [&](std::uint8_t _a, std::uint8_t _b) { return static_cast<std::uint8_t>(static_cast<float>(_a) + (static_cast<float>(_b) - static_cast<float>(_a)) * _amount); };
			return Color::FromBytes(channel(_from.R(), _to.R()), channel(_from.G(), _to.G()), channel(_from.B(), _to.B()), _from.A());
		}

		struct Face
		{
			int  axis = 0;
			int  side = 1;
			Vec3 normal;
			Vec3 right;    // 밖에서 볼 때 오른쪽과 위쪽
			Vec3 up;
		};

		// 카메라의 축으로 본 큐브. 원근은 없다
		struct Cube
		{
			ViewGizmoDesc desc;
			Vec2          center;
			float         half = 0.0f;

			Cube(const ViewGizmoDesc& _desc, const Rect& _rect)
				: desc(_desc), center(_rect.x + _rect.w * 0.5f, _rect.y + _rect.h * 0.5f), half(_desc.size * HalfSize)
			{
			}

			[[nodiscard]] Vec2 ToScreen(const Vec3& _direction) const { return Vec2(Vec3::Dot(_direction, desc.right), -Vec3::Dot(_direction, desc.up)) * half; }
			[[nodiscard]] float GetFacing(const Vec3& _normal) const { return -Vec3::Dot(_normal, desc.forward); }    // 1이면 정면, 0 이하면 보이지 않는다

			[[nodiscard]] Face GetFace(int _axis, int _side) const
			{
				// 왼손 좌표계와 오른손 좌표계는 밖에서 본 오른쪽이 서로 반대다
				const float hand = Vec3::Dot(Vec3::Cross(desc.up, desc.forward), desc.right) < 0.0f ? -1.0f : 1.0f;
				const float side = static_cast<float>(_side);
				Face face = { _axis, _side };
				face.normal[static_cast<std::size_t>(_axis)] = side;
				face.up = _axis == 1 ? Vec3(0.0f, 0.0f, side * hand) : Vec3(0.0f, 1.0f, 0.0f);
				face.right = Vec3::Cross(face.up, -face.normal) * hand;
				return face;
			}

			// 보이는 면은 많아야 셋이고 서로 가리지 않는다
			template <typename Function>
			void ForEachVisibleFace(Function&& _function) const
			{
				for (int axis = 0; axis < 3; ++axis)
				{
					for (const int side : { 1, -1 })
					{
						if (const Face face = GetFace(axis, side); GetFacing(face.normal) > 0.01f)
							_function(face);
					}
				}
			}

			// 양수 쪽으로 튀어나온 축의 끝. _axis를 향한 면이 보이면 큐브의 앞에, 아니면 뒤에 있다
			[[nodiscard]] Vec2 GetBall(int _axis) const { return center + ToScreen(GetAxis(_axis) * AxisLength); }
			[[nodiscard]] bool IsBallInFront(int _axis) const { return GetFacing(GetAxis(_axis)) > 0.01f; }

			[[nodiscard]] static Vec3 GetAxis(int _axis)
			{
				Vec3 axis;
				axis[static_cast<std::size_t>(_axis)] = 1.0f;
				return axis;
			}

			// 뒤에 있는 것부터
			[[nodiscard]] std::array<int, 3> GetSortedAxes() const
			{
				std::array<int, 3> axes = { 0, 1, 2 };
				std::ranges::sort(axes, [this](int _a, int _b) { return GetFacing(GetAxis(_a)) < GetFacing(GetAxis(_b)); });
				return axes;
			}

			// 겹친 곳에서는 앞에 보이는 것이다
			[[nodiscard]] Region Find(Vec2 _point) const
			{
				const Region front = FindBall(_point, true);
				if (front != NoRegion)
					return front;
				const Region piece = FindPiece(_point);
				return piece != NoRegion ? piece : FindBall(_point, false);
			}

			[[nodiscard]] Region FindBall(Vec2 _point, bool _inFront) const
			{
				Region found = NoRegion;
				for (const int axis : GetSortedAxes())
				{
					if (IsBallInFront(axis) != _inFront || Vec2::Distance(_point, GetBall(axis)) > BallRadius * half)
						continue;
					found = NoRegion;
					found[static_cast<std::size_t>(axis)] = 1;
				}
				return found;
			}

			[[nodiscard]] Region FindPiece(Vec2 _point) const
			{
				Region found = NoRegion;
				ForEachVisibleFace([&](const Face& _face)
				{
					const Vec2 right = ToScreen(_face.right);
					const Vec2 up = ToScreen(_face.up);
					const float area = Vec2::Cross(right, up);
					if (std::abs(area) < 0.001f)
						return;
					const Vec2 offset = _point - center - ToScreen(_face.normal);
					const float x = Vec2::Cross(offset, up) / area;
					const float y = Vec2::Cross(right, offset) / area;
					if (std::abs(x) > 1.0f || std::abs(y) > 1.0f)
						return;

					found = GetRegion(_face, ToSide(x), ToSide(y));
				});
				return found;
			}

			// 면의 조각 하나가 속한 곳. _x와 _y는 -1, 0, 1이다
			[[nodiscard]] static Region GetRegion(const Face& _face, int _x, int _y)
			{
				const Vec3 region = _face.normal + _face.right * static_cast<float>(_x) + _face.up * static_cast<float>(_y);
				return { static_cast<int>(std::round(region.x)), static_cast<int>(std::round(region.y)), static_cast<int>(std::round(region.z)) };
			}
		};

		// 점들을 모두 감싸는 볼록한 다각형
		std::vector<Vec2> FindHull(std::vector<Vec2> _points)
		{
			std::ranges::sort(_points, [](Vec2 _a, Vec2 _b) { return _a.x != _b.x ? _a.x < _b.x : _a.y < _b.y; });
			std::vector<Vec2> hull;
			const auto addSide = [&hull](const auto& _side)
			{
				const std::size_t start = hull.size();
				for (const Vec2& point : _side)
				{
					while (hull.size() >= start + 2 && Vec2::Cross(hull.back() - hull[hull.size() - 2], point - hull[hull.size() - 2]) <= 0.0f)
						hull.pop_back();
					hull.push_back(point);
				}
				hull.pop_back();    // 다음 쪽의 첫 점이다
			};
			addSide(_points);
			addSide(std::views::reverse(_points));
			return hull;
		}

		// 조각 사이로 보이는 몸통. 꼭짓점이 둥근 큐브의 윤곽이다
		void DrawBody(DrawList& _draw, const Cube& _cube, Color _color)
		{
			constexpr int Segments = 16;
			constexpr float Corner = 1.0f - BodyRounding;
			std::vector<Vec2> points;
			for (int corner = 0; corner < 8; ++corner)
			{
				const Vec3 position = { (corner & 1) != 0 ? Corner : -Corner, (corner & 2) != 0 ? Corner : -Corner, (corner & 4) != 0 ? Corner : -Corner };
				for (int i = 0; i < Segments; ++i)
				{
					const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / Segments;
					points.push_back(_cube.center + _cube.ToScreen(position) + Vec2(std::cos(angle), std::sin(angle)) * (BodyRounding * _cube.half));
				}
			}
			_draw.AddConvexFilled(FindHull(std::move(points)), _color);
		}

		// _x와 _y는 면에서 조각의 칸이고 -1, 0, 1이다
		void DrawPiece(DrawList& _draw, const Cube& _cube, const Face& _face, int _x, int _y, Color _color)
		{
			constexpr int Segments = 3;
			constexpr float Half = PieceEdge - PieceGap - PieceRounding;    // 둥근 모서리의 중심까지
			const Vec2 center = { static_cast<float>(_x) * PieceEdge * 2.0f, static_cast<float>(_y) * PieceEdge * 2.0f };
			std::array<Vec2, 4 * (Segments + 1)> outline;
			std::size_t count = 0;
			for (int corner = 0; corner < 4; ++corner)
			{
				const Vec2 side = { corner == 0 || corner == 3 ? Half : -Half, corner < 2 ? Half : -Half };
				for (int i = 0; i <= Segments; ++i)
				{
					const float angle = 0.5f * std::numbers::pi_v<float> * (static_cast<float>(corner) + static_cast<float>(i) / Segments);
					const Vec2 point = center + side + Vec2(std::cos(angle), std::sin(angle)) * PieceRounding;
					outline[count++] = _cube.center + _cube.ToScreen(_face.normal + _face.right * point.x + _face.up * point.y);
				}
			}
			_draw.AddConvexFilled(outline, _color);
		}

		void DrawBall(DrawList& _draw, const Cube& _cube, int _axis, const Region& _marked, bool _held, Font* _font)
		{
			constexpr std::string_view Names[3] = { "X", "Y", "Z" };
			constexpr int Segments = 24;
			Region region = NoRegion;
			region[static_cast<std::size_t>(_axis)] = 1;
			const Color axisColor = _cube.desc.axisColors[static_cast<std::size_t>(_axis)];
			const Color color = region == _marked ? Mix(axisColor, White, _held ? 0.25f : 0.45f) : axisColor;

			const Vec2 center = _cube.GetBall(_axis);
			_draw.AddLine(_cube.center + _cube.ToScreen(Cube::GetAxis(_axis)), center, color, StickWidth * _cube.half);
			std::array<Vec2, Segments> outline;
			for (int i = 0; i < Segments; ++i)
			{
				const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / Segments;
				outline[static_cast<std::size_t>(i)] = center + Vec2(std::cos(angle), std::sin(angle)) * (BallRadius * _cube.half);
			}
			_draw.AddConvexFilled(outline, color);
			if (_font == nullptr)
				return;

			// 공에 들어가면 또렷하도록 원래 크기로, 아니면 줄여서 적는다
			const Color textColor = Color::FromBytes(20, 20, 20);
			const Vec2 size = _font->MeasureText(Names[_axis]);
			const float scale = BallRadius * _cube.half * 2.6f / size.y;
			if (scale >= 1.0f)
				_draw.AddText(*_font, center - size * 0.5f, textColor, Names[_axis]);
			else
				_draw.AddTextOnPlane(*_font, center - size * (0.5f * scale), { scale, 0.0f }, { 0.0f, scale }, textColor, Names[_axis]);
		}

		void DrawBalls(DrawList& _draw, const Cube& _cube, bool _inFront, const Region& _marked, bool _held, Font* _font)
		{
			for (const int axis : _cube.GetSortedAxes())
			{
				if (_cube.IsBallInFront(axis) == _inFront)
					DrawBall(_draw, _cube, axis, _marked, _held, _font);
			}
		}

		void DrawFace(DrawList& _draw, const Cube& _cube, const Face& _face, const Region& _marked, bool _held, const Theme& _theme)
		{
			const Color axisColor = _cube.desc.axisColors[static_cast<std::size_t>(_face.axis)];
			const float shadow = (1.0f - _cube.GetFacing(_face.normal)) * 0.3f;    // 비스듬한 면일수록 어두워서 면끼리 구별된다
			for (int y = -1; y <= 1; ++y)
			{
				for (int x = -1; x <= 1; ++x)
				{
					const bool isCenter = x == 0 && y == 0;
					const bool isMarked = _cube.GetRegion(_face, x, y) == _marked;
					const Color base = !isCenter ? _cube.desc.pieceColor : _face.side > 0 ? axisColor : Mix(_cube.desc.pieceColor, axisColor, 0.35f);
					const Color color = isMarked ? (_held ? _theme.selection : _theme.accent) : base;
					DrawPiece(_draw, _cube, _face, x, y, isMarked ? color : Mix(color, Black, shadow));
				}
			}
		}
	}

	ViewGizmoState ViewGizmo(Context& _context, std::string_view _label, const ViewGizmoDesc& _desc)
	{
		const WidgetId id = _context.GetId(_label);
		const InputState& input = _context.GetInput();
		const LayoutRect last = _context.GetLayoutRect(id).value_or(LayoutRect{});
		const Region under = last.rect.IsEmpty() ? NoRegion : Cube(_desc, last.rect).Find(input.mousePosition);
		const ButtonState button = _context.ButtonBehavior(id, under != NoRegion ? last.visible : Rect{});

		ViewGizmoState state;
		state.held = button.held;
		bool isDragged = false;
		if (_context.GetActiveId() == id)
		{
			// 누른 뒤로 움직인 거리
			double& distance = _context.GetActiveValue();
			if (!input.IsPressed(MouseButton::Left))
				distance += input.mouseDelta.Length();
			isDragged = distance >= DragStart;
			if (isDragged)
				state.orbit = input.mouseDelta * DragSpeed;
			else if (button.clicked)
				state.direction = -ToVector(under).Normalized();
		}

		const Theme& theme = _context.GetTheme();
		const Region marked = button.hovered && !isDragged ? under : NoRegion;
		const BoxScope box(_context, { .width = Size::Fixed(_desc.size), .height = Size::Fixed(_desc.size) }, id);
		_context.SetBoxDrawing([desc = _desc, marked, held = button.held, theme, font = _context.GetDefaultFont()](DrawList& _draw, const Rect& _rect)
		{
			const Cube cube(desc, _rect);
			DrawBalls(_draw, cube, false, marked, held, font);
			DrawBody(_draw, cube, desc.bodyColor);
			cube.ForEachVisibleFace([&](const Face& _face) { DrawFace(_draw, cube, _face, marked, held, theme); });
			DrawBalls(_draw, cube, true, marked, held, font);
		});
		return state;
	}
}
