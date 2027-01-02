#pragma once
#include <cstddef>
#include <functional>
#include <limits>
#include <string>
#include <string_view>

#include "ReverieGUI/Layout.h"
#include "ReverieGUI/Texture.h"
#include "ReverieGUI/Theme.h"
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

	// 범위 안에서 바꾼 테마를 범위가 끝날 때 되돌린다. 중간에 return해도 된다.
	//   {
	//       ThemeScope theme(context);
	//       theme->control = Color::FromBytes(150, 60, 55);
	//       if (Button(context, "삭제")) { ... }
	//   }
	// 창이나 상자 안에서 만들었으면 그 창이나 상자보다 먼저 끝나야 한다. 지역 변수로 쓰면 저절로 그렇게 된다.
	class ThemeScope
	{
	public:
		explicit ThemeScope(Context& _context);
		ThemeScope(Context& _context, const Theme& _theme);    // 통째로 바꾸고 시작한다
		~ThemeScope();
		ThemeScope(const ThemeScope&) = delete;
		ThemeScope& operator=(const ThemeScope&) = delete;

		[[nodiscard]] Theme* operator->() const;

	private:
		Context& context;
		Theme    before;
	};

	// 범위 안의 위젯을 흐리게 그리고 누르거나 고칠 수 없게 한다. _disabled가 false면 아무것도 바꾸지 않으므로 조건을 바로 준다.
	//   {
	//       DisabledScope disabled(context, name.empty());
	//       if (Button(context, "만들기")) { ... }
	//       Tooltip(context, "이름을 먼저 정한다");      // 설명은 그대로 뜬다
	//   }
	// Tab과 방향키가 지나치고, 단축키와 ModalButton의 Enter, Escape도 받지 않는다. 누르거나 치던 중이었으면 거기서 끝난다.
	// 바깥이 막혀 있으면 안에서 false를 줘도 풀리지 않는다.
	// 스크롤은 된다. 안에 만든 창의 제목 줄과 모달 창도 평소처럼 쓸 수 있고, 떠 있던 팝업은 닫힌다.
	// IsRightClicked와 DropTarget은 이 범위 안에서 불러야 막힌다.
	class DisabledScope
	{
	public:
		explicit DisabledScope(Context& _context, bool _disabled = true);
		~DisabledScope();

		DisabledScope(const DisabledScope&) = delete;
		DisabledScope& operator=(const DisabledScope&) = delete;

	private:
		Context& context;
		bool     before;
	};

	// 스크롤해도 위에 남는 한 줄. 내용과 폭이 같아서 스크롤바가 생겨도 칸이 어긋나지 않는다
	struct ScrollHeader
	{
		float                 height = 0.0f;
		Color                 background;
		std::function<void()> build;            // 가로 상자 안에서 불린다. 영역의 ID 범위 밖이다. 없으면 줄도 없다
	};

	struct ScrollDesc
	{
		Size     width = Size::Grow();
		Size     height = Size::Grow();    // 내용만큼 커지다가 멈추게 하려면 Size::Fit(0, 300)
		Padding  padding;                  // 내용과 함께 움직인다
		float    gap = 0.0f;
		BoxStyle style;
		bool     stickToEnd = false;       // 끝을 보고 있으면 내용이 늘어도 계속 끝을 보인다. 로그용
		ScrollHeader header;
	};

	// BoxScope처럼 쓰는 세로 상자. 내용이 넘치면 휠과 스크롤바로 움직인다.
	// 겹쳐 있으면 마우스 아래의 가장 안쪽 것이 휠을 받는다. 키보드로 옮긴 포커스는 보이는 곳까지 따라간다.
	// _name은 ID 범위도 되므로 서로 다른 영역에서는 같은 라벨을 써도 된다.
	//   {
	//       ScrollScope list(context, "Entities", { .gap = 2 });
	//       for (...) Text(context, ...);
	//   }
	class ScrollScope
	{
	public:
		ScrollScope(Context& _context, std::string_view _name, const ScrollDesc& _desc = {});
		~ScrollScope();
		ScrollScope(const ScrollScope&) = delete;
		ScrollScope& operator=(const ScrollScope&) = delete;

	private:
		friend class ListRows;

		float UpdateOffset(float _added = 0.0f);    // 이번 프레임의 입력을 반영하고 밀 거리를 돌려준다. _added는 지난 프레임보다 늘어난 내용의 길이
		[[nodiscard]] bool StaysAtEnd() const { return stickToEnd && offset == lastOffset && offset >= lastMaxOffset - 0.5f; }
		void  ApplyMouse(const LayoutRect& _last);
		void  RevealFocus(const LayoutRect& _last);
		void  AddScrollbar();

		Context&     context;
		WidgetId     id;
		WidgetId     barId;
		std::size_t  focusBegin = 0;    // 안쪽 위젯이 Tab 순서에서 시작하는 곳
		bool         stickToEnd;
		float        barInset;      // 스크롤바가 둥근 모서리에 걸치지 않게 위아래로 띄우는 거리
		bool         hasHeader;
		float        headerHeight = 0.0f;
		Color        headerColor;
		ScrollScope* outer;         // 이 영역을 감싼 것

		bool         updated = false;     // 아래 값이 정해졌다
		bool         revealed = false;
		float        offset = 0.0f;
		float        maxOffset = 0.0f;
		float        lastOffset = 0.0f;
		float        lastMaxOffset = 0.0f;
		float        handleLength = 0.0f;
	};

	// 색을 주지 않으면 Theme::text
	void Text(Context& _context, std::string_view _text);
	void Text(Context& _context, std::string_view _text, Color _color);
	void TextWrapped(Context& _context, std::string_view _text);
	void TextWrapped(Context& _context, std::string_view _text, Color _color);

	// 남은 공간을 차지하는 빈칸. 뒤에 오는 형제를 끝으로 민다.
	void Spacer(Context& _context, float _weight = 1.0f);

	// 앱의 텍스처를 상자에 꽉 차게 늘려 그린다. 번호는 백엔드의 ToTextureId로 얻는다.
	// InvalidTexture면 자리만 차지한다. 누를 수 있게 하려면 ID를 준 BoxScope로 감싼다.
	void Image(Context& _context, TextureId _texture, Size _width, Size _height);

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
		bool  mixed = false;           // 이 칸이 대신하는 값들이 서로 다르다. 숫자 대신 —를 보이고, _value와 같은 값을 넣어도 바꾼 것으로 본다
	};

	// 누른 곳으로 손잡이가 온다. 손잡이를 잡았으면 움직일 때만 바뀐다.
	// 키보드로는 좌우 키가 범위의 1%씩, Shift와 함께 누르면 10%씩 바꾸고 Home과 End가 양 끝으로 보낸다.
	bool Slider(Context& _context, std::string_view _label, float& _value, const SliderDesc& _desc = {});

	// 칸을 누른 채 좌우로 끌어 바꾼다. 더블클릭하거나 Ctrl을 누르고 클릭하거나 Tab으로 들어가면 숫자를 직접 친다.
	// 방향키로 들어가면 좌우 키가 speed만큼씩, Shift와 함께 누르면 그 열 배씩 바꾸고 Enter가 편집을 시작한다.
	// 치는 동안 _value도 바로 바뀐다. 숫자가 아닌 글자면 편집하기 전의 값이고, Esc도 그 값으로 되돌린다.
	bool DragFloat(Context& _context, std::string_view _label, float& _value, const DragFloatDesc& _desc = {});

	struct InputTextDesc
	{
		std::string_view hint;             // 비어 있을 때 흐리게 보이는 안내
		std::size_t      maxLength = 0;    // 글자 수. 0이면 제한이 없다
		Size             width = Size::Grow();
	};

	struct InputTextResult
	{
		bool changed = false;              // 이번 프레임에 글자가 바뀌었다
		bool submitted = false;            // Enter를 눌렀다

		[[nodiscard]] explicit operator bool() const { return changed; }
	};

	// UTF-8 한 줄 입력. 누르거나 Tab으로 들어가면 편집을 시작하고 칠 때마다 _text를 바꾼다. 방향키로 들어갔으면 Enter가 시작한다.
	// Enter는 편집을 끝내고, Esc는 시작할 때의 글자로 되돌리고 끝낸다. 계속 입력받으려면
	// submitted일 때 _context.SetFocus(_context.GetId(라벨))을 부른다.
	// 조합 중인 한글은 화면에만 보이고 글자가 완성될 때 _text에 들어간다.
	InputTextResult InputText(Context& _context, std::string_view _label, std::string& _text, const InputTextDesc& _desc = {});

	// ---------------------------------------------------------------- 위치를 직접 정하는 것

	[[nodiscard]] bool Button(Context& _context, std::string_view _label, const Rect& _rect);
}
