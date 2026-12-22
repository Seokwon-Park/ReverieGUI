#pragma once
#include <limits>
#include <string_view>

#include "ReverieGUI/Layout.h"
#include "ReverieGUI/Types.h"
#include "ReverieGUI/WidgetId.h"

namespace Reverie
{
	class Context;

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

	// 색을 주지 않으면 Theme::text
	void Text(Context& _context, std::string_view _text);
	void Text(Context& _context, std::string_view _text, Color _color);
	void TextWrapped(Context& _context, std::string_view _text);
	void TextWrapped(Context& _context, std::string_view _text, Color _color);

	// 남은 공간을 차지하는 빈칸. 뒤에 오는 형제를 끝으로 민다.
	void Spacer(Context& _context, float _weight = 1.0f);

	// 이번 프레임에 클릭됐으면 true. 버튼 안에서 누르고 안에서 떼야 클릭이다.
	// 높이는 글자에 맞춘다. 폭이 글자보다 좁으면 앞부분부터 보이고 나머지는 잘린다.
	[[nodiscard]] bool Button(Context& _context, std::string_view _label, Size _width = {});

	// 아래 위젯은 이번 프레임에 값을 바꿨으면 true를 돌려준다

	// 네모와 라벨 어디를 눌러도 바뀐다
	bool Checkbox(Context& _context, std::string_view _label, bool& _value);

	// Slider와 DragFloat는 [라벨 | 칸]으로 그린다. 라벨을 "##이름"으로 주면 칸만 그린다.
	// 사용자가 바꾼 값은 화면에 보이는 자릿수로 반올림한다. 보이는 값이 곧 실제 값이다.
	// 건드리지 않은 값은 범위를 벗어나 있어도 그대로 둔다.
	struct SliderDesc
	{
		float min = 0.0f;
		float max = 1.0f;
		int   decimals = 2;            // 소수점 아래 자릿수. 0이면 정수만 나온다
		Size  width = Size::Grow();    // 라벨까지 포함한 폭
	};

	struct DragFloatDesc
	{
		float speed = 0.1f;            // 1픽셀에 바뀌는 양
		float min = std::numeric_limits<float>::lowest();
		float max = std::numeric_limits<float>::max();
		int   decimals = 2;
		Size  width = Size::Grow();
	};

	// 누른 곳으로 손잡이가 온다. 손잡이를 잡았으면 움직일 때만 바뀐다.
	bool Slider(Context& _context, std::string_view _label, float& _value, const SliderDesc& _desc = {});

	// 칸을 누른 채 좌우로 끌어 바꾼다
	bool DragFloat(Context& _context, std::string_view _label, float& _value, const DragFloatDesc& _desc = {});

	// ---------------------------------------------------------------- 위치를 직접 정하는 것

	[[nodiscard]] bool Button(Context& _context, std::string_view _label, const Rect& _rect);
}
