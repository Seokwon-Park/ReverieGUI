#pragma once
#include <initializer_list>
#include <string_view>
#include <utility>
#include <vector>

#include "ReverieGUI/Layout.h"
#include "ReverieGUI/WidgetId.h"

namespace Reverie
{
	class Context;

	// 창을 붙여 두는 배치. 창이 든 칸이거나, 여러 칸을 한 방향으로 나란히 놓은 것이다. 한 칸에 든 창들은 탭으로 겹친다.
	//
	//   context.SetDockLayout(DockNode::Row(
	//   {
	//       DockNode::Column({ DockNode::Window("장면", 3), DockNode::Window("###Log") }, 2),
	//       DockNode::Tabs({ "속성", "스타일" }),
	//   }));
	struct DockNode
	{
		std::vector<WidgetId> windows;                       // 있으면 창이 든 칸이고 children은 쓰지 않는다. 탭의 순서다
		WidgetId              selected = InvalidWidgetId;    // 맨 앞의 탭. windows에 없으면 첫 번째다
		Direction             direction = Direction::Row;
		float                 weight = 1.0f;                 // 형제들과 자리를 나누는 비율
		std::vector<DockNode> children;

		// _title은 WindowScope에 주는 것과 같다. 제목이 바뀌는 창은 "###Id"만 적어도 된다.
		[[nodiscard]] static DockNode Window(std::string_view _title, float _weight = 1.0f)
		{
			return Tabs({ _title }, _weight);
		}
		[[nodiscard]] static DockNode Tabs(std::initializer_list<std::string_view> _titles, float _weight = 1.0f)
		{
			DockNode node;
			node.weight = _weight;
			for (const std::string_view title : _titles)
				node.windows.push_back(HashId(GetIdPart(title), InvalidWidgetId));
			return node;
		}
		[[nodiscard]] static DockNode Row(std::vector<DockNode> _children, float _weight = 1.0f) { return Split(Direction::Row, std::move(_children), _weight); }
		[[nodiscard]] static DockNode Column(std::vector<DockNode> _children, float _weight = 1.0f) { return Split(Direction::Column, std::move(_children), _weight); }

	private:
		[[nodiscard]] static DockNode Split(Direction _direction, std::vector<DockNode> _children, float _weight)
		{
			DockNode node;
			node.direction = _direction;
			node.weight = _weight;
			node.children = std::move(_children);
			return node;
		}
	};

	// 배치에 든 창들이 놓이는 자리. 레이아웃의 남은 공간을 모두 쓴다.
	// 칸 사이를 끌면 양옆 두 칸의 크기가 바뀐다. 닫힌 창의 자리는 옆의 칸이 쓰고, 다시 열면 돌려준다.
	// 붙은 창의 제목 줄을 끌면 떨어진다. 떠 있는 창을 끄는 동안 붙일 수 있는 곳에 표시가 나오고, 그 위에 놓으면 붙는다.
	// 칸의 가운데에 놓으면 탭으로 겹친다. 탭을 옆으로 끌면 순서가 바뀌고, 탭 줄 밖으로 끌면 그 창만 떨어진다.
	// 떠 있는 창은 언제나 붙은 창보다 앞에 있고, 제목 줄이 이 자리의 위로 나가지 않아서 메뉴 바를 가리지 않는다.
	//
	//   context.BeginLayout("Main", context.GetDisplayRect(), { .direction = Direction::Column });
	//   DrawMenuBar(context);
	//   DockSpace(context);
	//   context.EndLayout();
	//
	//   {
	//       const WindowScope scene(context, "장면");    // 배치에 있으면 그 자리에 나온다
	//   }
	//
	// 창보다 먼저 부른다. 부르지 않은 프레임에는 모든 창이 떠 있다. 한 프레임에 한 번, 창 밖의 레이아웃에서만 쓸 수 있다.
	void DockSpace(Context& _context);
}
