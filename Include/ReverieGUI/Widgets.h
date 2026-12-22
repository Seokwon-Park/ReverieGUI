#pragma once
#include <string_view>

#include "ReverieGUI/Layout.h"
#include "ReverieGUI/Types.h"
#include "ReverieGUI/WidgetId.h"

namespace Reverie
{
	class Context;

	inline constexpr Color DefaultTextColor = Color::FromBytes(235, 238, 245);

	// ---------------------------------------------------------------- 레이아웃 안에서 쓰는 것
	// Context::BeginLayout과 EndLayout 사이에서 부른다.

	// 만들면 상자를 열고 범위가 끝나면 닫는다. 그 사이의 위젯이 상자의 자식이 된다.
	//   {
	//       BoxScope row(context, { .width = Size::Grow(), .gap = 8 });
	//       Text(context, "이름");
	//       Spacer(context);
	//       if (Button(context, "초기화")) { ... }     // 오른쪽 끝에 붙는다
	//   }
	class BoxScope
	{
	public:
		BoxScope(Context& _context, const BoxDesc& _desc, WidgetId _id = InvalidWidgetId);
		~BoxScope();
		BoxScope(const BoxScope&) = delete;
		BoxScope& operator=(const BoxScope&) = delete;

	private:
		Context& context;
	};

	void Text(Context& _context, std::string_view _text, Color _color = DefaultTextColor);
	void TextWrapped(Context& _context, std::string_view _text, Color _color = DefaultTextColor);

	// 남은 공간을 차지하는 빈칸. 뒤에 오는 형제를 끝으로 민다.
	void Spacer(Context& _context, float _weight = 1.0f);

	// 이번 프레임에 클릭됐으면 true. 버튼 안에서 누르고 안에서 떼야 클릭이다.
	// 높이는 글자에 맞춘다. 폭이 글자보다 좁으면 앞부분부터 보이고 나머지는 잘린다.
	[[nodiscard]] bool Button(Context& _context, std::string_view _label, Size _width = {});

	// ---------------------------------------------------------------- 위치를 직접 정하는 것

	[[nodiscard]] bool Button(Context& _context, std::string_view _label, const Rect& _rect);
}
