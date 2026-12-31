#include "ReverieGUI/DrawList.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>

#include "ReverieGUI/Core.h"
#include "ReverieGUI/Font.h"
#include "ReverieGUI/Layout.h"
#include "ReverieGUI/Utf8.h"

namespace Reverie
{
	namespace
	{
		constexpr float MinRounding = 0.5f;   // 이보다 작으면 눈에 보이지 않으므로 각진 사각형으로 그린다

		// 모서리 하나(90도)를 선분 몇 개로 나눌지. 실제 원호와 0.15픽셀 넘게 벗어나지 않게 한다.
		int CalculateCornerSegments(float _radius)
		{
			if (_radius <= MinRounding)
				return 0;

			constexpr float MaxError = 0.15f;
			const float angle = 2.0f * std::acos(1.0f - MaxError / _radius);
			return std::max(2, static_cast<int>(std::ceil(std::numbers::pi_v<float> * 0.5f / angle)));
		}

		// 왼쪽 위 모서리부터 시계 방향. 점은 항상 (_segments + 1) * 4개다.
		void BuildOutline(std::vector<Vec2>& _points, const Rect& _rect, float _radius, int _segments)
		{
			constexpr float HalfPi = std::numbers::pi_v<float> * 0.5f;
			const float left = _rect.x + _radius;
			const float top = _rect.y + _radius;
			const float right = _rect.Right() - _radius;
			const float bottom = _rect.Bottom() - _radius;
			const Vec2 centers[4] = { { left, top }, { right, top }, { right, bottom }, { left, bottom } };

			_points.clear();
			for (int corner = 0; corner < 4; ++corner)
			{
				for (int i = 0; i <= _segments; ++i)
				{
					const float t = _segments > 0 ? static_cast<float>(i) / static_cast<float>(_segments) : 0.0f;
					const float angle = HalfPi * (static_cast<float>(corner) + 2.0f + t);   // y가 아래라 각도가 늘면 시계 방향
					_points.push_back(centers[corner] + Vec2(std::cos(angle), std::sin(angle)) * _radius);
				}
			}
		}

		Color WithoutAlpha(Color _color) { return { _color.rgba & 0x00FFFFFFu }; }

		float ClampRounding(const Rect& _rect, float _rounding)
		{
			const float radius = std::min(_rounding, std::min(_rect.w, _rect.h) * 0.5f);
			return radius > MinRounding ? radius : 0.0f;
		}
	}

	void DrawList::Reset(WhitePixel _white, const Rect& _fullClip, const PixelGrid& _pixels)
	{
		white = _white;
		pixels = _pixels;
		vertices.clear();
		indices.clear();
		commands.clear();
		clipStack.assign(1, _fullClip);
		opacity = 1.0f;
	}

	Color DrawList::Fade(Color _color) const
	{
		if (opacity == 1.0f)
			return _color;
		const float alpha = std::clamp(static_cast<float>(_color.A()) * opacity, 0.0f, 255.0f);
		return Color::FromBytes(_color.R(), _color.G(), _color.B(), static_cast<std::uint8_t>(alpha + 0.5f));
	}

	void DrawList::SetFullClip(const Rect& _fullClip)
	{
		RV_ASSERT(clipStack.size() == 1 && "PushClipRect 안에서는 바깥 클립을 바꿀 수 없다");
		clipStack.front() = _fullClip;
	}

	void DrawList::MoveOrigin(const Rect& _area)
	{
		for (Vertex& vertex : vertices)
			vertex.position = { vertex.position.x - _area.x, vertex.position.y - _area.y };
		for (DrawCommand& command : commands)
		{
			const Rect& clip = command.clipRect;
			command.clipRect = Rect{ clip.x - _area.x, clip.y - _area.y, clip.w, clip.h }.Intersect({ 0.0f, 0.0f, _area.w, _area.h });
		}
	}

	void DrawList::PushClipRect(const Rect& _rect)
	{
		clipStack.push_back(_rect.Intersect(clipStack.back()));
	}

	void DrawList::PopClipRect()
	{
		RV_ASSERT(clipStack.size() > 1 && "PushClipRect보다 PopClipRect를 많이 불렀다");
		if (clipStack.size() > 1)
			clipStack.pop_back();
	}

	void DrawList::AddRectFilled(const Rect& _rect, Color _color, float _rounding)
	{
		_color = Fade(_color);
		if (_color.A() != 0 && !IsClipped(_rect))
			FillRect(pixels.ToPixels(_rect), _color, _rounding * pixels.scale);
	}

