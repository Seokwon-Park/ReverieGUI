#pragma once
#include <span>
#include <string_view>

#include "ReverieGUI/Layout.h"

namespace Reverie
{
	class Context;

	struct TabsDesc
	{
		Size width = Size::Grow();
	};

	// 탭의 제목 줄. 누르는 순간 _index를 바꾸고 true를 돌려준다. 내용은 _index를 보고 앱이 그린다.
	// 자리가 모자라면 긴 제목부터 줄어든다. _index가 범위 밖이면 고른 것이 없다.
	//   Tabs(context, "Views", tab, names);
	//   if (tab == 0) { ... }
	bool Tabs(Context& _context, std::string_view _label, int& _index, std::span<const std::string_view> _names, const TabsDesc& _desc = {});
}
