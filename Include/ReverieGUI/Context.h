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
#include "ReverieGUI/Theme.h"
#include "ReverieGUI/Types.h"
#include "ReverieGUI/WidgetId.h"

namespace Reverie
{
	class LayoutTree;
	class TextEditor;
	class DockTree;
	struct DockNode;
	struct MenuItemDesc;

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
		void AddKey(Key _key, KeyModifiers _modifiers = {});     // 누름과 자동 반복. 뗌은 알리지 않는다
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
		[[nodiscard]] WidgetId GetId(std::string_view _label) const { return HashId(GetIdPart(_label), idStack.back()); }
		[[nodiscard]] WidgetId GetId(std::uint64_t _value) const { return HashId(_value, idStack.back()); }
		void PushId(std::string_view _label) { idStack.push_back(GetId(_label)); }
		void PushId(std::uint64_t _value) { idStack.push_back(GetId(_value)); }
		void PopId();

		// 위젯 동작. 그리지 않고 왼쪽 버튼 입력만 판정한다. 새 위젯을 만들 때 쓴다.
		// 나중에 부른 위젯이 위에 있는 것으로 본다. 그리는 순서와 같다.
		[[nodiscard]] ButtonState ButtonBehavior(WidgetId _id, const Rect& _rect);

		// 키보드 포커스. 키보드 입력은 포커스가 있는 위젯 하나만 받는다.
		// 위젯을 누르거나 Tab을 누르면 옮겨 가고, 다른 곳을 누르거나 그 위젯이 사라지면 풀린다.
		// 앱이 정할 때는 위젯이 나타나기 한 프레임 전에 불러도 된다. InvalidWidgetId면 푼다.
		void SetFocus(WidgetId _id);
		[[nodiscard]] WidgetId GetFocusId() const { return focusId; }

		// 키보드를 받는 위젯이 매 프레임 부른다. 포커스가 있으면 true. 부른 순서가 Tab 순서다.
		// Tab은 같은 창 안에서만 돈다.
		[[nodiscard]] bool FocusBehavior(WidgetId _id);

		// 글자를 입력받는 중이면 true. 앱은 이때 키보드 단축키를 처리하지 않는 것이 좋다.
		[[nodiscard]] bool WantsTextInput() const { return focusId != InvalidWidgetId; }

		// UI를 다른 것 위에 겹쳐 그리는 앱이 입력을 나눌 때 쓴다. true면 앱은 그 입력을 처리하지 않는다. 프레임 밖에서 부른다.
		// _position(화면 픽셀)에 창이나 위젯이 있다. 주지 않으면 지금 마우스가 있는 곳이다. 팝업이 떠 있으면 바깥을 눌러 닫을 수 있으므로 어디든 true다.
		// 누르고 있는 동안에는 부르지 말고 누른 순간의 결과를 뗄 때까지 쓴다.
		[[nodiscard]] bool WantsMouse(Vec2 _position) const { return IsOnUI({ _position.x / pixels.scale, _position.y / pixels.scale }); }
		[[nodiscard]] bool WantsMouse() const { return IsOnUI(input.mousePosition); }
		// Esc는 팝업을 닫거나 끌기를 취소하는 데도 쓴다
		[[nodiscard]] bool WantsKey(Key _key) const { return WantsTextInput() || (_key == Key::Escape && (!popups.empty() || activeId != InvalidWidgetId)); }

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
		// 위치와 크기는 창을 닫았다 열어도 남아 있다. 앱을 끌 때 GetWindowRect를 저장했다가 켤 때 SetWindowRect로 되돌린다.
		[[nodiscard]] std::optional<Rect> GetWindowRect(WidgetId _id) const;
		void SetWindowRect(WidgetId _id, const Rect& _rect);
		void RaiseWindow(WidgetId _id);    // 맨 앞으로 가져온다. 탭이면 그 탭을 고른다. 누르거나 새로 열면 저절로 온다
		[[nodiscard]] WidgetId GetHoveredWindow() const { return mouseTarget.window; }   // 마우스 아래의 맨 앞 창이나 팝업
		[[nodiscard]] WidgetId GetActiveWindow() const { return activeWindow; }     // 마지막으로 누르거나 연 창. 창 밖을 누르면 없다