	void DrawList::FillRect(const Rect& _rect, Color _color, float _rounding)
	{
		const float radius = ClampRounding(_rect, _rounding);
		if (radius == 0.0f)
		{
			AddQuad(white.texture, _rect, { white.uv.x, white.uv.y, 0.0f, 0.0f }, _color);
			return;
		}

		BuildOutline(outline, _rect, radius, CalculateCornerSegments(radius));

		const Index base = static_cast<Index>(vertices.size());
		const Index count = static_cast<Index>(outline.size());
		for (const Vec2& point : outline)
			vertices.push_back({ point, white.uv, _color });

		for (Index i = 1; i + 1 < count; ++i)   // 볼록 다각형이라 첫 점에서 부채꼴로 채우면 된다
			AddIndices(white.texture, { base, base + i, base + i + 1 });
	}

	void DrawList::AddRect(const Rect& _rect, Color _color, float _rounding, float _thickness)
	{
		_color = Fade(_color);
		if (_color.A() == 0 || _thickness <= 0.0f || IsClipped(_rect))
			return;

		const Rect rect = pixels.ToPixels(_rect);
		const float thickness = pixels.ToPixelLength(_thickness);
		const float rounding = _rounding * pixels.scale;

		// 안쪽이 남지 않을 만큼 두꺼우면 채운 것과 같다
		if (thickness * 2.0f >= std::min(rect.w, rect.h))
		{
			FillRect(rect, _color, rounding);
			return;
		}

		// 바깥 윤곽과 안쪽 윤곽 사이를 띠로 잇는다. 겹치는 삼각형이 없어서 반투명 색도 얼룩지지 않는다.
		const float radius = ClampRounding(rect, rounding);
		const int segments = CalculateCornerSegments(radius);
		const Rect inner = { rect.x + thickness, rect.y + thickness, rect.w - thickness * 2.0f, rect.h - thickness * 2.0f };
		BuildOutline(outline, rect, radius, segments);
		BuildOutline(innerOutline, inner, std::max(0.0f, radius - thickness), segments);

		const Index base = static_cast<Index>(vertices.size());
		const Index count = static_cast<Index>(outline.size());
		for (Index i = 0; i < count; ++i)
		{
			vertices.push_back({ outline[i], white.uv, _color });
			vertices.push_back({ innerOutline[i], white.uv, _color });
		}
		for (Index i = 0; i < count; ++i)
		{
			const Index current = base + i * 2;
			const Index next = base + (i + 1) % count * 2;
			AddIndices(white.texture, { current, next, next + 1, current, next + 1, current + 1 });
		}
	}

	void DrawList::AddRectGradient(const Rect& _rect, Color _from, Color _to, Direction _direction)
	{
		_from = Fade(_from);
		_to = Fade(_to);
		if ((_from.A() == 0 && _to.A() == 0) || IsClipped(_rect))
			return;

		const Index base = static_cast<Index>(vertices.size());
		AddQuad(white.texture, pixels.ToPixels(_rect), { white.uv.x, white.uv.y, 0.0f, 0.0f }, _from);
		vertices[base + (_direction == Direction::Row ? 1 : 3)].color = _to;
		vertices[base + 2].color = _to;
	}

	bool DrawList::BuildPath(std::span<const Vec2> _points, bool _closed)
	{
		// 겹친 점은 방향이 없다
		constexpr float MinDistanceSq = 0.0001f;
		outline.clear();
		for (const Vec2& source : _points)
		{
			const Vec2 point = source * pixels.scale;
			if (outline.empty() || Vec2::DistanceSq(outline.back(), point) > MinDistanceSq)
				outline.push_back(point);
		}
		while (_closed && outline.size() > 1 && Vec2::DistanceSq(outline.back(), outline.front()) <= MinDistanceSq)
			outline.pop_back();

		const std::size_t count = outline.size();
		if (count < 2)
			return false;

		Vec2 low = outline[0];
		Vec2 high = outline[0];
		for (const Vec2& point : outline)
		{
			low = Vec2::Min(low, point);
			high = Vec2::Max(high, point);
		}
		const Rect clip = pixels.ToPixels(clipStack.back());
		if (clip.IsEmpty() || high.x < clip.x || low.x > clip.Right() || high.y < clip.y || low.y > clip.Bottom())
			return false;

		const auto getNormal = [this](std::size_t _from, std::size_t _to)
		{
			const Vec2 direction = (outline[_to] - outline[_from]).Normalized();
			return Vec2(-direction.y, direction.x);
		};
		pathOffsets.clear();
		for (std::size_t i = 0; i < count; ++i)
		{
			const bool hasBefore = _closed || i > 0;
			const bool hasAfter = _closed || i + 1 < count;
			const Vec2 before = hasBefore ? getNormal((i + count - 1) % count, i) : getNormal(i, i + 1);
			const Vec2 after = hasAfter ? getNormal(i, (i + 1) % count) : before;

			// 꺾인 곳에서도 양쪽 선의 폭이 같도록 늘린다. 뾰족한 곳은 끝없이 길어지므로 2배까지만 늘린다.
			const Vec2 sum = before + after;
			const float lengthSq = sum.LengthSq();
			const float scale = lengthSq > 1.0f ? 2.0f / lengthSq : 2.0f / std::max(std::sqrt(lengthSq), 0.001f);
			pathOffsets.push_back(lengthSq > 0.0001f ? sum * scale : after);
		}
		return true;
	}

