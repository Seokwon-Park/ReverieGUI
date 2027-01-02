#pragma once
#include <any>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ReverieGUI/DrawList.h"
#include "ReverieGUI/Font.h"
#include "ReverieGUI/Input.h"
#include "ReverieGUI/Layout.h"
#include "ReverieGUI/Shortcut.h"
#include "ReverieGUI/Theme.h"
#include "ReverieGUI/Types.h"
#include "ReverieGUI/WidgetId.h"

namespace Reverie
{
	class LayoutTree;
	class ScrollScope;
	class TextEditor;
	class DockTree;
	class Inspector;
	struct ColorEditDesc;
	struct DebugWindowDesc;
	struct DockNode;
	struct MenuItemDesc;
	struct TabsDesc;

	// 운영체제의 클립보드. 글자는 UTF-8이다.
	struct ClipboardAccess
	{
		std::function<std::string()>           read;
		std::function<void(std::string_view)>  write;
	};

	// 누를 수 있는 위젯의 이번 프레임 상태
	struct ButtonState
	{
		bool hovered = false;   // 마우스가 위에 있다. 겹친 위젯 중 맨 위 하나만 true
		bool held = false;      // 이 위젯에서 누른 채로 있다. 마우스가 밖으로 나가도 유지된다
		bool clicked = false;   // 안에서 누르고 안에서 뗐다. 한 프레임만 true

		// ControlBehavior만 채운다
		bool focused = false;     // 키보드로 고른 위젯이다. 마우스를 쓰는 동안에는 false다
		bool activated = false;   // 이번 프레임에 Enter나 Space를 눌렀다. clicked도 true다
	};

	struct ControlDesc
	{
		bool row = false;         // 목록의 한 줄. Tab은 목록에 한 번만 멈추고 줄 사이는 방향키로 옮긴다
		bool selected = false;    // 고른 줄. Tab으로 목록에 들어가면 여기부터 시작한다
		bool isDefault = false;   // 모달 창이 열리면 여기에 포커스가 있다
	};

	// 앱의 창 밖으로 나가서 자기만의 OS 창이 필요한 것 하나. 창뿐 아니라 팝업과 툴팁도 될 수 있다.
	struct DetachedWindow
	{
		WidgetId id = InvalidWidgetId;
		Rect     rect;                // 앱의 창 안쪽 왼쪽 위 기준 화면 픽셀. 언제나 정수이고, 앱의 창보다 왼쪽이나 위에 있으면 음수다
		bool     takesMouse = true;   // false면 마우스를 받지 않고 아래에 있는 것으로 보낸다
		Color    background;          // 그리기 전에 이 색으로 지운다. 둥근 모서리의 바깥이 이 색으로 보인다
		DrawData drawData;            // OS 창의 왼쪽 위가 원점이다. 텍스처 요청은 없다
	};

	// UI 하나의 모든 상태. 전역 상태가 없으므로 여러 개를 만들어도 서로 섞이지 않는다.
	//
	// 위젯과 앱의 UI 코드가 쓰는 위치와 크기는 배율이 100%일 때의 픽셀이다. 배율이 바뀌어도 그대로 두면 된다.
	// 백엔드와 주고받는 것만 화면 픽셀이다. 마우스 위치, 화면 크기, 모니터, 커서, DrawData, DetachedWindow가 그렇다.
	//
	//   Reverie::Context context;
	//   while (running)
	//   {
	//       context.BeginFrame(deltaTime, windowSize);
	//       if (Reverie::Button(context, "Save", { 10, 10, 100, 30 })) { ... }
	//       context.EndFrame();
	//       renderer.Render(context.GetDrawData());   // 백엔드
	//   }
	class Context
	{
	public:
		Context();
		~Context();

		// 위젯과 백엔드가 주소로 참조하므로 복사와 이동을 막는다
		Context(const Context&) = delete;
		Context& operator=(const Context&) = delete;

		// 화면 배율. 1.5면 150%다. 플랫폼 백엔드가 창이 있는 모니터에 맞춰 정하므로 앱이 부를 일은 없다.
		// 바뀌면 글자를 새 크기로 다시 굽는다. 프레임 밖에서 부른다.
		// 앱의 창 밖으로 나간 창도 이 배율로 그린다. 모니터마다 배율이 달라도 앱의 창을 따른다.
		void SetScale(float _scale);
		[[nodiscard]] float            GetScale() const { return pixels.scale; }
		[[nodiscard]] const PixelGrid& GetPixelGrid() const { return pixels; }    // 직접 그리는 것을 화면 픽셀에 맞출 때 쓴다

		// 입력. 백엔드가 이벤트를 받을 때마다 부른다. 프레임 안팎 어디서든 부를 수 있고
		// 다음 BeginFrame부터 반영된다.
		void AddMousePosition(Vec2 _position);                   // 창 안쪽 왼쪽 위 기준 화면 픽셀
		void AddMouseLeave();                                    // 마우스가 창 밖으로 나갔다
		void AddMouseButton(MouseButton _button, bool _down, KeyModifiers _modifiers = {});
		void AddMouseCancel();                                   // 포커스를 잃는 등으로 뗌을 받을 수 없다. 클릭으로 치지 않는다
		void AddMouseWheel(float _steps);                        // 위로 한 칸이 1. 정밀 휠은 소수로 온다
		void AddKey(Key _key, KeyModifiers _modifiers = {}, bool _repeated = false);    // 누름과 자동 반복. 뗌은 알리지 않는다
		void AddCharacter(char32_t _codepoint);                  // 완성된 글자. 제어 문자는 무시한다
		void AddComposition(std::string_view _text, std::size_t _cursor);    // 조합 중인 글자 전체. 비어 있으면 조합이 끝났다
		void AddWindowFocus(bool _focused);

		// 정하지 않으면 이 Context 안에서만 복사하고 붙여 넣는다
		void SetClipboard(ClipboardAccess _clipboard) { clipboard = std::move(_clipboard); }
		[[nodiscard]] std::string GetClipboardText() const { return clipboard.read ? clipboard.read() : localClipboard; }
		void SetClipboardText(std::string_view _text);

