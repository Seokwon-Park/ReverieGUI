#pragma once

namespace Reverie
{
	class Context;

	// 여러 줄을 고르는 목록에서 한 줄을 눌렀을 때 선택이 바뀌는 방식
	struct SelectionChange
	{
		int  first = 0;              // 이 줄부터
		int  last = 0;               // 이 줄까지
		bool selected = true;        // 고른다. false면 뺀다
		bool keepsOthers = false;    // 나머지 줄은 그대로 둔다. false면 모두 뺀다
		int  anchor = 0;             // 다음에 Shift를 누르면 여기부터 고른다

		// 바뀐 뒤에 _row가 골라져 있으면 true. _before는 바뀌기 전의 상태다.
		[[nodiscard]] bool Contains(int _row, bool _before) const { return _row >= first && _row <= last ? selected : keepsOthers && _before; }
	};

	// 이번 프레임에 누른 줄이 선택을 어떻게 바꾸는지 구한다. 선택은 앱이 가지고 있고, 돌려받은 것을 앱이 적용한다.
	//   누르기, 방향키          그 줄만 고른다
	//   Ctrl+누르기             그 줄만 넣거나 뺀다
	//   Shift+누르기, 방향키    _anchor부터 그 줄까지 고른다
	//   Ctrl+Shift+누르기       이미 고른 것에 _anchor부터 그 줄까지 더한다
	//
	//   for (const int i : ListRows(context, count, { .selected = anchor }))
	//   {
	//       TableRowScope row(table, files[i].name, { .selected = files[i].selected });
	//       if (row.IsClicked())
	//           change = GetSelectionChange(context, i, files[i].selected, anchor);
	//   }
	//   if (change)
	//   {
	//       for (int i = 0; i < count; ++i)
	//           files[i].selected = change->Contains(i, files[i].selected);
	//       anchor = change->anchor;
	//   }
	//
	// _anchor는 지난번에 받은 anchor이고, 없으면 -1이다. 줄이 늘거나 순서가 바뀌면 앱이 같은 항목의 새 번호를 준다.
	// DragSource로 끄는 것은 클릭이 아니므로, 고른 줄 하나를 끌어도 선택은 그대로 남아 있다.
	[[nodiscard]] SelectionChange GetSelectionChange(const Context& _context, int _row, bool _selected, int _anchor);
}
