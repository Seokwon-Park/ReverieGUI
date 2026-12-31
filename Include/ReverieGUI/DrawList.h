#pragma once
#include <cstdint>
#include <initializer_list>
#include <span>
#include <string_view>
#include <vector>

#include "ReverieGUI/Texture.h"
#include "ReverieGUI/Types.h"

namespace Reverie
{
	class Font;
	enum class Direction : std::uint8_t;    // Layout.h

	// ---------------------------------------------------------------- 그리기 데이터

	// 백엔드의 정점 입력과 배치가 같다: float2 위치, float2 uv, R8G8B8A8_UNORM 색
	struct Vertex
	{
		Vec2  position;   // 화면 픽셀
		Vec2  uv;
		Color color;
	};
	static_assert(sizeof(Vertex) == 20);

	using Index = std::uint32_t;

	// 텍스처와 클립이 같은 도형을 묶은 것. 드로우 콜 하나가 된다.
	struct DrawCommand
	{
		Rect          clipRect;
		TextureId     texture = InvalidTexture;
		std::uint32_t firstIndex = 0;   // 같은 DrawList의 인덱스 배열 안에서의 위치
		std::uint32_t indexCount = 0;
	};

	// ---------------------------------------------------------------- DrawList

	// 도형을 정점, 인덱스, 명령으로 쌓는다. 먼저 넣은 것이 아래에 그려진다.
	class DrawList
	{
	public:
		// 단색 도형이 쓰는 흰 픽셀. 단색도 텍스처를 쓰므로 셰이더가 하나로 끝난다.
		struct WhitePixel
		{
			TextureId texture = InvalidTexture;
			Vec2      uv;
		};

		// 내용을 비우고 새 프레임을 시작한다. 메모리는 유지한다. Context가 부른다.
		// 받는 좌표는 모두 위젯과 같은 단위이고, 결과는 _pixels에 따라 화면 픽셀로 바뀌어 쌓인다.
		void Reset(WhitePixel _white, const Rect& _fullClip, const PixelGrid& _pixels = {});

		// 가장 바깥 클립을 바꾼다. 앞에서 그린 것에는 영향이 없다. 자리가 나중에 정해지는 창과 팝업에 Context가 쓴다.
		void SetFullClip(const Rect& _fullClip);

		// 다 그린 뒤에 _area의 왼쪽 위가 원점이 되게 옮긴다. _area는 화면 픽셀이다. 별도의 OS 창에 그릴 것에 Context가 쓴다.
		void MoveOrigin(const Rect& _area);

		// 클립. 항상 바깥 클립과 겹치는 부분만 남는다.
		void PushClipRect(const Rect& _rect);
		void PopClipRect();
		[[nodiscard]] const Rect& GetClipRect() const { return clipStack.back(); }
		[[nodiscard]] std::size_t GetClipDepth() const { return clipStack.size(); }   // 1이면 Push한 것이 없다

		// 직접 그리는 것을 화면 픽셀에 맞출 때 쓴다
		[[nodiscard]] const PixelGrid& GetPixelGrid() const { return pixels; }

		// 이 뒤로 그리는 모든 것의 불투명도에 곱한다. Reset하면 1이다. DisabledScope가 쓴다.
		void SetOpacity(float _opacity) { opacity = _opacity; }
		[[nodiscard]] float GetOpacity() const { return opacity; }

		// 도형. 테두리 두께는 사각형 안쪽으로 들어가고 화면에서 정수 픽셀이 된다.
		void AddRectFilled(const Rect& _rect, Color _color, float _rounding = 0.0f);
		void AddRect(const Rect& _rect, Color _color, float _rounding = 0.0f, float _thickness = 1.0f);
		void AddRectGradient(const Rect& _rect, Color _from, Color _to, Direction _direction);    // Row면 왼쪽에서 오른쪽, Column이면 위에서 아래로 바뀐다

		// 선과 다각형. 사각형과 달리 비스듬해도 계단이 보이지 않게 가장자리 1픽셀이 흐려진다.
		// 선은 점들의 가운데를 지나고 1픽셀보다 가늘어지지 않는다. _closed면 끝점과 첫 점도 잇는다.
		void AddLine(Vec2 _from, Vec2 _to, Color _color, float _thickness = 1.0f);
		void AddPolyline(std::span<const Vec2> _points, Color _color, float _thickness = 1.0f, bool _closed = false);
		void AddConvexFilled(std::span<const Vec2> _points, Color _color);    // 볼록해야 한다. 도는 방향은 상관없다

		void AddImage(TextureId _texture, const Rect& _rect, const Rect& _uv = { 0.0f, 0.0f, 1.0f, 1.0f }, Color _tint = White);

