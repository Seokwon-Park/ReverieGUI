#pragma once
#include <string_view>

#include "ReverieGUI/Layout.h"
#include "ReverieGUI/WidgetId.h"

namespace Reverie
{
	class Context;

	struct TreeDesc
	{
		bool selected = false;
		bool leaf = false;           // 자식이 없다. 화살표를 그리지 않는다
		bool defaultOpen = false;    // 한 번도 펼치거나 접지 않았을 때의 상태
	};

	// 트리의 한 줄. 화살표를 누르면 펼치거나 접고, 나머지를 누르면 IsClicked로 알린다.
	// 펼쳐져 있으면 true이고 그 안에서 만든 줄은 자식이 되어 들여 쓴다. 무엇을 골랐는지는 앱이 기억한다.
	//   void DrawEntity(Context& context, Entity& entity)
	//   {
	//       const TreeScope node(context, entity.name, { .selected = &entity == selected, .leaf = entity.children.empty() });
	//       if (node.IsClicked())
	//           selected = &entity;
	//       if (node)
	//           for (Entity& child : entity.children)
	//               DrawEntity(context, child);
	//   }
	// 키보드로는 위아래 키로 옮겨 간 줄도 IsClicked로 알리고, 좌우 키로 펼치거나 접는다. 접힌 줄에서 왼쪽 키는 부모로 간다.
	// 라벨이 ID 범위도 된다. 이름이 바뀌거나 같은 이름이 있을 수 있으면 "이름###번호"로 준다.
	// 접힌 줄도 범위는 유지하므로 우클릭 메뉴처럼 줄마다 하나인 것은 그 안에 만들면 된다.
	class TreeScope
	{
	public:
		TreeScope(Context& _context, std::string_view _label, const TreeDesc& _desc = {});
		~TreeScope();
		TreeScope(const TreeScope&) = delete;
		TreeScope& operator=(const TreeScope&) = delete;

		[[nodiscard]] explicit operator bool() const { return open; }
		[[nodiscard]] bool     IsClicked() const { return clicked; }                // 더블클릭하면 두 번 모두 true
		[[nodiscard]] bool     IsDoubleClicked() const { return doubleClicked; }
		[[nodiscard]] WidgetId GetId() const { return id; }                         // IsRightClicked와 SetExpanded에 쓴다

	private:
		Context& context;
		WidgetId id;
		bool     open = false;
		bool     clicked = false;
		bool     doubleClicked = false;
	};

	struct SectionDesc
	{
		bool    defaultOpen = true;
		Padding padding = Padding::Symmetric(6.0f, 4.0f);    // 내용의 둘레
		float   gap = 4.0f;
	};

	// 제목을 누르면 접히는 구역. 펼쳐져 있으면 true이고 그 안의 위젯은 제목 아래에 세로로 놓인다.
	//   if (const SectionScope section(context, "변환"); section)
	//       DragFloat(context, "X", x);
	class SectionScope
	{
	public:
		SectionScope(Context& _context, std::string_view _label, const SectionDesc& _desc = {});
		~SectionScope();
		SectionScope(const SectionScope&) = delete;
		SectionScope& operator=(const SectionScope&) = delete;

		[[nodiscard]] explicit operator bool() const { return open; }
		[[nodiscard]] WidgetId GetId() const { return id; }

	private:
		Context& context;
		WidgetId id;
		bool     open = false;
	};
}
