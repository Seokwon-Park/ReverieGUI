#include "ReverieGUI/Shortcut.h"

namespace Reverie
{
	std::string ToText(const Shortcut& _shortcut)
	{
		std::string result;
		if (_shortcut.IsEmpty())
			return result;
		if (_shortcut.modifiers.ctrl)
			result += "Ctrl+";
		if (_shortcut.modifiers.shift)
			result += "Shift+";
		if (_shortcut.modifiers.alt)
			result += "Alt+";
		return result += KeyNames[static_cast<std::size_t>(_shortcut.key)];
	}
}
