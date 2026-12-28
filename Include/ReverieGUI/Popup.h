#pragma once
#include <functional>
#include <optional>
#include <span>
#include <string_view>

#include "ReverieGUI/Layout.h"
#include "ReverieGUI/Shortcut.h"
#include "ReverieGUI/WidgetId.h"
#include "ReverieGUI/Widgets.h"

namespace Reverie
{
	struct PopupDesc
	{
		float   minWidth = 0.0f;
		float   maxHeight = Size::Unlimited;    // 넘으면 스크롤된다. 화면보다 커지지는 않는다
		Padding padding = Padding::All(4);
		float   gap = 0.0f;
	};

	// 모든 창 위에 잠깐 떠 있는 상자. 크기는 내용에 맞춘다. 열려 있을 때만 true다.
	// 열고 닫는 규칙은 Context::OpenPopup에 있다. 레이아웃이나 창, 다른 팝업의 안에서 불러도 된다.
	//
	//   if (Button(context, "정렬"))
	//       context.OpenPopup(context.GetId("Sort"));
	//   if (const PopupScope popup(context, "Sort"); popup)
	//   {
	//       if (MenuItem(context, "이름순")) { ... }
	//   }
	//
	// 우클릭 메뉴는 버튼 대신 context.IsRightClicked(대상의 ID)로 연다.
	class PopupScope
	{
	public:
		PopupScope(Context& _context, std::string_view _name, const PopupDesc& _desc = {});
		~PopupScope();
		PopupScope(const PopupScope&) = delete;
		PopupScope& operator=(const PopupScope&) = delete;

		[[nodiscard]] explicit operator bool() const { return body.has_value(); }

	private:
		Context&                   context;
		WidgetId                   ownerWidget;    // 닫힌 뒤 GetLastWidgetId가 다시 가리킬 것
		std::optional<ScrollScope> body;
	};

	// ---------------------------------------------------------------- 목록과 메뉴

	// 폭을 다 쓰는 한 줄. 누르면 true. 고른 것을 표시하기만 하고 _selected를 바꾸지는 않는다.
	[[nodiscard]] bool Selectable(Context& _context, std::string_view _label, bool _selected);

	struct MenuItemDesc
	{
		Shortcut         shortcut;          // 오른쪽에 흐리게 보인다. 메뉴가 닫혀 있어도 받아야 하므로 처리는 Context::TakeShortcut으로 따로 한다
		bool             checked = false;
		bool             enabled = true;
	};

	// 메뉴의 한 줄. 누르면 true이고 떠 있는 팝업이 모두 닫힌다.
	[[nodiscard]] bool MenuItem(Context& _context, std::string_view _label, const MenuItemDesc& _desc = {});

	// 가로줄
	void Separator(Context& _context);

	// 메뉴의 제목들이 놓이는 가로 띠. 폭을 다 쓴다. 제목 뒤에 Spacer나 Text를 두어도 된다.
	//
	//   {
	//       const MenuBarScope bar(context);
	//       if (const MenuScope file(context, "파일"); file)
	//       {
	//           if (MenuItem(context, "저장", { .shortcut = "Ctrl+S" })) { ... }
	//           if (const MenuScope recent(context, "최근 파일"); recent) { ... }    // 하위 메뉴
	//       }
	//   }
	//
	// _name은 ID 범위이고, 그 자리에서 GetId(_name)으로 얻은 값으로 GetLayoutRect를 부르면 높이를 알 수 있다.
	class MenuBarScope
	{
	public:
		explicit MenuBarScope(Context& _context, std::string_view _name = "##MenuBar");
		~MenuBarScope();
		MenuBarScope(const MenuBarScope&) = delete;
		MenuBarScope& operator=(const MenuBarScope&) = delete;

	private:
		Context& context;
	};

	struct MenuDesc
	{
		bool  enabled = true;
		float minWidth = 120.0f;    // 펼친 메뉴의 폭
	};

	// 펼치는 메뉴. 열려 있을 때만 true다. MenuBarScope나 팝업의 안에서 부른다.
	//   메뉴 바 안: 누르면 아래에 열린다. 하나가 열려 있으면 다른 제목은 마우스를 올리기만 해도 열린다.
	//   팝업 안: 누르거나 마우스를 잠깐 올려 두면 옆에 열린다. 다른 줄에 그만큼 머물면 닫힌다.
	// 라벨이 ID 범위도 되므로 메뉴가 다르면 같은 이름의 항목을 써도 된다.
	class MenuScope
	{
	public:
		MenuScope(Context& _context, std::string_view _label, const MenuDesc& _desc = {});
		~MenuScope();
		MenuScope(const MenuScope&) = delete;
		MenuScope& operator=(const MenuScope&) = delete;

		[[nodiscard]] explicit operator bool() const { return popup && *popup; }

	private:
		void AddTitle(std::string_view _label, bool _enabled);
		void AddRow(std::string_view _label, bool _enabled);
		void Open(const Rect& _anchor, bool _submenu);

		Context&                  context;
		WidgetId                  id;
		WidgetId                  popupId;
		std::optional<PopupScope> popup;
	};

	// ---------------------------------------------------------------- 콤보 박스

	struct ComboDesc
	{
		std::string_view hint;                   // 고른 것이 없을 때 흐리게 보이는 안내
		float            maxHeight = 240.0f;     // 펼친 목록의 높이
		Size             width = Size::Grow();
	};

	// [라벨 | 칸]으로 그리고, 칸을 누르면 목록을 펼친다. 이번 프레임에 다른 것을 골랐으면 true.
	// _index가 범위 밖이면 고른 것이 없는 것으로 본다. 항목의 글자가 같아도 된다.
	bool Combo(Context& _context, std::string_view _label, int& _index, std::span<const std::string_view> _items, const ComboDesc& _desc = {});
	bool Combo(Context& _context, std::string_view _label, int& _index, int _count, const std::function<std::string_view(int)>& _getItem, const ComboDesc& _desc = {});

	// ---------------------------------------------------------------- 툴팁

	// 바로 앞의 위젯 위에 마우스가 잠깐 멈춰 있으면 설명을 띄운다. 긴 글은 줄을 바꾼다.
	//   Button(context, "저장");
	//   Tooltip(context, "지금 장면을 파일로 저장합니다");
	void Tooltip(Context& _context, std::string_view _text);
}