		// UTF-8 텍스트. _topLeft는 첫 줄의 왼쪽 위이고 '\n'으로 줄을 바꾼다.
		// 크기는 Font::MeasureText와 같다.
		void AddText(Font& _font, Vec2 _topLeft, Color _color, std::string_view _text);

		// 비스듬한 면에 적힌 것처럼 기울이고 늘린 한 줄. _axisX와 _axisY는 글자에서 오른쪽과 아래로 1만큼 간 것이 화면에서 움직이는 거리다.
		// 픽셀에 맞추지 않으므로 AddText보다 흐리다.
		void AddTextOnPlane(Font& _font, Vec2 _topLeft, Vec2 _axisX, Vec2 _axisY, Color _color, std::string_view _line);

		// 결과
		[[nodiscard]] std::span<const Vertex>      GetVertices() const { return vertices; }
		[[nodiscard]] std::span<const Index>       GetIndices() const { return indices; }
		[[nodiscard]] std::span<const DrawCommand> GetCommands() const { return commands; }
		[[nodiscard]] bool                         IsEmpty() const { return indices.empty(); }

	private:
		[[nodiscard]] bool  IsClipped(const Rect& _rect) const { return _rect.Intersect(clipStack.back()).IsEmpty(); }
		[[nodiscard]] Color Fade(Color _color) const;    // opacity를 곱한다. 색을 받는 함수가 맨 먼저 한 번만 부른다

		// 여기부터 받는 좌표는 모두 화면 픽셀이다. BuildPath만 단위를 바꾸는 일까지 한다.
		// 배칭 규칙은 여기에만 있다. 텍스처나 클립이 바뀔 때만 명령을 새로 만든다.
		void AddIndices(TextureId _texture, std::initializer_list<Index> _indices);
		void AddQuad(TextureId _texture, const Rect& _rect, const Rect& _uv, Color _color);
		[[nodiscard]] bool BuildPath(std::span<const Vec2> _points, bool _closed);    // outline에 점을, pathOffsets에 옆으로 1픽셀 가는 벡터를 채운다

		void FillRect(const Rect& _rect, Color _color, float _rounding);

		WhitePixel               white;
		PixelGrid                pixels;
		float                    opacity = 1.0f;
		std::vector<Vertex>      vertices;
		std::vector<Index>       indices;
		std::vector<DrawCommand> commands;
		std::vector<Rect>        clipStack = { Rect{} };
		std::vector<Vec2>        outline;        // 둥근 사각형을 만들 때 쓰는 임시 꼭짓점
		std::vector<Vec2>        innerOutline;
		std::vector<Vec2>        pathOffsets;
	};

	// ---------------------------------------------------------------- DrawData

	// 한 프레임의 결과 전체. 백엔드는 이것만 받는다. 다음 BeginFrame 전까지 유효하다.
	struct DrawData
	{
		Vec2                         displaySize;       // 화면 픽셀
		std::vector<const DrawList*> lists;             // 앞에서부터 그린다. 비어 있는 것은 없다
		std::uint32_t                totalVertices = 0;
		std::uint32_t                totalIndices = 0;

		// 그리기 전에 처리한다. 한 번만 나오므로 화면을 그리지 않는 프레임에도 처리해야 한다.
		std::vector<TextureRequest>  textureRequests;
	};

	// ---------------------------------------------------------------- DrawDataSnapshot

	// DrawData의 복사본. 다른 스레드에서 그리는 동안 다음 프레임을 만들 수 있게 한다.
	// 한 프레임도 빠뜨리지 말고 만든 순서대로 그려야 한다. 텍스처 요청은 한 번만 나온다.
	//
	//   context.EndFrame();
	//   auto snapshot = std::make_unique<DrawDataSnapshot>(context.GetDrawData());
	//   renderThread.Push([snapshot = std::move(snapshot)] { renderer.Render(snapshot->Get()); });
	class DrawDataSnapshot
	{
	public:
		explicit DrawDataSnapshot(const DrawData& _source);

		// 안의 포인터가 자신을 가리킨다
		DrawDataSnapshot(const DrawDataSnapshot&) = delete;
		DrawDataSnapshot& operator=(const DrawDataSnapshot&) = delete;

		[[nodiscard]] const DrawData& Get() const { return data; }

		// 만든 뒤에 창의 크기가 바뀌었을 때 부른다. UI는 늘어나지 않고 왼쪽 위를 기준으로 잘리거나 여백이 생긴다.
		void SetDisplaySize(Vec2 _size) { data.displaySize = _size; }

	private:
		DrawData                  data;
		std::vector<DrawList>     lists;
		std::vector<std::uint8_t> pixels;    // 텍스처 요청의 픽셀을 빈틈없이 이어 붙인 것
	};
}