		// 창을 붙여 두는 배치. DockSpace가 그 자리를 만들고, 사용자가 창을 끌어서 떼거나 붙이면 바뀐다.
		// 프레임 안에서 바꾸면 다음 프레임부터 적용된다.
		// 앱을 끌 때 GetDockLayout을 저장했다가 켤 때 되돌리면 사용자가 바꾼 배치가 남는다. 빈 DockNode면 모든 창이 떠 있다.
		void SetDockLayout(DockNode _layout);
		[[nodiscard]] DockNode GetDockLayout() const;
		[[nodiscard]] bool     IsWindowDocked(WidgetId _id) const;    // 이번 프레임의 DockSpace 뒤에 부른다

		// 팝업. 그리는 것은 PopupScope이고 _id는 그 자리에서 GetId("이름")으로 얻은 값이다.
		// _anchor의 아래에 열고, 자리가 모자라면 위에 연다. 주지 않으면 마우스 위치에 연다.
		// 팝업 안에서 열면 그 팝업의 자식이 되어 함께 떠 있고, 밖에서 열면 떠 있던 것을 모두 닫는다.
		// 바깥을 누르거나, Esc를 누르거나, 앱의 창이 포커스를 잃거나, PopupScope를 부르지 않은 프레임이 있으면 저절로 닫힌다.
		// 닫으려고 바깥을 왼쪽 버튼으로 누른 것은 뒤의 위젯에 전해지지 않는다.
		// 메뉴 바와 하위 메뉴는 여닫는 규칙이 조금 다르다. MenuScope가 대신 연다.
		void OpenPopup(WidgetId _id);
		void OpenPopup(WidgetId _id, const Rect& _anchor);
		void ClosePopup(WidgetId _id);    // 자식도 함께 닫는다
		void CloseAllPopups() { popups.clear(); }
		[[nodiscard]] bool IsPopupOpen(WidgetId _id) const;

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

		// 누르고 있는 위젯이 뗄 때까지 값 하나를 기억하는 곳. 누르는 순간 0이 된다.
		// GetActiveId()가 자기 ID일 때만 쓴다.
		[[nodiscard]] double& GetActiveValue() { return activeValue; }

		// 라이브러리 안의 위젯만 쓴다
		[[nodiscard]] TextEditor& GetTextEditor() { return *textEditor; }

		// 상태 조회
		[[nodiscard]] const InputState& GetInput() const { return input; }
		[[nodiscard]] WidgetId      GetHoveredId() const { return hoveredId; }   // 지금 누르면 눌리는 위젯. 겹쳐 있으면 맨 위의 것 하나다
		[[nodiscard]] WidgetId      GetActiveId() const { return activeId; }   // 누르고 있는 위젯. 뗀 프레임까지 유지된다
		[[nodiscard]] bool          IsInFrame() const { return inFrame; }
		[[nodiscard]] std::uint64_t GetFrameCount() const { return frameCount; }   // 지금까지 시작한 프레임 수
		[[nodiscard]] float         GetDeltaTime() const { return deltaTime; }
		[[nodiscard]] Vec2          GetDisplaySize() const { return displaySize; }
		[[nodiscard]] Rect          GetDisplayRect() const { return { 0.0f, 0.0f, displaySize.x, displaySize.y }; }

