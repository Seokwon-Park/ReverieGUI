#include "ReverieGUI/Context.h"

#include <algorithm>
#include <cstddef>
#include <variant>

#include "FontAtlas.h"
#include "LayoutTree.h"
#include "ReverieGUI/Core.h"

namespace Reverie
{
	Context::Context()
		: atlas(std::make_unique<FontAtlas>())
		, layout(std::make_unique<LayoutTree>())
	{
	}

	Context::~Context()
	{
		RV_ASSERT(!inFrame && "EndFrame을 부르지 않고 Context를 파괴했다");
	}

	// ---------------------------------------------------------------- 입력

	void Context::AddMousePosition(Vec2 _position)
	{
		// 이어지는 이동은 마지막 위치만 있으면 된다
		if (!inputQueue.empty())
		{
			if (auto* last = std::get_if<MousePositionEvent>(&inputQueue.back()))
			{
				last->position = _position;
				return;
			}
		}
		inputQueue.push_back(MousePositionEvent{ _position });
	}

	void Context::AddMouseLeave() { inputQueue.push_back(MouseLeaveEvent{}); }
	void Context::AddMouseButton(MouseButton _button, bool _down) { inputQueue.push_back(MouseButtonEvent{ _button, _down }); }
	void Context::AddMouseCancel() { inputQueue.push_back(MouseCancelEvent{}); }

	// 한 프레임에 다 처리하면 뜻이 사라지는 이벤트는 남겨 두고 다음 프레임에 처리한다.
	//   누름 -> 뗌      같은 프레임이면 눌린 적이 없는 것처럼 보인다
	//   이동 -> 누름    위젯은 한 프레임 먼저 hot이 되어야 눌린다
	//   누름 -> 이동    누른 위치가 아니라 옮긴 위치에서 누른 것이 된다
	void Context::ProcessInputQueue()
	{
		input.mousePressed.fill(false);
		input.mouseReleased.fill(false);
		input.mouseDelta = {};

		bool moved = false;
		bool buttonChanged = false;
		std::size_t consumed = 0;

		for (; consumed < inputQueue.size(); ++consumed)
		{
			const InputEvent& event = inputQueue[consumed];
			if (const auto* position = std::get_if<MousePositionEvent>(&event))
			{
				if (input.mouseInside && input.mousePosition == position->position)
					continue;
				if (buttonChanged)
					break;
				if (input.mouseInside)
				{
					input.mouseDelta.x += position->position.x - input.mousePosition.x;
					input.mouseDelta.y += position->position.y - input.mousePosition.y;
				}
				input.mousePosition = position->position;
				input.mouseInside = true;
				moved = true;
			}
			else if (std::holds_alternative<MouseLeaveEvent>(event))
			{
				if (buttonChanged)
					break;
				input.mouseInside = false;
			}
			else if (const auto* button = std::get_if<MouseButtonEvent>(&event))
			{
				const std::size_t slot = static_cast<std::size_t>(button->button);
				if (input.mouseDown[slot] == button->down)
					continue;   // 이미 그 상태다
				if (input.mousePressed[slot] || input.mouseReleased[slot] || (moved && button->down))
					break;
				input.mouseDown[slot] = button->down;
				(button->down ? input.mousePressed : input.mouseReleased)[slot] = true;
				buttonChanged = true;
			}
			else   // MouseCancelEvent
			{
				if (buttonChanged)
					break;
				input.mouseDown.fill(false);
				activeId = InvalidWidgetId;   // 뗌으로 알리지 않으므로 클릭이 되지 않는다
			}
		}

		inputQueue.erase(inputQueue.begin(), inputQueue.begin() + static_cast<std::ptrdiff_t>(consumed));
	}

	// ---------------------------------------------------------------- 글꼴

	Font* Context::AddFont(std::span<const std::uint8_t> _file, float _pixelSize)
	{
		Font* font = atlas->AddFont(_file, _pixelSize);
		if (defaultFont == nullptr)
			defaultFont = font;
		return font;
	}

	// ---------------------------------------------------------------- 프레임

	void Context::BeginFrame(float _deltaTime, Vec2 _displaySize)
	{
		RV_ASSERT(!inFrame && "EndFrame 없이 BeginFrame을 두 번 불렀다");

		inFrame = true;
		++frameCount;

		// 시계가 뒤로 가거나 창 크기가 음수로 들어와도 뒤쪽 계산은 0 이상만 다룬다
		deltaTime = std::max(0.0f, _deltaTime);
		displaySize = { std::max(0.0f, _displaySize.x), std::max(0.0f, _displaySize.y) };

		ProcessInputQueue();
		nextHotId = InvalidWidgetId;
		activeSeen = false;

		drawList.Reset(atlas->GetWhitePixel(), GetDisplayRect());
		drawData.lists.clear();   // 지난 프레임의 결과는 여기서 무효가 된다
		drawData.textureRequests.clear();
	}