	void DrawList::AddLine(Vec2 _from, Vec2 _to, Color _color, float _thickness)
	{
		const Vec2 points[] = { _from, _to };
		AddPolyline(points, _color, _thickness);
	}

	void DrawList::AddPolyline(std::span<const Vec2> _points, Color _color, float _thickness, bool _closed)
	{
		_color = Fade(_color);
		if (_color.A() == 0 || _thickness <= 0.0f || !BuildPath(_points, _closed))
			return;

		// 선을 가로질러 [투명, 불투명, 불투명, 투명]의 네 점을 두고 다음 점의 것과 잇는다
		const float half = std::max(_thickness * pixels.scale, 1.0f) * 0.5f;
		const Color edge = WithoutAlpha(_color);
		const Index base = static_cast<Index>(vertices.size());
		const Index count = static_cast<Index>(outline.size());
		for (Index i = 0; i < count; ++i)
		{
			vertices.push_back({ outline[i] - pathOffsets[i] * (half + 0.5f), white.uv, edge });
			vertices.push_back({ outline[i] - pathOffsets[i] * (half - 0.5f), white.uv, _color });
			vertices.push_back({ outline[i] + pathOffsets[i] * (half - 0.5f), white.uv, _color });
			vertices.push_back({ outline[i] + pathOffsets[i] * (half + 0.5f), white.uv, edge });
		}
		for (Index i = 0; i < (_closed ? count : count - 1); ++i)
		{
			const Index current = base + i * 4;
			const Index next = base + (i + 1) % count * 4;
			for (Index side = 0; side < 3; ++side)
				AddIndices(white.texture, { current + side, next + side, next + side + 1, current + side, next + side + 1, current + side + 1 });
		}
	}

	void DrawList::AddConvexFilled(std::span<const Vec2> _points, Color _color)
	{
		_color = Fade(_color);
		if (_color.A() == 0 || _points.size() < 3 || !BuildPath(_points, true) || outline.size() < 3)
			return;

		float area = 0.0f;
		for (std::size_t i = 0; i < outline.size(); ++i)
			area += Vec2::Cross(outline[i], outline[(i + 1) % outline.size()]);
		const float outward = area > 0.0f ? -0.5f : 0.5f;    // 도는 방향에 따라 pathOffsets가 안쪽이나 바깥쪽을 본다

		const Color edge = WithoutAlpha(_color);
		const Index base = static_cast<Index>(vertices.size());
		const Index count = static_cast<Index>(outline.size());
		for (Index i = 0; i < count; ++i)
		{
			vertices.push_back({ outline[i] - pathOffsets[i] * outward, white.uv, _color });
			vertices.push_back({ outline[i] + pathOffsets[i] * outward, white.uv, edge });
		}
		for (Index i = 1; i + 1 < count; ++i)
			AddIndices(white.texture, { base, base + i * 2, base + (i + 1) * 2 });
		for (Index i = 0; i < count; ++i)
		{
			const Index current = base + i * 2;
			const Index next = base + (i + 1) % count * 2;
			AddIndices(white.texture, { current, next, next + 1, current, next + 1, current + 1 });
		}
	}

	void DrawList::AddImage(TextureId _texture, const Rect& _rect, const Rect& _uv, Color _tint)
	{
		RV_ASSERT(_texture != InvalidTexture);
		_tint = Fade(_tint);
		if (_texture == InvalidTexture || _tint.A() == 0 || IsClipped(_rect))
			return;

		AddQuad(_texture, pixels.ToPixels(_rect), _uv, _tint);
	}

