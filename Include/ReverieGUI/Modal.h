#pragma once
#include <cstdint>
#include <optional>
#include <string_view>

#include "ReverieGUI/Layout.h"
#include "ReverieGUI/WidgetId.h"
#include "ReverieGUI/Widgets.h"

namespace Reverie
{
	// 여백과 간격, 버튼의 폭은 Theme에 있다. 창 하나만 다르게 하려면 ModalScope를 ThemeScope로 감싼다.
	struct ModalDesc
	{
		std::string_view title;                       // 비어 있으면 제목 줄이 없다
		float            minWidth = 320.0f;           // 넷 모두 화면보다 커지지는 않는다
		float            maxWidth = 480.0f;           // 이보다 긴 글은 TextWrapped로 줄을 바꾼다
		float            minHeight = 0.0f;            // 내용보다 크면 Spacer로 버튼을 아래쪽에 붙인다
		float            maxHeight = Size::Unlimited; // 넘치는 내용은 잘린다. 길어질 수 있는 부분은 ScrollScope에 넣는다
	};

	// 답할 때까지 뒤쪽을 막는 창. 앱의 창 가운데에 뜨고 뒤쪽은 어두워진다. 열려 있을 때만 true다.
	// 열고 닫는 규칙은 Context::OpenModal에 있다. PopupScope처럼 레이아웃이나 창의 안에서 불러도 된다.
	//
	//   if (Button(context, "삭제"))
	//       context.OpenModal(context.GetId("Delete"));
	//   if (const ModalScope modal(context, "Delete", { .title = "삭제" }); modal)
	//   {
	//       TextWrapped(context, "고른 파일을 지웁니다.");
	//       const BoxScope buttons(context, { .width = Size::Grow(), .gap = 8 });
	//       Spacer(context);
	//       if (ModalButton(context, "삭제", ModalKey::Enter)) { Delete(); modal.Close(); }
	//       if (ModalButton(context, "취소", ModalKey::Escape)) modal.Close();
	//   }
	class ModalScope
	{
	public:
		ModalScope(Context& _context, std::string_view _name, const ModalDesc& _desc = {});
		~ModalScope();
		ModalScope(const ModalScope&) = delete;
		ModalScope& operator=(const ModalScope&) = delete;

		[[nodiscard]] explicit operator bool() const { return body.has_value(); }
		void Close() const;    // 위에 뜬 것도 함께 닫는다. 나머지 내용은 이번 프레임까지 그대로 부른다

	private:
		Context&                context;
		WidgetId                id;
		WidgetId                ownerWidget;    // 닫힌 뒤 GetLastWidgetId가 다시 가리킬 것
		std::optional<BoxScope> body;
	};

	// 모달 창에서 버튼을 누르는 것과 같은 키
	enum class ModalKey : std::uint8_t
	{
		None,
		Enter,           // 강조해서 그리고, 열렸을 때 포커스가 여기 있다. 글자 칸에서 Enter를 쳐도 눌린다. 다른 버튼으로 포커스를 옮겼으면 그 버튼이 받는다
		Escape,          // 글자 칸이나 위에 뜬 팝업이 있으면 그것부터 닫는다
		EnterOrEscape    // 버튼이 하나뿐일 때
	};

	// ModalScope 바로 안에 두는 버튼. 하나의 창에서 같은 키를 두 버튼에 주지 않는다.
	[[nodiscard]] bool ModalButton(Context& _context, std::string_view _label, ModalKey _key = ModalKey::None);
}
