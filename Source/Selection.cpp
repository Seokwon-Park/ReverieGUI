#include "ReverieGUI/Selection.h"

#include <algorithm>

#include "ReverieGUI/Context.h"

namespace Reverie
{
	SelectionChange GetSelectionChange(const Context& _context, int _row, bool _selected, int _anchor)
	{
		const KeyModifiers modifiers = _context.GetClickModifiers();
		if (modifiers.shift && _anchor >= 0)
			return { .first = std::min(_row, _anchor), .last = std::max(_row, _anchor), .keepsOthers = modifiers.ctrl, .anchor = _anchor };
		if (modifiers.ctrl)
			return { .first = _row, .last = _row, .selected = !_selected, .keepsOthers = true, .anchor = _row };
		return { .first = _row, .last = _row, .anchor = _row };
	}
}