	void DrawList::AddText(Font& _font, Vec2 _topLeft, Color _color, std::string_view _text)
	{
		_color = Fade(_color);
		if (_color.A() == 0)
			return;

		// 작은 글자는 픽셀에 정확히 맞아야 번지지 않는다
		const Rect clip = pixels.ToPixels(clipStack.back());
		const float left = std::round(_topLeft.x * pixels.scale);
		const float height = std::round(_font.GetHeight() * pixels.scale);
		const float ascent = std::round(_font.GetAscent() * pixels.scale);
		const float lineSpacing = std::round(_font.GetLineSpacing() * pixels.scale);
		float top = std::round(_topLeft.y * pixels.scale);
		float pen = left;

		for (std::size_t offset = 0; offset < _text.size();)
		{
			// 보이지 않는 줄은 글자를 굽지도 않고 건너뛴다. 긴 목록을 스크롤할 때 효과가 크다.
			if (top >= clip.Bottom())
				return;
			if (top + height <= clip.y)
			{
				const std::size_t lineEnd = _text.find('\n', offset);
				if (lineEnd == std::string_view::npos)
					return;
				offset = lineEnd;
			}

			const char32_t codepoint = DecodeUtf8(_text, offset);
			if (codepoint == U'\n')
			{
				pen = left;
				top += lineSpacing;
				continue;
			}

			const Glyph& glyph = _font.GetGlyph(codepoint);
			if (glyph.texture != InvalidTexture)
			{
				const Rect rect = { std::round(pen) + glyph.box.x, top + ascent + glyph.box.y, glyph.box.w, glyph.box.h };
				if (!rect.Intersect(clip).IsEmpty())
					AddQuad(glyph.texture, rect, glyph.uv, _color);
			}
			pen += glyph.advance;
		}
	}

	void DrawList::AddTextOnPlane(Font& _font, Vec2 _topLeft, Vec2 _axisX, Vec2 _axisY, Color _color, std::string_view _line)
	{
		_color = Fade(_color);
		if (_color.A() == 0 || clipStack.back().IsEmpty())
			return;

		const Vec2 origin = _topLeft * pixels.scale;
		const float ascent = _font.GetAscent() * pixels.scale;
		float pen = 0.0f;
		for (std::size_t offset = 0; offset < _line.size();)
		{
			const Glyph& glyph = _font.GetGlyph(DecodeUtf8(_line, offset));
			if (glyph.texture != InvalidTexture)
			{
				const auto place = [&](float _x, float _y) { return origin + _axisX * (pen + _x) + _axisY * (ascent + _y); };
				const Rect& box = glyph.box;
				const Rect& uv = glyph.uv;
				const Index base = static_cast<Index>(vertices.size());
				vertices.push_back({ place(box.x, box.y), { uv.x, uv.y }, _color });
				vertices.push_back({ place(box.Right(), box.y), { uv.Right(), uv.y }, _color });
				vertices.push_back({ place(box.Right(), box.Bottom()), { uv.Right(), uv.Bottom() }, _color });
				vertices.push_back({ place(box.x, box.Bottom()), { uv.x, uv.Bottom() }, _color });
				AddIndices(glyph.texture, { base, base + 1, base + 2, base, base + 2, base + 3 });
			}
			pen += glyph.advance;
		}
	}

	void DrawList::AddIndices(TextureId _texture, std::initializer_list<Index> _indices)
	{
		const Rect clip = pixels.ToPixels(clipStack.back());
		if (commands.empty() || commands.back().texture != _texture || !(commands.back().clipRect == clip))
			commands.push_back({ clip, _texture, static_cast<std::uint32_t>(indices.size()), 0 });

		indices.insert(indices.end(), _indices);
		commands.back().indexCount += static_cast<std::uint32_t>(_indices.size());
	}

	void DrawList::AddQuad(TextureId _texture, const Rect& _rect, const Rect& _uv, Color _color)
	{
		const Index base = static_cast<Index>(vertices.size());
		vertices.push_back({ { _rect.x, _rect.y }, { _uv.x, _uv.y }, _color });
		vertices.push_back({ { _rect.Right(), _rect.y }, { _uv.Right(), _uv.y }, _color });
		vertices.push_back({ { _rect.Right(), _rect.Bottom() }, { _uv.Right(), _uv.Bottom() }, _color });
		vertices.push_back({ { _rect.x, _rect.Bottom() }, { _uv.x, _uv.Bottom() }, _color });
		AddIndices(_texture, { base, base + 1, base + 2, base, base + 2, base + 3 });
	}

	// ---------------------------------------------------------------- DrawDataSnapshot

	DrawDataSnapshot::DrawDataSnapshot(const DrawData& _source)
		: data(_source)
	{
		lists.reserve(_source.lists.size());
		for (const DrawList*& list : data.lists)
			list = &lists.emplace_back(*list);

		std::size_t size = 0;
		for (const TextureRequest& request : _source.textureRequests)
			size += static_cast<std::size_t>(request.width) * request.height * 4;
		pixels.resize(size);

		std::uint8_t* destination = pixels.data();
		for (TextureRequest& request : data.textureRequests)
		{
			const std::uint8_t* source = request.pixels;
			const std::uint32_t sourcePitch = request.rowPitch;
			request.pixels = destination;
			request.rowPitch = request.width * 4;
			for (std::uint32_t y = 0; y < request.height; ++y)
			{
				std::memcpy(destination, source + static_cast<std::size_t>(y) * sourcePitch, request.rowPitch);
				destination += request.rowPitch;
			}
		}
	}
}