	void Context::EndFrame()
	{
		RV_ASSERT(inFrame && "BeginFrame 없이 EndFrame을 불렀다");
		RV_ASSERT(!inLayout && "EndLayout을 부르지 않은 BeginLayout이 있다");
		RV_ASSERT(drawList.GetClipDepth() == 1 && "PopClipRect를 부르지 않은 PushClipRect가 있다");
		RV_ASSERT(idStack.size() == 1 && "PopId를 부르지 않은 PushId가 있다");

		inFrame = false;
		inLayout = false;
		idStack.resize(1);
		layoutRects.swap(nextLayoutRects);
		nextLayoutRects.clear();

		// 뗀 프레임까지는 active를 유지해야 위젯이 클릭을 알 수 있으므로 여기서 푼다.
		// 누르고 있는 위젯이 화면에서 사라졌을 때도 푼다.
		hotId = nextHotId;
		if (!activeSeen || !input.IsDown(MouseButton::Left))
			activeId = InvalidWidgetId;

		drawData.displaySize = displaySize;
		drawData.totalVertices = static_cast<std::uint32_t>(drawList.GetVertices().size());
		drawData.totalIndices = static_cast<std::uint32_t>(drawList.GetIndices().size());
		if (!drawList.IsEmpty())
			drawData.lists.push_back(&drawList);

		// 이번 프레임에 처음 쓴 글자가 여기서 함께 나간다
		atlas->CollectRequests(drawData.textureRequests);
	}

	// ---------------------------------------------------------------- 위젯

	void Context::PopId()
	{
		RV_ASSERT(idStack.size() > 1 && "PushId보다 PopId를 많이 불렀다");
		if (idStack.size() > 1)
			idStack.pop_back();
	}

	ButtonState Context::ButtonBehavior(WidgetId _id, const Rect& _rect)
	{
		RV_ASSERT(inFrame && "BeginFrame과 EndFrame 사이에서만 위젯을 부를 수 있다");
		RV_ASSERT(_id != InvalidWidgetId);

		const bool pressed = input.IsPressed(MouseButton::Left);
		const bool down = input.IsDown(MouseButton::Left);

		// 클립에 가려진 부분은 눌리지 않는다
		const bool mouseOver = input.mouseInside && _rect.Intersect(drawList.GetClipRect()).Contains(input.mousePosition);

		// 다른 곳에서 누른 채 끌고 들어온 마우스에는 반응하지 않는다
		const bool available = activeId == _id || (activeId == InvalidWidgetId && (!down || pressed));

		if (mouseOver && available)
			nextHotId = _id;

		// 이번 프레임에 위에 다른 위젯이 겹쳐 있는지는 아직 모른다. 그래서 지난 프레임의 결과로 판정한다.
		const bool hovered = mouseOver && available && hotId == _id;
		if (hovered && pressed)
		{
			activeId = _id;
			activeValue = 0.0;
		}

		ButtonState state;
		state.hovered = hovered;
		if (activeId == _id)
		{
			activeSeen = true;
			state.held = down;
			state.clicked = mouseOver && input.IsReleased(MouseButton::Left);
		}
		return state;
	}

	// ---------------------------------------------------------------- 레이아웃

	void Context::BeginLayout(std::string_view _name, const Rect& _rect, const BoxDesc& _root)
	{
		RV_ASSERT(inFrame && "BeginFrame과 EndFrame 사이에서만 레이아웃을 쓸 수 있다");
		RV_ASSERT(!inLayout && "BeginLayout은 겹쳐 부를 수 없다");

		inLayout = true;
		PushId(_name);
		layout->Begin(idStack.back(), _rect, _root);
	}

	void Context::EndLayout()
	{
		RV_ASSERT(inLayout && "BeginLayout 없이 EndLayout을 불렀다");
		if (!inLayout)
			return;
		RV_ASSERT(layout->GetDepth() == 1 && "CloseBox를 부르지 않은 OpenBox가 있다");

		layout->Compute();
		layout->Draw(drawList);
		for (const LayoutTree::Node& node : layout->GetNodes())
		{
			if (node.id == InvalidWidgetId)
				continue;
			[[maybe_unused]] const bool added = nextLayoutRects.emplace(node.id, node.result).second;
			RV_ASSERT(added && "ID가 같은 위젯이 두 개 있다. 라벨에 ##을 붙이거나 PushId로 구별한다");
		}
		PopId();
		inLayout = false;
	}

	void Context::OpenBox(const BoxDesc& _desc, WidgetId _id)
	{
		RV_ASSERT(inLayout && "BeginLayout과 EndLayout 사이에서만 상자를 만들 수 있다");
		if (inLayout)
			layout->Open(_id, _desc);
	}

	void Context::CloseBox()
	{
		RV_ASSERT(inLayout);
		if (inLayout)
			layout->Close();
	}

	void Context::AddTextBox(std::string_view _text, Color _color, bool _wrap)
	{
		RV_ASSERT(inLayout && "BeginLayout과 EndLayout 사이에서만 글자를 넣을 수 있다");
		if (inLayout && defaultFont != nullptr)
			layout->AddText(*defaultFont, _text, _color, _wrap);
	}

	std::optional<LayoutRect> Context::GetLayoutRect(WidgetId _id) const
	{
		const auto found = layoutRects.find(_id);
		return found != layoutRects.end() ? std::optional(found->second) : std::nullopt;
	}

	ButtonState Context::ButtonBehavior(WidgetId _id)
	{
		const auto found = layoutRects.find(_id);
		return ButtonBehavior(_id, found != layoutRects.end() ? found->second.visible : Rect{});
	}

	// ---------------------------------------------------------------- 그리기

	DrawList& Context::GetDrawList()
	{
		RV_ASSERT(inFrame && "BeginFrame과 EndFrame 사이에서만 그릴 수 있다");
		return drawList;
	}

	const DrawData& Context::GetDrawData() const
	{
		RV_ASSERT(!inFrame && "EndFrame 뒤에 불러야 한다");
		return drawData;
	}
}