		// 글꼴. 메모리에 읽어 둔 .ttf/.otf 파일을 받아 복사한다. 읽을 수 없으면 nullptr.
		// 처음 추가한 것이 위젯이 쓰는 기본 글꼴이 된다. 하나도 없으면 위젯은 글자 없이 그린다.
		// 파일 내용을 끝까지 검사하지는 않으므로 믿을 수 있는 글꼴만 쓴다.
		// _size는 배율이 100%일 때의 픽셀이다.
		Font* AddFont(std::span<const std::uint8_t> _file, float _size);
		void  SetDefaultFont(Font* _font) { defaultFont = _font; }
		[[nodiscard]] Font* GetDefaultFont() const { return defaultFont; }

		// 위젯의 색과 크기
		[[nodiscard]] Theme&       GetTheme() { return theme; }
		[[nodiscard]] const Theme& GetTheme() const { return theme; }

		// 프레임. 반드시 BeginFrame -> EndFrame 순서로 짝을 맞춘다.
		// _deltaTime은 초, _displaySize는 화면 픽셀. 최소화된 창처럼 크기가 0이어도 된다.
		void BeginFrame(float _deltaTime, Vec2 _displaySize);
		void EndFrame();

		// 그리기. GetDrawList는 프레임 안에서, GetDrawData는 EndFrame 뒤에 부른다.
		// WindowScope 안에서는 그 창의 것을, 밖에서는 모든 창의 아래에 깔리는 것을 준다.
		[[nodiscard]] DrawList&       GetDrawList();
		[[nodiscard]] const DrawData& GetDrawData() const;

		// 창을 앱의 창 밖으로 끌어낼 수 있게 한다. 앱의 창이 움직이거나 모니터가 바뀌면 프레임 밖에서 다시 부른다.
		// 한 번도 부르지 않거나 _screens가 비어 있으면 떠 있는 창은 앱의 창 안에만 있다.
		// _origin은 앱의 창 안쪽 왼쪽 위, _screens는 모니터마다 창을 놓을 수 있는 범위다. 둘 다 바탕 화면의 픽셀 좌표다.
		// 앱의 창이 움직여도 끌어낸 창은 화면의 제자리에 남는다.
		void SetDesktop(Vec2 _origin, std::span<const Rect> _screens);

		// 이번 프레임에 OS 창이 필요한 것. 뒤에서 앞의 순서이고, 모두 앱의 창보다 앞에 있어야 한다.
		// EndFrame 뒤에 부르고 다음 BeginFrame 전까지 유효하다. 텍스처 요청이 있는 GetDrawData를 먼저 그린다.
		// OS 창을 만들고 옮기는 것은 플랫폼 백엔드가 한다. 마우스의 위치는 어느 OS 창에서 왔든 앱의 창 기준으로 넣는다.
		[[nodiscard]] std::span<const DetachedWindow> GetDetachedWindows() const;

		// 위젯 ID. 같은 라벨을 여러 번 쓸 때 PushId로 구별한다.
		[[nodiscard]] WidgetId GetId(std::string_view _label) const
		{
			const WidgetId id = HashId(GetIdPart(_label), idStack.back());
			if (inspector != nullptr)
				RecordLabel(_label, id);
			return id;
		}
		[[nodiscard]] WidgetId GetId(std::uint64_t _value) const { return HashId(_value, idStack.back()); }
		void PushId(std::string_view _label) { idStack.push_back(GetId(_label)); }
		void PushId(std::uint64_t _value) { idStack.push_back(GetId(_value)); }
		void PopId();

		// 위젯 동작. 그리지 않고 왼쪽 버튼 입력만 판정한다. 새 위젯을 만들 때 쓴다.
		// 나중에 부른 위젯이 위에 있는 것으로 본다. 그리는 순서와 같다.
		[[nodiscard]] ButtonState ButtonBehavior(WidgetId _id, const Rect& _rect);

		// ButtonBehavior에 키보드를 더한 것. 키보드로도 쓸 수 있어야 하는 위젯은 이것을 부른다.
		// 포커스가 있을 때 Enter나 Space를 누르면 클릭한 것과 같다. 포커스의 테두리는 Context가 그린다.
		[[nodiscard]] ButtonState ControlBehavior(WidgetId _id, const Rect& _rect, const ControlDesc& _desc = {});

		// 키보드 포커스. 키보드 입력은 포커스가 있는 위젯 하나만 받는다. 어느 위젯인지는 테두리로 보이고, 마우스로 누르면 테두리만 사라진다.
		//   Tab, Shift+Tab            같은 창의 다음, 이전 위젯. 부른 순서가 Tab 순서다
		//   방향키                    그 방향의 가까운 위젯. 트리에서는 옮겨 간 줄을 고르고, 좌우로 펼치거나 접는다
		//   Home, End, PageUp, PageDown  같은 스크롤 영역 안에서 멀리 옮긴다
		//   Enter, Space              누르기. 글자를 치는 칸은 Enter로 편집을 시작한다
		//   Esc                       팝업을 닫거나, 편집을 취소하거나, 테두리를 지운다
		//   Ctrl+Tab, Ctrl+Shift+Tab  다음, 이전 창
		//   F10                       메뉴 바로 갔다가 돌아온다
		// 글자를 치는 동안에는 Tab, Ctrl+Tab, F10만 쓰고 나머지는 편집에 쓴다.
		// 게임 화면에 겹친 UI처럼 키보드를 앱이 써야 하면 끈다. 꺼도 글자를 치는 칸은 그대로 동작하고 Tab은 그 칸들 사이만 돈다.
		void SetKeyboardNavigation(bool _enabled);

		// 앱이 포커스를 옮긴다. 위젯이 나타나기 한 프레임 전에 불러도 된다. 글자를 치는 칸이면 편집을 시작한다. InvalidWidgetId면 푼다.
		void SetFocus(WidgetId _id);
		[[nodiscard]] WidgetId GetFocusId() const { return focusId; }

