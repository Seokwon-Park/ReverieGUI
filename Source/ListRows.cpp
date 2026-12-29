#include "ReverieGUI/ListRows.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "ReverieGUI/Context.h"
#include "ReverieGUI/Core.h"
#include "WidgetStyle.h"

namespace Reverie
{
	ListRows::ListRows(Context& _context, int _count, const ListRowsDesc& _desc)
		: context(_context)
		, id(_context.GetId("##Rows"))
		, outerList(_context.currentRow.list)
		, outerIndex(_context.currentRow.index)
		, count(std::max(0, _count))
		, rowHeight(_desc.rowHeight > 0.0f ? _context.GetPixelGrid().SnapLength(_desc.rowHeight) : GetRowHeight(_context))    // 화면에서 정수 픽셀이어야 줄 수를 곱해도 어긋나지 않는다
	{
		RV_ASSERT(context.scrollScope != nullptr && "ListRows는 ScrollScope 안에서 부른다");
		const float height = rowHeight * static_cast<float>(count);
		const std::optional<LayoutRect> lastRows = context.GetLayoutRect(id);
		const std::optional<LayoutRect> lastView = context.GetLayoutRect(context.currentScroll);
		const float viewHeight = lastView ? lastView->rect.h : context.GetDisplaySize().y;    // 처음 나타났으면 화면을 채울 만큼 만든다

		if (context.scrollScope != nullptr && rowHeight > 0.0f)
		{
			// 이번 프레임의 휠과 늘어난 줄까지 반영한 자리에서 만든다. 지난 자리에서 만들면 크게 움직인 프레임에 빈 곳이 보인다
			const float shown = context.scrolls[context.currentScroll].shown;    // 지난 위치는 이만큼 밀린 것이다
			const float offset = context.scrollScope->UpdateOffset(lastRows ? height - lastRows->rect.h : height);
			const float above = lastRows && lastView ? lastRows->rect.y - lastView->rect.y + shown : 0.0f;    // 목록보다 위에 있는 내용
			const float top = lastView ? offset - above : std::min(offset, std::max(0.0f, height - viewHeight));
			visibleBegin = static_cast<int>(std::clamp(std::floor(top / rowHeight) - 1.0f, 0.0f, static_cast<float>(count)));
			visibleEnd = static_cast<int>(std::clamp(std::ceil((top + viewHeight) / rowHeight) + 1.0f, static_cast<float>(visibleBegin), static_cast<float>(count)));
		}

		if (context.navigation)
		{
			KeepRow(0);
			KeepRow(count - 1);
			KeepRow(_desc.selected);
			if (context.focusRow.list == id)
				KeepRow(context.focusRow.index);
			if (const Context::FocusEntry& focused = context.lostEntry; focused.id == context.focusId && focused.listRow.list == id)
			{
				const int page = std::max(1, static_cast<int>(viewHeight / std::max(1.0f, rowHeight)));
				for (const int offset : { -page, -1, 0, 1, page })
					KeepRow(focused.listRow.index + offset);
			}
		}
		if (context.activeId != InvalidWidgetId && context.activeRow.list == id)
			KeepRow(context.activeRow.index);    // 끌고 있는 줄이 사라지면 끌기가 끝난다

		context.OpenBox({ .width = Size::Grow(), .height = Size::Fixed(height), .direction = Direction::Column }, id);
	}

	ListRows::~ListRows()
	{
		CloseRow();    // break로 나왔을 수 있다
		context.CloseBox();
	}

	void ListRows::KeepRow(int _index)
	{
		if (_index >= 0 && _index < count)
			kept[keptCount++] = _index;
	}

	void ListRows::MoveToNext()
	{
		CloseRow();
		const int begin = current + 1;
		int next = begin < visibleEnd ? std::max(begin, visibleBegin) : count;
		for (std::size_t i = 0; i < keptCount; ++i)
		{
			if (kept[i] >= begin)
				next = std::min(next, kept[i]);
		}
		current = next;
		if (next == count)
			return;

		if (next > begin)
		{
			const BoxScope space(context, { .height = Size::Fixed(rowHeight * static_cast<float>(next - begin)) });
		}
		context.OpenBox({ .width = Size::Grow(), .height = Size::Fixed(rowHeight) });
		context.currentRow = { id, next };
		rowOpen = true;
	}

	void ListRows::CloseRow()
	{
		if (!rowOpen)
			return;
		rowOpen = false;
		context.currentRow = { outerList, outerIndex };
		context.CloseBox();
	}
}
