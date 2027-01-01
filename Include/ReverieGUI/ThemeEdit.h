#pragma once
#include <span>
#include <string>
#include <string_view>

#include "ReverieGUI/Theme.h"

namespace Reverie
{
	class Context;

	// Theme의 값 하나. color와 size 가운데 하나만 있다
	struct ThemeField
	{
		std::string_view name;                   // 멤버의 이름. "rounding"
		std::string_view group;
		Color Theme::*   color = nullptr;
		float Theme::*   size = nullptr;
		float            max = 0.0f;             // 편집할 때의 범위. size는 0부터 여기까지다
		int              decimals = 0;
		bool             hasAlpha = false;       // 투명도도 뜻이 있는 색
	};

	// Theme의 모든 값을 그룹끼리 모아 돌려준다. 앱이 파일에 저장하고 읽을 때도 쓴다.
	//   for (const ThemeField& field : GetThemeFields())
	//       if (field.size) json[field.name] = theme.*field.size;
	//       else            json[field.name] = (theme.*field.color).rgba;
	[[nodiscard]] std::span<const ThemeField> GetThemeFields();

	// _from과 다른 값만 대입하는 C++ 코드. 같으면 비어 있다
	[[nodiscard]] std::string WriteThemeCode(const Theme& _theme, const Theme& _from);

	struct ThemeEditDesc
	{
		std::string_view filter;                 // 이름이나 그룹에 이 글자가 있는 것만 보인다. 영문은 대소문자를 가리지 않는다
		std::string_view resetLabel = "Reset";   // _default와 다른 값 옆에만 나오는 버튼
	};

	// 모든 색과 크기를 고치는 목록. 이번 프레임에 값을 바꿨으면 true. 길어서 창이나 ScrollScope 안에 둔다.
	// 쓰고 있는 테마를 바로 줘도 된다. 그러면 뒤에 부르는 위젯부터 바뀐다.
	//   if (const WindowScope window(context, "Style", { .open = &showStyle }); window)
	//       ThemeEdit(context, context.GetTheme(), Theme::Dark());
	bool ThemeEdit(Context& _context, Theme& _theme, const Theme& _default, const ThemeEditDesc& _desc = {});
}
