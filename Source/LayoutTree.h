#pragma once
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "ReverieGUI/Layout.h"
#include "ReverieGUI/WidgetId.h"

namespace Reverie
{
	class DrawList;
	class Font;

	// 상자를 선언만 받아 두었다가 한꺼번에 크기와 위치를 계산하고 그린다.
	//
	// 노드는 부모가 자식보다 앞에 오도록 배열에 쌓인다.
	// 그래서 뒤에서부터 훑으면 자식이 먼저, 앞에서부터 훑으면 부모가 먼저 처리된다.
	//
	// 계산은 모두 화면 픽셀로 한다. 받을 때 바꾸고 LayoutRect를 만들 때 되돌린다.
	// 그래야 배율이 1.25 같은 값이어도 크기의 합이 딱 맞아서, 넘치지 않은 것이 넘친 것으로 보이지 않는다.
	class LayoutTree
	{
	public:
		using DrawFunction = std::function<void(DrawList&, const Rect&)>;

		struct Node
		{
			WidgetId id = InvalidWidgetId;
			BoxDesc  desc;             // 화면 픽셀. 테두리 두께와 둥글기는 DrawList가 바꾸므로 받은 그대로다

			int parent = -1;
			int firstChild = -1;
			int lastChild = -1;
			int next = -1;
			int childCount = 0;

			// 글자 노드만 쓴다. 글자는 textBuffer 안에 있다.
			Font*       font = nullptr;
			std::size_t textBegin = 0;
			std::size_t textLength = 0;
			Color       textColor;
			bool        wrap = false;

			float opacity = 1.0f;     // 이 노드가 그리는 것에만 곱한다. 자식은 저마다 가진다
			int   drawing = -1;       // drawings의 번호
			bool  scrolls = false;
			float scroll = 0.0f;      // 자식을 위로 미는 거리. 이것만 받은 단위 그대로다. Compute가 내용의 끝을 넘지 않게 자른다

			// 계산 결과. result만 빼고 화면 픽셀이다. [0]은 가로, [1]은 세로
			float      size[2] = {};
			float      minSize[2] = {};    // Grow가 이보다 작아지지 않는다
			float      position[2] = {};
			Rect       rect;
			Rect       bounds;             // 넘친 자식까지 포함한 범위
			LayoutRect result;
		};

		// 비우고 뿌리 상자를 연다. 뿌리의 크기는 _desc가 아니라 _rect가 정한다.
		void Begin(WidgetId _id, const Rect& _rect, const BoxDesc& _desc, const PixelGrid& _pixels);

		// 뿌리의 크기를 _desc가 정한다. 크기가 정해지면 _place가 그 크기를 받아 왼쪽 위의 위치를 돌려준다.
		// 팝업처럼 크기를 알아야 놓을 곳을 정할 수 있는 것에 쓴다.
		using PlaceFunction = std::function<Vec2(Vec2)>;
		void BeginFloating(WidgetId _id, const BoxDesc& _desc, PlaceFunction _place, const PixelGrid& _pixels);

		void Open(WidgetId _id, const BoxDesc& _desc, float _opacity);
		void Close();
		void AddText(Font& _font, std::string_view _text, Color _color, bool _wrap, float _opacity);

		void SetDrawing(DrawFunction _draw);   // 지금 열린 상자
		void SetScroll(float _offset);         // 지금 열린 상자. 넘친 자식을 세로로 민다

		void Compute();
		void Draw(DrawList& _drawList);   // LayoutRect::visible도 여기서 정해진다

		[[nodiscard]] std::size_t              GetDepth() const { return openStack.size(); }   // 1이면 뿌리만 열려 있다
		[[nodiscard]] const std::vector<Node>& GetNodes() const { return nodes; }

	private:
		int  Append(Node&& _node);
		void MeasurePass(int _axis);
		void GrowPass(int _axis);
		void ShareSpace(const Node& _parent, int _axis);
		void WrapPass();
		void PositionPass();
		void DrawNode(int _index, DrawList& _drawList);

		[[nodiscard]] std::string_view GetText(const Node& _node) const
		{
			return std::string_view(textBuffer).substr(_node.textBegin, _node.textLength);
		}

		[[nodiscard]] BoxDesc ToPixels(const BoxDesc& _desc) const;

		PixelGrid     pixels;
		PlaceFunction place;    // 비어 있으면 Begin이 정한 위치를 쓴다
		std::vector<Node> nodes;
		std::vector<int>  openStack;
		std::vector<DrawFunction> drawings;   // 쓰는 상자가 적어서 노드에 넣지 않는다
		std::vector<int>  growers;       // ShareSpace의 임시 목록
		std::string       textBuffer;    // 모든 글자를 이어 둔 것. 프레임마다 메모리를 다시 잡지 않는다
		std::string       wrapped;       // WrapPass의 임시 버퍼
	};
}
