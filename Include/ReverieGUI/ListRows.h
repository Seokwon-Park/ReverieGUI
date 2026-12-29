#pragma once
#include <array>
#include <cstddef>

#include "ReverieGUI/WidgetId.h"

namespace Reverie
{
	class Context;

	struct ListRowsDesc
	{
		float rowHeight = 0.0f;    // 모든 줄이 같다. 0이면 TreeScope나 Selectable 한 줄의 높이
		int   selected = -1;       // 고른 줄. Tab으로 목록에 들어가면 가려져 있어도 여기부터 시작한다
	};

	// 긴 목록에서 보이는 줄만 만든다. ScrollScope 안에서 for에 쓰면 만들 줄의 번호를 위에서 아래로 준다.
	//   const ScrollScope list(context, "Files");
	//   for (const int i : ListRows(context, static_cast<int>(files.size())))
	//       if (Selectable(context, files[i].name, i == selected))
	//           selected = i;
	// 화면에 없어도 키보드로 갈 수 있는 줄과 마우스로 누르고 있는 줄은 함께 만든다. 그래서 번호가 건너뛸 수 있다.
	// 스크롤 영역의 폭은 직접 정한다. 내용에 맞추면(Size::Fit) 보이는 줄에 따라 폭이 달라진다.
	// 한 ScrollScope에 여러 개를 두려면 PushId로 구별한다.
	class ListRows
	{
	public:
		ListRows(Context& _context, int _count, const ListRowsDesc& _desc = {});
		~ListRows();
		ListRows(const ListRows&) = delete;
		ListRows& operator=(const ListRows&) = delete;

		struct End {};
		class Iterator
		{
		public:
			explicit Iterator(ListRows& _rows) : rows(&_rows) {}
			[[nodiscard]] int operator*() const { return rows->current; }
			Iterator& operator++() { rows->MoveToNext(); return *this; }
			[[nodiscard]] bool operator!=(End) const { return rows->current < rows->count; }

		private:
			ListRows* rows;
		};
		[[nodiscard]] Iterator begin() { MoveToNext(); return Iterator(*this); }    // 한 번만 돌 수 있다
		[[nodiscard]] End      end() const { return {}; }

	private:
		void KeepRow(int _index);    // 가려져 있어도 만든다
		void MoveToNext();
		void CloseRow();

		Context&            context;
		WidgetId            id;
		WidgetId            outerList;       // 다른 목록의 줄 안에 있으면 그 목록과 줄
		int                 outerIndex;
		int                 count;
		float               rowHeight;
		int                 visibleBegin = 0;
		int                 visibleEnd = 0;
		int                 current = -1;
		bool                rowOpen = false;
		std::array<int, 10> kept = {};       // 가려져 있어도 만드는 줄. 순서가 없고 겹칠 수 있다
		std::size_t         keptCount = 0;
	};
}