		// 글자를 치는 위젯이 매 프레임 부른다. 편집하는 중이면 true.
		[[nodiscard]] bool FocusBehavior(WidgetId _id);
		void EndTextInput();    // 편집을 끝낸다. 포커스는 남는다
		[[nodiscard]] bool IsEditing(WidgetId _id) const { return editing && focusId == _id; }

		// 포커스가 있는 위젯이 Enter와 Space가 아닌 키를 쓸 때 부른다. 이번 프레임에 눌렀으면 함께 누른 키를 돌려주고, 그 키로 포커스를 옮기지 않는다.
		// Ctrl이나 Alt와 함께 누른 것은 값이 없다. ControlBehavior나 FocusBehavior 뒤에 부른다.
		[[nodiscard]] std::optional<KeyModifiers> TakeKey(WidgetId _id, Key _key);

		// 이번 프레임의 클릭이나, 방향키로 줄을 고른 것과 함께 누른 키. 위젯이 눌렸다고 답한 프레임에만 뜻이 있다.
		[[nodiscard]] KeyModifiers GetClickModifiers() const;

		// 단축키. 이번 프레임에 눌렀으면 true이고, 같은 키를 다음에 묻는 쪽은 false를 받는다. 매 프레임 부른다.
		// WindowScope 안에서 부르면 그 창이 활성일 때만 받고, 밖에서 부르면 언제나 받는다.
		// 팝업이 떠 있거나, 글자를 치는 중에 편집에 쓰는 키면 false다. 그래서 편집하는 중에도 Ctrl+S는 받지만 Delete는 받지 않는다.
		// 맨 위의 모달 창 안에서 부르면 그 창이 받고, 뒤쪽은 받지 못한다.
		// _repeats면 누르고 있는 동안 반복해서 받는다.
		//   if (context.TakeShortcut("Ctrl+S")) Save();
		[[nodiscard]] bool TakeShortcut(const Shortcut& _shortcut, bool _repeats = false);
		[[nodiscard]] bool TakeModalKey(Key _key);    // ModalButton이 Enter와 Escape에 쓴다. 맨 위의 모달 창 안에서만 받는다

		// 글자를 입력받는 중이면 true. TakeShortcut을 쓰지 않는 앱은 이때 단축키를 처리하지 않는 것이 좋다.
		[[nodiscard]] bool WantsTextInput() const { return editing && focusId != InvalidWidgetId; }

		// UI를 다른 것 위에 겹쳐 그리는 앱이 입력을 나눌 때 쓴다. true면 앱은 그 입력을 처리하지 않는다. 프레임 밖에서 부른다.
		// _position(화면 픽셀)에 창이나 위젯이 있다. 주지 않으면 지금 마우스가 있는 곳이다. 팝업이 떠 있으면 바깥을 눌러 닫을 수 있으므로 어디든 true다.
		// 누르고 있는 동안에는 부르지 말고 누른 순간의 결과를 뗄 때까지 쓴다.
		[[nodiscard]] bool WantsMouse(Vec2 _position) const { return IsOnUI({ _position.x / pixels.scale, _position.y / pixels.scale }); }
		[[nodiscard]] bool WantsMouse() const { return IsOnUI(input.mousePosition); }
		// 글자를 치거나 포커스를 옮기는 데 쓸 키면 true. 모달 창이 떠 있으면 어떤 키든 true다. TakeShortcut으로 받을 키는 알 수 없으므로 앱에도 간다
		[[nodiscard]] bool WantsKey(Key _key, KeyModifiers _modifiers = {}) const;

		// 커서의 위치. 백엔드가 한자 후보 창을 띄울 곳으로 쓴다. 읽는 값은 화면 픽셀이다.
		[[nodiscard]] Rect GetCaretRect() const { return pixels.ToPixels(caretRect); }
		void SetCaretRect(const Rect& _rect) { caretRect = _rect; }

		// 자동 레이아웃. BeginLayout과 EndLayout 사이에 상자와 위젯을 선언하면 EndLayout이
		// 크기와 위치를 계산해서 그린다. _rect는 전체가 쓸 자리이고 _root는 맨 바깥 상자다.
		// 위젯은 부르는 시점에 자기 위치를 모르므로 지난 프레임의 위치로 입력을 판정한다.
		//
		//   context.BeginLayout("Tools", { 0, 0, 300, 600 }, { .direction = Direction::Column, .gap = 4 });
		//   if (Button(context, "Save")) { ... }
		//   context.EndLayout();
		//
		// 겹쳐 부를 수 없다. 사이에 GetDrawList로 직접 그린 것은 레이아웃보다 아래에 깔린다.
		// _name은 ID 범위도 되므로 서로 다른 레이아웃에서는 같은 라벨을 써도 된다.
		void BeginLayout(std::string_view _name, const Rect& _rect, const BoxDesc& _root = {});
		void EndLayout();

		// _id를 준 상자는 GetLayoutRect로 위치를 알 수 있다. 짝을 맞추려면 BoxScope를 쓰는 것이 편하다.
		void OpenBox(const BoxDesc& _desc, WidgetId _id = InvalidWidgetId);
		void CloseBox();

		// 기본 글꼴의 글자. _wrap이면 남은 폭을 모두 쓰고 넘치는 글자는 다음 줄로 보낸다.
		void AddTextBox(std::string_view _text, Color _color, bool _wrap = false);

		// 지금 열린 상자에 직접 그린다. 위치가 정해지는 EndLayout에서 배경을 그린 뒤, 자식을 그리기 전에 불린다.
		// 그때까지 살아 있지 않을 지역 변수는 값으로 캡처한다. 상자마다 하나만 쓸 수 있다.
		using DrawFunction = std::function<void(DrawList&, const Rect&)>;
		void SetBoxDrawing(DrawFunction _draw);

		// 마지막으로 끝난 프레임에서의 위치. 그 프레임에 없던 상자는 값이 없다.
		[[nodiscard]] std::optional<LayoutRect> GetLayoutRect(WidgetId _id) const;

