#pragma once
#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "ReverieGUI/Dock.h"
#include "ReverieGUI/Types.h"

namespace Reverie
{
	enum class DockSide
	{
		Left,
		Top,
		Right,
		Bottom,
		Center,    // 탭으로 겹친다
	};

	// 도킹 배치의 계산. 창이나 입력은 모르고 사각형만 다룬다.
	class DockTree
	{
	public:
		// 나란한 두 칸의 사이. 배치를 바꾸거나 다시 놓기 전까지만 유효하다.
		struct Splitter
		{
			WidgetId  id = InvalidWidgetId;
			Direction direction = Direction::Row;    // Row면 좌우로 끈다
			Rect      rect;
		};

		struct Cell
		{
			WidgetId window = InvalidWidgetId;    // 맨 앞의 탭
			Rect     rect;
		};

		// 창이 보이면 최소 크기, 아니면 nullopt
		using MeasureWindow = std::function<std::optional<Vec2>(WidgetId)>;

		void Set(const DockNode& _layout);    // 빈 칸과 겹친 창을 버리고 방향이 같은 칸을 합친다
		[[nodiscard]] DockNode Get() const;

		void Select(WidgetId _window);                       // 맨 앞의 탭으로 정한다. 다음 Arrange부터 보인다
		void MoveTab(WidgetId _window, WidgetId _to);        // 같은 칸에 있는 _to의 자리로 옮긴다

		// 아래 둘을 부르면 다음 Arrange까지 모든 창의 자리가 없다
		void Remove(WidgetId _window);
		void Insert(WidgetId _window, WidgetId _target, DockSide _side);    // _target의 칸을 반으로 나눈다. InvalidWidgetId면 전체의 4분의 1을 쓴다

		void ClearRects();
		void Arrange(const Rect& _rect, float _gap, const MeasureWindow& _measure, const PixelGrid& _pixels = {});    // _gap은 픽셀에 맞춰서 준다

		[[nodiscard]] bool                Contains(WidgetId _window) const { return FindNode(root, _window) != nullptr; }
		[[nodiscard]] bool                IsSelected(WidgetId _window) const;

		// 마지막 Arrange의 결과. 자리를 받지 못했으면 값이 없거나 비어 있다
		[[nodiscard]] std::optional<Rect>       FindRect(WidgetId _window) const;        // 뒤에 가려진 탭도 앞의 탭과 같은 자리다
		[[nodiscard]] WidgetId                  GetFrontTab(WidgetId _window) const;     // _window가 있는 칸에서 보이는 탭
		[[nodiscard]] std::span<const WidgetId> GetTabs(WidgetId _window) const;         // _window가 있는 칸의 열려 있는 창들

		[[nodiscard]] const Rect&         GetSpace() const { return space; }
		[[nodiscard]] bool                IsEmpty() const { return !root.visible; }    // 보이는 창이 없다
		[[nodiscard]] std::optional<Cell> FindCell(Vec2 _point) const;

		[[nodiscard]] const std::vector<Splitter>& GetSplitters() const { return splitters; }

		// 사이의 앞쪽 끝을 _position으로 옮긴다. 바뀐 크기는 다음 Arrange에서 나온다.
		void MoveSplitter(std::size_t _index, float _position);

	private:
		struct Node
		{
			std::vector<WidgetId> windows;                       // 있으면 창이 든 칸이다
			WidgetId              selected = InvalidWidgetId;    // 닫혀 있어도 남아 있어서, 다시 열면 앞에 나온다
			Direction             direction = Direction::Row;
			float                 weight = 1.0f;
			std::vector<Node>     children;

			// Arrange의 결과
			std::vector<WidgetId> tabs;    // 열려 있는 창
			WidgetId              front = InvalidWidgetId;
			bool visible = false;
			Vec2 minSize;
			Rect rect;
		};

		// splitters와 순서가 같다
		struct Neighbors
		{
			Node*       parent = nullptr;
			std::size_t before = 0;
			std::size_t after = 0;
		};

		[[nodiscard]] static Node        Build(const DockNode& _source, std::vector<WidgetId>& _used);
		[[nodiscard]] static DockNode    Export(const Node& _node);
		[[nodiscard]] static const Node* FindNode(const Node& _node, WidgetId _window);
		[[nodiscard]] Node*              FindNode(WidgetId _window) { return const_cast<Node*>(FindNode(root, _window)); }
		[[nodiscard]] static const Node* FindNodeAt(const Node& _node, Vec2 _point);
		static void Measure(Node& _node, float _gap, const MeasureWindow& _measure);
		void Place(Node& _node, const Rect& _rect, float _gap, WidgetId _id);

		Node                   root;
		PixelGrid              pixels;
		Rect                   space;
		std::vector<Splitter>  splitters;
		std::vector<Neighbors> neighbors;
	};
}
