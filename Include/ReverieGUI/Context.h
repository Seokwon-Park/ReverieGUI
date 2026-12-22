#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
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

	// 누를 수 있는 위젯의 이번 프레임 상태
	struct ButtonState
	{
		bool hovered = false;   // 마우스가 위에 있다. 겹친 위젯 중 맨 위 하나만 true
		bool held = false;      // 이 위젯에서 누른 채로 있다. 마우스가 밖으로 나가도 유지된다
		bool clicked = false;   // 안에서 누르고 안에서 뗐다. 한 프레임만 true
	};

	// UI 하나의 모든 상태. 전역 상태가 없으므로 여러 개를 만들어도 서로 섞이지 않는다.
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

		// 입력. 백엔드가 이벤트를 받을 때마다 부른다. 프레임 안팎 어디서든 부를 수 있고
		// 다음 BeginFrame부터 반영된다.
		void AddMousePosition(Vec2 _position);                   // 창 안쪽 왼쪽 위 기준 픽셀
		void AddMouseLeave();                                    // 마우스가 창 밖으로 나갔다
		void AddMouseButton(MouseButton _button, bool _down);
		void AddMouseCancel();                                   // 포커스를 잃는 등으로 뗌을 받을 수 없다. 클릭으로 치지 않는다

		// 글꼴. 메모리에 읽어 둔 .ttf/.otf 파일을 받아 복사한다. 읽을 수 없으면 nullptr.
		// 처음 추가한 것이 위젯이 쓰는 기본 글꼴이 된다. 하나도 없으면 위젯은 글자 없이 그린다.
		// 파일 내용을 끝까지 검사하지는 않으므로 믿을 수 있는 글꼴만 쓴다.
		Font* AddFont(std::span<const std::uint8_t> _file, float _pixelSize);
		void  SetDefaultFont(Font* _font) { defaultFont = _font; }
		[[nodiscard]] Font* GetDefaultFont() const { return defaultFont; }

		// 위젯의 색과 크기
		[[nodiscard]] Theme&       GetTheme() { return theme; }
		[[nodiscard]] const Theme& GetTheme() const { return theme; }

		// 프레임. 반드시 BeginFrame -> EndFrame 순서로 짝을 맞춘다.
		// _deltaTime은 초, _displaySize는 픽셀. 최소화된 창처럼 크기가 0이어도 된다.
		void BeginFrame(float _deltaTime, Vec2 _displaySize);
		void EndFrame();

		// 그리기. GetDrawList는 프레임 안에서, GetDrawData는 EndFrame 뒤에 부른다.
		[[nodiscard]] DrawList&       GetDrawList();
		[[nodiscard]] const DrawData& GetDrawData() const;

		// 위젯 ID. 같은 라벨을 여러 번 쓸 때 PushId로 구별한다.
		[[nodiscard]] WidgetId GetId(std::string_view _label) const { return HashId(GetIdPart(_label), idStack.back()); }
		[[nodiscard]] WidgetId GetId(std::uint64_t _value) const { return HashId(_value, idStack.back()); }
		void PushId(std::string_view _label) { idStack.push_back(GetId(_label)); }
		void PushId(std::uint64_t _value) { idStack.push_back(GetId(_value)); }
		void PopId();

		// 위젯 동작. 그리지 않고 왼쪽 버튼 입력만 판정한다. 새 위젯을 만들 때 쓴다.
		// 나중에 부른 위젯이 위에 있는 것으로 본다. 그리는 순서와 같다.
		[[nodiscard]] ButtonState ButtonBehavior(WidgetId _id, const Rect& _rect);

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

		// 마지막으로 끝난 프레임에서의 위치. 그 프레임에 없던 상자는 값이 없다.
		[[nodiscard]] std::optional<LayoutRect> GetLayoutRect(WidgetId _id) const;

		// 레이아웃에 놓인 위젯용. 지난 프레임의 위치로 판정하므로 처음 나타난 프레임에는 반응하지 않는다.
		[[nodiscard]] ButtonState ButtonBehavior(WidgetId _id);

		// 누르고 있는 위젯이 뗄 때까지 값 하나를 기억하는 곳. 누르는 순간 0이 된다.
		// GetActiveId()가 자기 ID일 때만 쓴다.
		[[nodiscard]] double& GetActiveValue() { return activeValue; }

		// 상태 조회
		[[nodiscard]] const InputState& GetInput() const { return input; }
		[[nodiscard]] WidgetId      GetHotId() const { return hotId; }         // 마우스 아래의 위젯
		[[nodiscard]] WidgetId      GetActiveId() const { return activeId; }   // 누르고 있는 위젯. 뗀 프레임까지 유지된다
		[[nodiscard]] bool          IsInFrame() const { return inFrame; }
		[[nodiscard]] std::uint64_t GetFrameCount() const { return frameCount; }   // 지금까지 시작한 프레임 수
		[[nodiscard]] float         GetDeltaTime() const { return deltaTime; }
		[[nodiscard]] Vec2          GetDisplaySize() const { return displaySize; }
		[[nodiscard]] Rect          GetDisplayRect() const { return { 0.0f, 0.0f, displaySize.x, displaySize.y }; }

	private:
		void ProcessInputQueue();

	private:
		Vec2          displaySize;
		float         deltaTime = 0.0f;
		std::uint64_t frameCount = 0;
		bool          inFrame = false;

		std::vector<InputEvent> inputQueue;
		InputState              input;

		std::vector<WidgetId> idStack = { InvalidWidgetId };
		WidgetId              hotId = InvalidWidgetId;       // 지난 프레임에 확정된 것
		WidgetId              nextHotId = InvalidWidgetId;   // 이번 프레임의 후보. 마지막 것이 이긴다
		WidgetId              activeId = InvalidWidgetId;
		bool                  activeSeen = false;            // active 위젯이 이번 프레임에도 불렸는지
		double                activeValue = 0.0;

		std::unique_ptr<FontAtlas> atlas;
		Font*                      defaultFont = nullptr;   // atlas가 소유한다
		Theme                      theme;

		std::unique_ptr<LayoutTree>              layout;
		bool                                     inLayout = false;
		std::unordered_map<WidgetId, LayoutRect> layoutRects;       // 마지막으로 끝난 프레임
		std::unordered_map<WidgetId, LayoutRect> nextLayoutRects;   // 이번 프레임에 모으는 중

		DrawList drawList;
		DrawData drawData;
	};
}