		// ScrollScope가 위로 밀린 거리. 한 번 정해지면 화면에서 사라졌다 돌아와도 남아 있다.
		// 끝을 넘는 값은 그 프레임의 레이아웃이 잘라 준다.
		[[nodiscard]] float GetScroll(WidgetId _id) const;
		void SetScroll(WidgetId _id, float _offset) { scrolls[_id].offset = _offset; }

		// TreeScope와 SectionScope가 펼쳐졌는지. 한 번도 바꾸지 않았으면 _default다.
		// 화면에서 사라졌다 돌아와도 남아 있다.
		[[nodiscard]] bool IsExpanded(WidgetId _id, bool _default = false) const;
		void SetExpanded(WidgetId _id, bool _expanded) { expanded[_id] = _expanded; }

		// 창. 만드는 것은 WindowScope이고 _id는 그 자리에서 GetId("제목")으로 얻은 값이다.
		// 위치와 크기는 창을 닫았다 열어도 남아 있다. 앱을 껐다 켜도 남기려면 SaveWindows를 쓴다.
		[[nodiscard]] std::optional<Rect> GetWindowRect(WidgetId _id) const;
		void SetWindowRect(WidgetId _id, const Rect& _rect);
		void RaiseWindow(WidgetId _id);    // 맨 앞으로 가져온다. 탭이면 그 탭을 고른다. 누르거나 새로 열면 저절로 온다
		[[nodiscard]] WidgetId GetHoveredWindow() const { return mouseTarget.window; }   // 마우스 아래의 맨 앞 창이나 팝업
		[[nodiscard]] WidgetId GetActiveWindow() const { return activeWindow; }     // 마지막으로 누르거나 연 창. 창 밖을 누르면 없다

		// 창을 붙여 두는 배치. DockSpace가 그 자리를 만들고, 사용자가 창을 끌어서 떼거나 붙이면 바뀐다.
		// 프레임 안에서 바꾸면 다음 프레임부터 적용된다.
		// 빈 DockNode면 모든 창이 떠 있다.
		void SetDockLayout(DockNode _layout);
		[[nodiscard]] DockNode GetDockLayout() const;
		[[nodiscard]] bool     IsWindowDocked(WidgetId _id) const;    // 이번 프레임의 DockSpace 뒤에 부른다

		// 사용자가 바꾼 창의 위치와 크기, 앞뒤 순서, 도킹 배치, 표의 열 폭을 글자로 바꾼다. 앱을 끌 때 저장했다가 켤 때 첫 프레임 전에 읽는다.
		// 파일은 앱이 다룬다. 어느 창이 열려 있는지는 앱이 정하므로 들어 있지 않다. 바뀐 것이 없으면 같은 글자가 나온다.
		// 앱의 창 밖에 있던 것은 앱의 창에서 떨어진 거리로 저장한다. 바탕 화면의 제자리에 나오게 하려면 앱의 창도 원래 자리에 연다.
		//   if (!context.LoadWindows(ReadFile("windows.txt")))
		//       context.SetDockLayout(DefaultLayout());
		[[nodiscard]] std::string SaveWindows() const;
		bool LoadWindows(std::string_view _text);    // 읽을 수 없으면 false이고 아무것도 바뀌지 않는다. 다음 프레임부터 적용된다

		// 팝업. 그리는 것은 PopupScope이고 _id는 그 자리에서 GetId("이름")으로 얻은 값이다.
		// _anchor의 아래에 열고, 자리가 모자라면 위에 연다. 주지 않으면 마우스 위치에 연다.
		// 팝업 안에서 열면 그 팝업의 자식이 되어 함께 떠 있고, 밖에서 열면 떠 있던 것을 모두 닫는다.
		// 바깥을 누르거나, Esc를 누르거나, 앱의 창이 포커스를 잃거나, PopupScope를 부르지 않은 프레임이 있으면 저절로 닫힌다.
		// 닫으려고 바깥을 왼쪽 버튼으로 누른 것은 뒤의 위젯에 전해지지 않는다.
		// 메뉴 바와 하위 메뉴는 여닫는 규칙이 조금 다르다. MenuScope가 대신 연다.
		void OpenPopup(WidgetId _id);
		void OpenPopup(WidgetId _id, const Rect& _anchor);
		void ClosePopup(WidgetId _id);    // 자식도 함께 닫는다
		void CloseAllPopups();            // 모달 창은 남는다
		[[nodiscard]] bool IsPopupOpen(WidgetId _id) const;

		// 모달 창. 그리는 것은 ModalScope이고 _id는 그 자리에서 GetId("이름")으로 얻은 값이다.
		// 떠 있는 동안 뒤쪽은 마우스, 키, 단축키를 받지 않는다. 앱의 창 밖으로 나간 창도 마찬가지다.
		// 바깥을 누르거나 앱의 창이 포커스를 잃어도 닫히지 않는다. ClosePopup이나 ModalScope::Close로 닫는다.
		// 다만 ModalScope를 부르지 않은 프레임이 있으면 저절로 닫힌다.
		// 어디서 열든 떠 있던 팝업은 닫히고, 먼저 열린 모달 창이 있으면 그 위에 뜬다.
		// 열리면 포커스가 ModalKey::Enter를 준 버튼에 있다. 글자 칸에서 시작하려면 OpenModal 뒤에 SetFocus를 부른다. 닫히면 열기 전의 자리로 돌아간다.
		void OpenModal(WidgetId _id);
		[[nodiscard]] bool IsModalOpen() const { return CountModals() > 0; }

		// 지금 DisabledScope 안이다. 그 안에서는 위젯 동작, 키, 단축키, 우클릭, 놓기가 모두 아무 일도 없다고 답하므로
		// 새 위젯을 만들 때 따로 확인하지 않아도 된다. 입력을 직접 읽는 위젯만 확인한다.
		[[nodiscard]] bool IsDisabled() const { return disabled; }

		// 레이아웃에 놓인 위젯 안에서 오른쪽 버튼을 누르고 뗐다. 우클릭 메뉴를 열 때 쓴다.
		[[nodiscard]] bool IsRightClicked(WidgetId _id) const;

