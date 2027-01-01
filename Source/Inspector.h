#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "ReverieGUI/DrawList.h"
#include "ReverieGUI/Layout.h"
#include "ReverieGUI/WidgetId.h"

namespace Reverie
{
	class LayoutTree;

	// 그려진 상자 하나의 기록
	struct InspectedBox
	{
		WidgetId    key = InvalidWidgetId;    // 프레임이 바뀌어도 알아보기 위한 번호. ID가 있으면 ID이고, 없으면 부모의 key와 몇 번째 자식인지로 만든다
		WidgetId    id = InvalidWidgetId;
		int         parent = -1;              // 같은 레이아웃 안의 번호. 부모가 언제나 앞에 있다
		int         childCount = 0;
		BoxDesc     desc;                     // 배율이 100%일 때의 픽셀
		LayoutRect  place;
		bool        isText = false;
		bool        isWidget = false;         // 마우스에 반응한다
		bool        isDisabled = false;
		std::string text;
	};

	struct InspectedLayout
	{
		WidgetId                  window = InvalidWidgetId;    // 창이나 팝업. 없으면 바탕이다
		std::vector<InspectedBox> boxes;
	};

	struct InspectedPlace
	{
		const InspectedLayout* layout = nullptr;
		const InspectedBox*    box = nullptr;
	};

	// 디버그 창이 떠 있는 동안 Context가 한 일을 적어 둔다. 화면은 모른다.
	class Inspector
	{
	public:
		// 적기
		void AddLabel(std::string_view _label, WidgetId _id, WidgetId _parent);
		void AddWidget(WidgetId _id, bool _disabled) { widgets[_id] = _disabled; }
		void AddLayout(WidgetId _window, const LayoutTree& _tree, float _scale);
		void EndFrame();    // 적던 것이 지난 프레임의 것이 된다

		// 읽기
		[[nodiscard]] const std::vector<InspectedLayout>& GetLayouts() const { return layouts; }    // 지난 프레임
		[[nodiscard]] InspectedPlace Find(WidgetId _key) const { return Find(layouts, _key); }
		[[nodiscard]] InspectedPlace FindInCurrent(WidgetId _key) const { return Find(nextLayouts, _key); }    // 이번 프레임
		[[nodiscard]] InspectedPlace FindAt(WidgetId _window, Vec2 _position) const;    // 그 자리의 맨 안쪽 상자. 위젯 안이면 그 위젯

		[[nodiscard]] std::string_view GetLabel(WidgetId _id) const;    // 코드에 적은 그대로. 모르면 비어 있다
		[[nodiscard]] std::string      GetPath(WidgetId _id) const;     // 바깥의 ID 범위부터 "창 / 구역 / 위젯"
		[[nodiscard]] std::string      GetName(const InspectedBox& _box) const;    // 목록에 보일 이름. "##"이 없다

	public:
		std::uint64_t calledFrame = 0;               // 마지막으로 디버그 창을 부른 프레임
		WidgetId      window = InvalidWidgetId;      // 디버그 창. 자기 자신은 적지 않는다
		bool          picking = false;               // 화면에서 고르는 중이다
		bool          revealing = false;             // 화면에서 막 골랐다. 트리에서 그 줄이 보이게 한다
		WidgetId      selected = InvalidWidgetId;    // 고른 상자의 key
		WidgetId      marked = InvalidWidgetId;      // 화면에 테두리를 그릴 상자의 key
		DrawList      markList;                      // 모든 창보다 위에 그린다

		float         frameTime = 0.0f;              // 초. 읽을 수 있게 천천히 변한다
		std::uint32_t drawCalls = 0;
		std::uint32_t vertices = 0;

	private:
		struct Label
		{
			std::string text;
			WidgetId    parent = InvalidWidgetId;
		};

		void GuessLabel(WidgetId _id);
		[[nodiscard]] static InspectedPlace Find(const std::vector<InspectedLayout>& _layouts, WidgetId _key);

		std::vector<InspectedLayout>        layouts;
		std::vector<InspectedLayout>        nextLayouts;
		std::unordered_map<WidgetId, bool>  widgets;    // 이번 프레임에 불린 위젯과, 누를 수 없게 했는지
		std::unordered_map<WidgetId, Label> labels;
	};
}