	private:
		friend class ScrollScope;    // 휠을 쓰고 안쪽 위젯의 포커스를 살핀다
		friend class WindowScope;    // 창을 옮기고 크기를 바꾼다
		friend class PopupScope;
		friend class TreeScope;      // 들여쓰기의 깊이를 센다
		friend class MenuBarScope;
		friend class MenuScope;
		friend bool MenuItem(Context& _context, std::string_view _label, const MenuItemDesc& _desc);
		friend bool ColorEdit(Context& _context, std::string_view _label, std::span<float, 3> _rgb, Size _width);
		friend void Tooltip(Context& _context, std::string_view _text);
		friend void DockSpace(Context& _context);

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
			DrawList      drawList;
		};

		struct FocusEntry
		{
			WidgetId id = InvalidWidgetId;
			WidgetId window = InvalidWidgetId;
		};

		struct PopupState
		{
			WidgetId      id = InvalidWidgetId;
			Rect          anchor;
			std::uint64_t openedFrame = 0;
			WidgetId      menuBar = InvalidWidgetId;    // 메뉴 바의 제목이 열었으면 그 메뉴 바
			bool          submenu = false;              // anchor의 옆에 뜨고, 부모를 눌러도 닫히지 않는다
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
		};

		WindowState& BeginLayer(WidgetId _id);
		void         EndLayer();
		WindowState& BeginWindow(WidgetId _id, const Rect& _initialRect);
		void         OrderWindow(WidgetId _id);    // 떠 있는 창은 맨 앞으로, 붙은 창은 맨 뒤로 옮긴다
		void         BeginFloating(WidgetId _id, const BoxDesc& _root, std::function<Vec2(Vec2)> _place);    // 크기를 내용에 맞춘다
		void         EndFloating();

		[[nodiscard]] MouseTarget FindMouseTarget(std::uint64_t _frame) const;    // 그 프레임에 있던 것 중에서 찾는다
		[[nodiscard]] WidgetId    FindWindowAt(Vec2 _position, std::uint64_t _frame) const;    // 팝업은 없는 것으로 친다
		[[nodiscard]] bool        IsMouseOnCurrentWindow() const { return input.mouseInside && !mouseTarget.blocked && mouseTarget.window == currentWindow; }
		[[nodiscard]] bool        IsOnUI(Vec2 _position) const;
		void UpdateMouseTarget();
		void CloseMissingPopups();
		void CloseSubmenu();    // 지금 팝업에서 연 하위 메뉴

		void ProcessInputQueue();
		void UpdateClickCount();
		void UpdateDrag();
		void UpdateFocus();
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

		double time = 0.0;              // deltaTime의 합
		double lastPressTime = 0.0;     // 더블클릭 판정용
		Vec2   lastPressPosition;
		bool   dragging = false;        // 마지막으로 누른 뒤 3픽셀 넘게 움직였다

		WidgetId                    focusId = InvalidWidgetId;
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
		Rect                                      windowArea;                          // 앱의 창 안에서 떠 있는 창의 제목 줄이 나갈 수 없는 범위
		std::vector<PopupState>                   popups;                              // 떠 있는 것. 부모에서 자식으로
		WidgetId                                  currentWindow = InvalidWidgetId;     // 지금 창이나 팝업 안이면 그 ID
		WidgetId                                  currentMenuBar = InvalidWidgetId;    // 지금 MenuBarScope 안이면 그 ID
		MouseTarget                               mouseTarget;
		WidgetId                                  activeWindow = InvalidWidgetId;
		Rect                                      windowGrab;                          // 끌기 시작할 때의 위치
		MouseCursor                               mouseCursor = MouseCursor::Arrow;

		WidgetId    lastWidgetId = InvalidWidgetId;
		float       hoveredTime = 0.0f;         // hoveredId가 바뀌거나 무언가 누른 뒤로 지난 시간
		bool        tooltipShown = false;
		Vec2        rightPressPosition;
		MouseTarget rightPressTarget;

		std::unique_ptr<DockTree> dock;
		std::unique_ptr<DockNode> nextDockLayout;    // 다음 프레임에 적용할 것
		std::uint64_t             dockFrame = 0;     // 마지막으로 DockSpace를 부른 프레임
		DrawList                  dockGuideList;     // 모든 창보다 위에 그린다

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

		Vec2                        desktopOrigin;      // 앱의 창 안쪽 왼쪽 위. 화면 픽셀
		std::vector<Rect>           screens;            // 앱의 창 기준. 비어 있으면 창이 밖으로 나가지 않는다
		std::vector<DetachedWindow> detachedWindows;
	};
}