		// 바로 앞에서 부른 위젯. Tooltip처럼 앞의 위젯에 덧붙이는 것이 쓴다.
		[[nodiscard]] WidgetId GetLastWidgetId() const { return lastWidgetId; }

		// 끌어서 놓기. 위젯에는 DragDrop.h의 DragSource와 DropTarget을 쓴다. 아래 넷은 그것이 부른다.
		[[nodiscard]] bool            IsDragging() const;    // 놓은 프레임까지 true
		[[nodiscard]] const std::any& GetDragValue() const { return drag.value; }
		void               SetDragSource(std::any _value, std::string_view _label);    // 누르고 있는 위젯이 매 프레임 부른다
		[[nodiscard]] bool IsDropHovered(WidgetId _id, std::type_index _type);         // 받는 곳으로 등록하고, 끌고 온 것이 위에 있는지 알려 준다
		[[nodiscard]] bool AcceptDrop(WidgetId _id);                                   // 받겠다고 알린다. 놓은 프레임이면 true

		// 마우스 커서의 모양. 매 프레임 화살표로 돌아가므로 원하는 동안 계속 부른다.
		void SetMouseCursor(MouseCursor _cursor) { mouseCursor = _cursor; }
		[[nodiscard]] MouseCursor GetMouseCursor() const { return mouseCursor; }

		// 레이아웃에 놓인 위젯용. 지난 프레임의 위치로 판정하므로 처음 나타난 프레임에는 반응하지 않는다.
		[[nodiscard]] ButtonState ButtonBehavior(WidgetId _id);
		[[nodiscard]] ButtonState ControlBehavior(WidgetId _id, const ControlDesc& _desc = {});

		// 누르고 있는 위젯이 뗄 때까지 값 하나를 기억하는 곳. 누르는 순간 0이 된다.
		// GetActiveId()가 자기 ID일 때만 쓴다.
		[[nodiscard]] double& GetActiveValue() { return activeValue; }

		// 라이브러리 안의 위젯만 쓴다
		[[nodiscard]] TextEditor& GetTextEditor() { return *textEditor; }

		// 디버그 창(DebugWindow.h)이 떠 있는 동안에만 뜻이 있다
		[[nodiscard]] bool        IsPicking() const;                 // 화면에서 위젯을 고르는 중이라 다른 위젯은 마우스에 반응하지 않는다
		[[nodiscard]] WidgetId    GetInspectedId() const;            // 디버그 창에서 고른 것. 없거나 ID가 없는 상자면 InvalidWidgetId
		[[nodiscard]] std::string GetIdPath(WidgetId _id) const;     // ID를 만든 라벨을 바깥부터 늘어놓은 것. "창 / 구역 / 위젯"

		// 상태 조회
		[[nodiscard]] const InputState& GetInput() const { return input; }
		[[nodiscard]] WidgetId      GetHoveredId() const { return hoveredId; }   // 마우스 아래의 위젯. 겹쳐 있으면 맨 위의 것 하나다. 누를 수 없게 한 것도 나온다
		[[nodiscard]] WidgetId      GetActiveId() const { return activeId; }   // 누르고 있는 위젯. 뗀 프레임까지 유지된다
		[[nodiscard]] bool          IsInFrame() const { return inFrame; }
		[[nodiscard]] std::uint64_t GetFrameCount() const { return frameCount; }   // 지금까지 시작한 프레임 수
		[[nodiscard]] float         GetDeltaTime() const { return deltaTime; }
		[[nodiscard]] Vec2          GetDisplaySize() const { return displaySize; }
		[[nodiscard]] Rect          GetDisplayRect() const { return { 0.0f, 0.0f, displaySize.x, displaySize.y }; }

	private:
		friend class DisabledScope;
		friend void DebugWindow(Context& _context, const DebugWindowDesc& _desc);
		friend class ScrollScope;    // 휠을 쓰고 안쪽 위젯의 포커스를 살핀다
		friend class WindowScope;    // 창을 옮기고 크기를 바꾼다
		friend class PopupScope;
		friend class ModalScope;
		friend class TreeScope;      // 들여쓰기의 깊이를 센다
		friend class TableScope;     // 열의 폭을 기억한다
		friend class TableRowScope;
		friend class ListRows;       // 가려져 있어도 만들어야 하는 줄을 찾는다
		friend class MenuBarScope;
		friend class MenuScope;
		friend bool MenuItem(Context& _context, std::string_view _label, const MenuItemDesc& _desc);
		friend bool ColorEdit(Context& _context, std::string_view _label, std::span<float, 3> _rgb, const ColorEditDesc& _desc);
		friend void Tooltip(Context& _context, std::string_view _text);
		friend void DockSpace(Context& _context);
		friend bool Tabs(Context& _context, std::string_view _label, int& _index, std::span<const std::string_view> _names, const TabsDesc& _desc);

		static constexpr WidgetId TooltipId = HashId("##ReverieTooltip", InvalidWidgetId);
		static constexpr WidgetId DragLabelId = HashId("##ReverieDragLabel", InvalidWidgetId);

		struct WindowState
		{
			Rect          rect;                 // 사용자가 정한 위치. 붙어 있는 동안에는 떠 있던 곳이 남아 있다
			Rect          shown;                // 화면 밖으로 나가지 않게 당긴 위치
			Rect          hitRect;              // 크기를 바꾸는 바깥쪽 테두리까지 포함한다
			Vec2          minSize;
			bool          placed = false;       // rect가 정해졌다
			bool          docked = false;
			bool          hidden = false;       // 그리지 않는다. 다른 탭에 가려졌거나, 막 나타나서 아직 자리가 없다
			bool          behindTab = false;
			bool          detached = false;     // 자기만의 OS 창에 그린다
			std::string   title;                // 다른 창이 그리는 탭에 쓴다
			std::uint64_t lastFrame = 0;        // 마지막으로 불린 프레임
			std::uint32_t serial = 0;           // 처음 열린 순서. Ctrl+Tab은 이 순서로 돈다
			WidgetId      lastFocus = InvalidWidgetId;    // Ctrl+Tab으로 돌아오면 여기로 간다
			DrawList      drawList;
		};

		// ListRows의 한 줄. 위젯은 자기가 있는 줄을 기억해서, 가려져도 그 줄을 계속 만들게 한다
		struct RowPlace
		{
			WidgetId list = InvalidWidgetId;
			int      index = -1;

			[[nodiscard]] bool operator==(const RowPlace&) const = default;
		};

		// 이번 프레임에 불린, 키보드를 받을 수 있는 위젯
		struct FocusEntry
		{
			WidgetId            id = InvalidWidgetId;
			WidgetId            window = InvalidWidgetId;
			WidgetId            scroll = InvalidWidgetId;     // 가장 안쪽의 ScrollScope
			WidgetId            menuBar = InvalidWidgetId;    // 메뉴 바의 제목이면 그 메뉴 바
			RowPlace            listRow;
			std::optional<Rect> rect;                         // 레이아웃 밖에 놓인 위젯만
			bool                text = false;
			bool                row = false;
			bool                selected = false;
			bool                isDefault = false;

			[[nodiscard]] bool IsSameList(const FocusEntry& _other) const { return row && _other.row && window == _other.window && scroll == _other.scroll; }
		};

		struct FocusTarget
		{
			WidgetId id = InvalidWidgetId;
			bool     editing = false;
		};

		// 키보드로 연 팝업이 닫히면 돌아갈 곳
		struct FocusReturn
		{
			WidgetId    popup = InvalidWidgetId;
			FocusTarget target;
		};

		struct PopupState
		{
			WidgetId      id = InvalidWidgetId;
			Rect          anchor;
			std::uint64_t openedFrame = 0;
			WidgetId      menuBar = InvalidWidgetId;    // 메뉴 바의 제목이 열었으면 그 메뉴 바
			bool          submenu = false;              // anchor의 옆에 뜨고, 부모를 눌러도 닫히지 않는다
			bool          takesFocus = false;           // 키보드로 열었거나 모달 창이다. 내용이 나타나면 포커스가 들어간다
			bool          modal = false;
		};

		struct DragState
		{
			WidgetId    source = InvalidWidgetId;
			std::any    value;
			std::string label;
		};

		struct DropEntry
		{
			WidgetId        id = InvalidWidgetId;
			WidgetId        window = InvalidWidgetId;
			std::type_index type;
		};

		struct MouseTarget
		{
			WidgetId window = InvalidWidgetId;    // 마우스 아래의 창이나 팝업. 없으면 바탕이다
			bool     blocked = false;             // 팝업이 떠 있어서 그 밖의 것은 반응하지 않는다

			[[nodiscard]] bool operator==(const MouseTarget&) const = default;
		};

		// 창, 팝업, 툴팁은 저마다 레이아웃과 DrawList를 가진 층이다.
		// 레이아웃 중간에 시작해도 되고, 끝나면 하던 것으로 돌아간다.
		struct SavedLayer
		{
			std::unique_ptr<LayoutTree> layout;
			bool                        inLayout = false;
			WidgetId                    window = InvalidWidgetId;
			DrawList*                   drawList = nullptr;
			int                         treeDepth = 0;
			bool                        disabled = false;
		};

		[[nodiscard]] ButtonState UpdateButton(WidgetId _id, const Rect& _rect, bool _disabled);    // DisabledScope 안에서도 움직여야 하는 스크롤바는 이것을 바로 부른다
		void                SetDisabled(bool _disabled);
		[[nodiscard]] float GetOpacity() const { return disabled ? theme.disabledOpacity : 1.0f; }

		WindowState& BeginLayer(WidgetId _id);    // 층은 누를 수 있는 상태로 시작한다
		void         EndLayer();
		WindowState& BeginWindow(WidgetId _id, const Rect& _initialRect);
		void         OrderWindow(WidgetId _id);    // 떠 있는 창은 맨 앞으로, 붙은 창은 맨 뒤로 옮긴다
		void         ApplySavedOrder();
		void         BeginFloating(WidgetId _id, const BoxDesc& _root, std::function<Vec2(Vec2)> _place);    // 크기를 내용에 맞춘다
		void         EndFloating();

		[[nodiscard]] MouseTarget FindMouseTarget(std::uint64_t _frame) const;    // 그 프레임에 있던 것 중에서 찾는다
		[[nodiscard]] WidgetId    FindWindowAt(Vec2 _position, std::uint64_t _frame) const;    // 팝업은 없는 것으로 친다
		[[nodiscard]] bool        IsMouseOnCurrentWindow() const { return input.mouseInside && !mouseTarget.blocked && mouseTarget.window == currentWindow; }
		[[nodiscard]] bool        IsOnUI(Vec2 _position) const;
		void UpdateMouseTarget();
		void CloseMissingPopups();
		[[nodiscard]] std::size_t CountModals() const;               // popups에서 모달 창은 언제나 팝업보다 앞에 있다
		[[nodiscard]] WidgetId    GetOpenMenuBar() const;            // 펼친 메뉴가 있는 메뉴 바
		[[nodiscard]] bool        IsMenuWindow(WidgetId _id) const;  // 모달 창이 아닌 팝업
		[[nodiscard]] bool        IsInTopModal() const { return !popups.empty() && popups.back().modal && popups.back().id == currentWindow; }
		void CloseSubmenu();    // 지금 팝업에서 연 하위 메뉴

		void RecordLabel(std::string_view _label, WidgetId _id) const;
		[[nodiscard]] bool UpdatePicking();    // true면 이번 프레임의 마우스는 디버그 창이 고르는 데 쓴다
		void DrawInspectedMark();

		void ProcessInputQueue();
		void UpdateClickCount();
		void UpdateDrag();
		void UpdateFocus();
		void HandleFocusKey();
		void MoveFocus(const FocusTarget& _target);    // 키보드로 옮긴다
		void StepFocus(bool _backward);                // Tab
		void StepWindow(bool _backward);               // Ctrl+Tab
		void StepMenu(bool _backward);                 // 메뉴 바의 옆 메뉴를 연다
		void EnterMenuBar();
		void LeaveMenuBar();
		void MoveFocusByKey(Key _key, KeyModifiers _modifiers);
		void FocusPopup(WidgetId _id);                 // 키보드로 연 팝업. 닫히면 지금 포커스로 돌아온다
		void UpdatePopupFocus();
		void UpdateWindowFocus();
		void ReplaceLostFocus();
		void DrawFocusMark();
		[[nodiscard]] const FocusEntry* FindFocusEntry(WidgetId _id) const;
		[[nodiscard]] const FocusEntry* FindFirstFocus(WidgetId _window, bool _last = false) const;    // 목록이면 고른 줄
		[[nodiscard]] const FocusEntry* FindFocusToward(const FocusEntry& _from, Key _key) const;
		[[nodiscard]] std::optional<LayoutRect> GetFocusRect(const FocusEntry& _entry) const;
		[[nodiscard]] FocusEntry MakeFocusEntry(WidgetId _id) const;
		[[nodiscard]] bool HasFocusArrived(WidgetId _id) const { return !disabled && arrivedId == _id && arrivedFrame == frameCount; }
		void UpdateDropTarget();
		void BeginWindowMove(WidgetId _id, const Rect& _grab);    // _grab은 누른 제목 줄이나 탭
		void UpdateWindowMove();
		void ReorderMovingTab();
		[[nodiscard]] std::optional<Vec2> MeasureDockedWindow(WidgetId _id, std::uint64_t _frame) const;    // 그 프레임에 없던 창은 값이 없다
		[[nodiscard]] bool DrawDockGuides();    // 그린 것이 있으면 true
		void UpdateDockSplitters();
		[[nodiscard]] bool IsOnDockSplitter(Vec2 _position) const;    // 끌어서 창의 크기를 바꾸는 곳
		void ArrangeDock(DrawList& _draw, const Rect& _rect);
		[[nodiscard]] bool NeedsDetaching(WidgetId _id, const Rect& _rect) const;    // 창, 팝업, 툴팁을 _rect에 놓으면 OS 창이 필요하다
		[[nodiscard]] bool IsMovingOverDock() const;                                 // 옮기는 창을 지금 놓으면 붙일 수 있는 곳에 마우스가 있다
		[[nodiscard]] Rect GetScreenAt(Vec2 _position) const;                        // 가장 가까운 모니터
		[[nodiscard]] Rect GetReachableArea(const Rect& _window) const;              // 떠 있는 창의 제목 줄이 나갈 수 없는 범위
		[[nodiscard]] Rect GetFloatingArea(Vec2 _anchor) const;                      // 팝업과 툴팁이 들어갈 범위
		void DrawDragLabel();
		void DrawDropMark();

	private:
		PixelGrid     pixels;
		Vec2          displayPixels;            // BeginFrame이 받은 그대로
		Vec2          displaySize;
		float         deltaTime = 0.0f;
		std::uint64_t frameCount = 0;
		bool          inFrame = false;

		std::vector<InputEvent> inputQueue;
		InputState              input;

		std::vector<WidgetId> idStack = { InvalidWidgetId };
		WidgetId              hoveredId = InvalidWidgetId;       // 지난 프레임에 확정된 것
		WidgetId              nextHoveredId = InvalidWidgetId;   // 이번 프레임의 후보. 마지막 것이 이긴다
		WidgetId              activeId = InvalidWidgetId;
		bool                  activeSeen = false;            // active 위젯이 이번 프레임에도 불렸는지
		double                activeValue = 0.0;
		RowPlace              currentRow;                    // 지금 만드는 줄
		RowPlace              activeRow;                     // active 위젯이 있는 줄

		double time = 0.0;              // deltaTime의 합
		double lastPressTime = 0.0;     // 더블클릭 판정용
		Vec2   lastPressPosition;
		bool   dragging = false;        // 마지막으로 누른 뒤 3픽셀 넘게 움직였다

		bool                        navigation = true;
		WidgetId                    focusId = InvalidWidgetId;
		bool                        editing = false;        // 포커스가 있는 칸에 글자를 치는 중이다
		bool                        wasEditing = false;     // 이번 프레임을 시작할 때 그랬다
		bool                        focusVisible = false;   // 키보드로 옮겼다. 마우스로 누르면 꺼진다
		WidgetId                    arrivedId = InvalidWidgetId;    // 방향키로 막 옮겨 간 위젯과, 그것을 알릴 프레임
		std::uint64_t               arrivedFrame = 0;
		KeyModifiers                arrivedModifiers;
		Rect                        lostRect;               // 포커스가 있던 위젯이 사라졌을 때 가까운 것을 찾는다
		FocusEntry                  lostEntry;
		RowPlace                    nextFocusRow;           // 다음 프레임에 포커스를 받을 줄. 아직 만들지 않은 줄일 수 있어서 위젯 대신 번호로 정한다
		RowPlace                    focusRow;               // 지난 프레임에 정한 것
		ScrollScope*                scrollScope = nullptr;              // 지금 열려 있는 가장 안쪽의 ScrollScope
		WidgetId                    currentScroll = InvalidWidgetId;    // 그 ID
		WidgetId                    enteredWindow = InvalidWidgetId;    // Ctrl+Tab으로 온 창. 내용이 나타나면 포커스가 들어간다
		std::uint32_t               windowSerial = 0;
		std::vector<FocusReturn>    focusReturns;           // 부모에서 자식으로
		FocusTarget                 beforeMenu;             // F10을 누르기 전의 포커스
		bool                        keyTaken = false;       // 이번 프레임에 위젯이 키를 썼다. 이때 연 팝업은 키보드로 연 것이다
		bool                        popupBacked = false;    // 이번 프레임에 Esc나 왼쪽 키로 팝업 하나만 닫았다
		bool                        mouseIgnored = false;   // 키보드로 팝업을 쓰고 있다. 마우스가 움직일 때까지 그 아래의 것이 반응하지 않는다
		bool                        focusSeen = false;    // focus 위젯이 이번 프레임에도 불렸는지
		bool                        focusIsNew = false;   // 막 정해져서 위젯이 아직 없을 수 있다
		bool                        revealFocus = false;  // 클릭이 아닌 방법으로 옮겨 가서 화면 밖에 있을 수 있다
		std::vector<FocusEntry>     focusOrder;           // 이번 프레임에 불린 순서
		Rect                        caretRect;
		std::unique_ptr<TextEditor> textEditor;           // 포커스는 하나뿐이라 편집 상태도 하나면 된다
		ClipboardAccess             clipboard;
		std::string                 localClipboard;

		std::unique_ptr<FontAtlas> atlas;
		Font*                      defaultFont = nullptr;   // atlas가 소유한다
		Theme                      theme;

		std::unique_ptr<LayoutTree>              layout;            // 지금 층의 것
		std::vector<SavedLayer>                  outerLayers;       // 바깥에서 안으로
		std::vector<std::unique_ptr<LayoutTree>> spareLayouts;      // 메모리를 다시 쓴다
		bool                                     inLayout = false;
		std::unordered_map<WidgetId, LayoutRect> layoutRects;       // 마지막으로 끝난 프레임
		std::unordered_map<WidgetId, LayoutRect> nextLayoutRects;   // 이번 프레임에 모으는 중

		struct ScrollState
		{
			float offset = 0.0f;
			float shown = 0.0f;    // 지난 레이아웃이 실제로 민 거리
		};
		std::unordered_map<WidgetId, ScrollState> scrolls;
		std::unordered_map<WidgetId, bool>        expanded;
		std::unordered_map<WidgetId, std::vector<float>> columnWidths;    // 사용자가 바꾼 표만. Fixed인 열은 폭, Grow인 열은 비율이다

		// 마지막으로 연 색 고르기 상자. 회색이나 검은색을 지나도 고르던 색상과 채도를 잃지 않게 한다
		struct PickedColor
		{
			WidgetId             id = InvalidWidgetId;
			std::array<float, 3> rgb = {};
			float                hue = 0.0f;
			float                saturation = 0.0f;
			float                value = 0.0f;
		};
		PickedColor pickedColor;

		int                                       treeDepth = 0;          // 지금 층에서 열려 있는 TreeScope의 수
		bool                                      contentMoved = false;   // 지난 프레임에 스크롤이나 창이 움직여서 hoveredId가 낡았다
		bool                                      pressWaited = false;    // 그 때문에 누름을 한 번 미뤘다

		std::unordered_map<WidgetId, WindowState> windows;                             // 닫힌 창도 위치를 기억한다
		std::vector<WidgetId>                     windowOrder;                         // 뒤에서 앞으로
		std::vector<WidgetId>                     savedOrder;                          // LoadWindows가 읽은 순서. 다음에 창이 나온 프레임에 한 번 적용한다
		std::uint64_t                             savedOrderFrame = 0;                 // 읽은 프레임
		Rect                                      windowArea;                          // 앱의 창 안에서 떠 있는 창의 제목 줄이 나갈 수 없는 범위
		std::vector<PopupState>                   popups;                              // 떠 있는 것. 모달 창이 먼저고, 그다음이 부모에서 자식으로 팝업
		WidgetId                                  currentWindow = InvalidWidgetId;     // 지금 창이나 팝업 안이면 그 ID
		WidgetId                                  currentMenuBar = InvalidWidgetId;    // 지금 MenuBarScope 안이면 그 ID
		MouseTarget                               mouseTarget;
		WidgetId                                  activeWindow = InvalidWidgetId;
		Rect                                      windowGrab;                          // 끌기 시작할 때의 위치
		MouseCursor                               mouseCursor = MouseCursor::Arrow;

		bool        disabled = false;           // 지금 DisabledScope 안이다
		WidgetId    lastWidgetId = InvalidWidgetId;
		float       hoveredTime = 0.0f;         // hoveredId가 바뀌거나 무언가 누른 뒤로 지난 시간
		bool        tooltipShown = false;
		Vec2        rightPressPosition;
		MouseTarget rightPressTarget;

		std::unique_ptr<DockTree> dock;
		std::unique_ptr<DockNode> nextDockLayout;    // 다음 프레임에 적용할 것
		std::uint64_t             dockFrame = 0;     // 마지막으로 DockSpace를 부른 프레임
		DrawList                  dockGuideList;     // 모든 창보다 위에 그린다
		DrawList                  modalDimList;

		WidgetId                  movingWindow = InvalidWidgetId;    // 제목 줄을 누르고 있는 창
		Rect                      moveStartRect;                     // 옮기기 전으로 되돌릴 값들
		std::unique_ptr<DockNode> moveStartDock;                     // 붙어 있던 창을 뗐을 때만 있다

		DragState              drag;                              // 누르고 있는 위젯이 끌 수 있는 것이면 그 값
		std::vector<DropEntry> dropTargets;                       // 지난 프레임에 불린 순서. UpdateDropTarget 뒤로는 이번 프레임의 것
		WidgetId               dropId = InvalidWidgetId;          // 끌고 온 것이 위에 있는 받는 곳
		WidgetId               dropWindow = InvalidWidgetId;
		bool                   dropAccepted = false;
		bool                   dragScrolled = false;              // 이번 프레임에 끄는 동안의 스크롤을 한 영역이 가져갔다

		DrawList  drawList;                         // 창이 아닌 것
		DrawList* currentDrawList = &drawList;
		DrawData  drawData;

		std::unique_ptr<Inspector> inspector;       // 디버그 창이 떠 있을 때만 있다

		Vec2                        desktopOrigin;      // 앱의 창 안쪽 왼쪽 위. 화면 픽셀
		std::vector<Rect>           screens;            // 앱의 창 기준. 비어 있으면 창이 밖으로 나가지 않는다
		std::vector<DetachedWindow> detachedWindows;
	};
}
