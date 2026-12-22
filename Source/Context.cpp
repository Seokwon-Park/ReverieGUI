#include "ReverieGUI/Context.h"

#include <algorithm>
#include <cstddef>
#include <utility>
#include <variant>

#include "FontAtlas.h"
#include "LayoutTree.h"
#include "TextEditor.h"
#include "ReverieGUI/Core.h"

namespace Reverie
{
	Context::Context()
		: atlas(std::make_unique<FontAtlas>())
		, textEditor(std::make_unique<TextEditor>())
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
	void Context::AddMouseButton(MouseButton _button, bool _down, KeyModifiers _modifiers) { inputQueue.push_back(MouseButtonEvent{ _button, _down, _modifiers }); }
	void Context::AddMouseCancel() { inputQueue.push_back(MouseCancelEvent{}); }
	void Context::AddMouseWheel(float _steps) { inputQueue.push_back(MouseWheelEvent{ _steps }); }
	void Context::AddKey(Key _key, KeyModifiers _modifiers) { inputQueue.push_back(KeyEvent{ _key, _modifiers }); }
	void Context::AddWindowFocus(bool _focused) { inputQueue.push_back(WindowFocusEvent{ _focused }); }

	void Context::AddCharacter(char32_t _codepoint)
	{
		// Ctrl+A나 Backspace도 글자로 보내는 운영체제가 있다. 그런 것은 AddKey로 처리한다.
		const bool isControl = _codepoint < 0x20 || (_codepoint >= 0x7F && _codepoint < 0xA0);
		const bool isUnicode = _codepoint <= 0x10FFFF && (_codepoint < 0xD800 || _codepoint > 0xDFFF);
		if (!isControl && isUnicode)
			inputQueue.push_back(CharacterEvent{ _codepoint });
	}

	void Context::AddComposition(std::string_view _text, std::size_t _cursor)
	{
		inputQueue.push_back(CompositionEvent{ std::string(_text), std::min(_cursor, _text.size()) });
	}

	void Context::SetClipboardText(std::string_view _text)
	{
		if (clipboard.write)
			clipboard.write(_text);
		else
			localClipboard = _text;
	}

	// 한 프레임에 다 처리하면 뜻이 사라지는 이벤트는 남겨 두고 다음 프레임에 처리한다.
	//   누름 -> 뗌      같은 프레임이면 눌린 적이 없는 것처럼 보인다
	//   이동 -> 누름    위젯은 한 프레임 먼저 hot이 되어야 눌린다
	//   누름 -> 이동    누른 위치가 아니라 옮긴 위치에서 누른 것이 된다
	//   스크롤 -> 누름  마우스 아래의 위젯이 바뀌었으므로 이동과 같다. 창이 열리거나 움직였을 때도 그렇다
	//   누름 <-> 글자   누르면 포커스가 옮겨 가므로 글자가 엉뚱한 위젯에 들어간다
	//   Tab, Enter, Esc 뒤의 글자도 포커스가 옮겨 간 다음에 처리한다
	void Context::ProcessInputQueue()
	{
		input.mousePressed.fill(false);
		input.mouseReleased.fill(false);
		input.mouseDelta = {};
		input.mouseWheel = 0.0f;
		input.keyboard.clear();

		bool moved = false;
		bool buttonChanged = false;
		bool typed = false;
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
				if (input.mousePressed[slot] || input.mouseReleased[slot] || (moved && button->down) || typed)
					break;
				if (button->down && contentMoved && !pressWaited)
				{
					pressWaited = true;    // 매 프레임 움직이는 영역에서도 한 번만 미룬다
					break;
				}
				pressWaited = false;
				input.mouseDown[slot] = button->down;
				(button->down ? input.mousePressed : input.mouseReleased)[slot] = true;
				input.mouseModifiers = button->modifiers;
				if (button->button == MouseButton::Left && button->down)
					UpdateClickCount();
				buttonChanged = true;
			}
			else if (std::holds_alternative<MouseCancelEvent>(event))
			{
				if (buttonChanged)
					break;
				input.mouseDown.fill(false);
				activeId = InvalidWidgetId;   // 뗌으로 알리지 않으므로 클릭이 되지 않는다
			}
			else if (const auto* wheel = std::get_if<MouseWheelEvent>(&event))
			{
				input.mouseWheel += wheel->steps;
			}
			else if (const auto* focus = std::get_if<WindowFocusEvent>(&event))
			{
				input.windowFocused = focus->focused;
			}
			else
			{
				if (buttonChanged)
					break;
				typed = true;
				if (const auto* composition = std::get_if<CompositionEvent>(&event))
				{
					input.composition = composition->text;
					input.compositionCursor = composition->cursor;
				}
				else if (const auto* character = std::get_if<CharacterEvent>(&event))
				{
					input.keyboard.push_back(*character);
				}
				else if (const auto* key = std::get_if<KeyEvent>(&event))
				{
					input.keyboard.push_back(*key);
					if (key->key == Key::Tab || key->key == Key::Enter || key->key == Key::Escape)
					{
						++consumed;
						break;
					}
				}
			}
		}

		inputQueue.erase(inputQueue.begin(), inputQueue.begin() + static_cast<std::ptrdiff_t>(consumed));
		UpdateDrag();
	}

	void Context::UpdateClickCount()
	{
		constexpr double MaxInterval = 0.4;   // 초
		constexpr float  MaxDistance = 4.0f;

		const float x = input.mousePosition.x - lastPressPosition.x;
		const float y = input.mousePosition.y - lastPressPosition.y;
		const bool repeated = input.mouseClickCount > 0 && !dragging && time - lastPressTime <= MaxInterval && x * x + y * y <= MaxDistance * MaxDistance;
		input.mouseClickCount = repeated ? input.mouseClickCount + 1 : 1;
		lastPressTime = time;
		lastPressPosition = input.mousePosition;
		dragging = false;
	}

	void Context::UpdateDrag()
	{
		constexpr float Threshold = 3.0f;

		input.dragDelta = {};
		if (!input.IsDown(MouseButton::Left) && !input.IsReleased(MouseButton::Left))
			return;
		if (dragging)
		{
			input.dragDelta = input.mouseDelta;
			return;
		}

		const Vec2 distance = { input.mousePosition.x - lastPressPosition.x, input.mousePosition.y - lastPressPosition.y };
		dragging = distance.x * distance.x + distance.y * distance.y >= Threshold * Threshold;
		if (dragging)
			input.dragDelta = distance;    // 기다리는 동안 움직인 것도 잃지 않는다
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

		time += deltaTime;
		ProcessInputQueue();
		contentMoved = false;
		focusSeen = false;
		focusOrder.clear();
		nextHotId = InvalidWidgetId;
		activeSeen = false;
		mouseCursor = MouseCursor::Arrow;
		UpdateWindows();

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
		UpdateFocus();
		hotId = nextHotId;
		if (!activeSeen || !input.IsDown(MouseButton::Left))
			activeId = InvalidWidgetId;

		drawData.displaySize = displaySize;
		drawData.totalVertices = 0;
		drawData.totalIndices = 0;
		const auto addList = [this](const DrawList& _list)
		{
			if (_list.IsEmpty())
				return;
			drawData.totalVertices += static_cast<std::uint32_t>(_list.GetVertices().size());
			drawData.totalIndices += static_cast<std::uint32_t>(_list.GetIndices().size());
			drawData.lists.push_back(&_list);
		};
		addList(drawList);
		for (const WidgetId id : windowOrder)
		{
			if (const WindowState& window = windows.at(id); window.lastFrame == frameCount)
				addList(window.drawList);
		}

		if (const auto active = windows.find(activeWindow); active != windows.end() && active->second.lastFrame != frameCount)
			activeWindow = InvalidWidgetId;    // 닫혔다

		// 창이 열리거나 닫히거나 순서가 바뀌었다
		if (FindWindowUnderMouse(frameCount) != hoveredWindow)
			contentMoved = true;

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

		// 클립에 가려진 부분은 눌리지 않는다.
		// 앞의 창에 가려진 위젯도 마찬가지다.
		const bool mouseOver = input.mouseInside && currentWindow == hoveredWindow
			&& _rect.Intersect(currentDrawList->GetClipRect()).Contains(input.mousePosition);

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

	// ---------------------------------------------------------------- 포커스

	void Context::SetFocus(WidgetId _id)
	{
		if (focusId == _id)
			return;
		focusId = _id;
		focusIsNew = true;
		caretRect = {};
		textEditor->End();   // 같은 위젯으로 돌아와도 처음부터 다시 시작한다
	}

	bool Context::FocusBehavior(WidgetId _id)
	{
		RV_ASSERT(inFrame && _id != InvalidWidgetId);
		focusOrder.push_back({ _id, currentWindow });
		if (focusId != _id)
			return false;
		focusSeen = true;
		return true;
	}

	void Context::UpdateFocus()
	{
		if (input.IsPressed(MouseButton::Left) && activeId != focusId)
			SetFocus(InvalidWidgetId);

		const auto current = std::ranges::find(focusOrder, focusId, &FocusEntry::id);
		if (current != focusOrder.end() && !input.keyboard.empty())
		{
			// Tab은 언제나 그 프레임의 마지막 이벤트다
			const auto* key = std::get_if<KeyEvent>(&input.keyboard.back());
			if (key != nullptr && key->key == Key::Tab && !key->modifiers.ctrl && !key->modifiers.alt)
			{
				// 한 바퀴를 돌면 자기 자신이 나오므로 반드시 멈춘다
				const std::size_t count = focusOrder.size();
				const std::size_t step = key->modifiers.shift ? count - 1 : 1;
				const WidgetId window = current->window;
				std::size_t index = static_cast<std::size_t>(current - focusOrder.begin());
				do
					index = (index + step) % count;
				while (focusOrder[index].window != window);
				SetFocus(focusOrder[index].id);
			}
		}

		if (!focusSeen && !focusIsNew)
			SetFocus(InvalidWidgetId);
		revealFocus = focusIsNew && !input.IsPressed(MouseButton::Left);
		focusIsNew = false;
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
		layout->Draw(*currentDrawList);
		for (const LayoutTree::Node& node : layout->GetNodes())
		{
			if (node.scrolls)
			{
				ScrollState& state = scrolls[node.id];
				contentMoved |= state.shown != node.scroll;
				state = { node.scroll, node.scroll };
			}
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

	void Context::SetBoxDrawing(DrawFunction _draw)
	{
		RV_ASSERT(inLayout && "BeginLayout과 EndLayout 사이에서만 상자에 그릴 수 있다");
		if (inLayout)
			layout->SetDrawing(std::move(_draw));
	}

	std::optional<LayoutRect> Context::GetLayoutRect(WidgetId _id) const
	{
		const auto found = layoutRects.find(_id);
		return found != layoutRects.end() ? std::optional(found->second) : std::nullopt;
	}

	float Context::GetScroll(WidgetId _id) const
	{
		const auto found = scrolls.find(_id);
		return found != scrolls.end() ? found->second.offset : 0.0f;
	}

	ButtonState Context::ButtonBehavior(WidgetId _id)
	{
		const auto found = layoutRects.find(_id);
		return ButtonBehavior(_id, found != layoutRects.end() ? found->second.visible : Rect{});
	}

	// ---------------------------------------------------------------- 창

	std::optional<Rect> Context::GetWindowRect(WidgetId _id) const
	{
		const auto found = windows.find(_id);
		return found != windows.end() ? std::optional(found->second.rect) : std::nullopt;
	}

	void Context::SetWindowRect(WidgetId _id, const Rect& _rect)
	{
		WindowState& window = windows[_id];
		window.rect = _rect;
		window.placed = true;
	}

	void Context::RaiseWindow(WidgetId _id)
	{
		const auto found = std::ranges::find(windowOrder, _id);
		if (found == windowOrder.end())
			return;    // 아직 한 번도 열지 않았다. 열면 맨 앞에 나타난다
		std::rotate(found, found + 1, windowOrder.end());
		activeWindow = _id;
	}

	WidgetId Context::FindWindowUnderMouse(std::uint64_t _frame) const
	{
		if (!input.mouseInside)
			return InvalidWidgetId;
		for (auto id = windowOrder.rbegin(); id != windowOrder.rend(); ++id)
		{
			const WindowState& window = windows.at(*id);
			if (window.lastFrame == _frame && window.hitRect.Contains(input.mousePosition))
				return *id;
		}
		return InvalidWidgetId;
	}

	void Context::UpdateWindows()
	{
		// 사용자가 보고 누른 것은 지난 프레임의 화면이다
		hoveredWindow = FindWindowUnderMouse(frameCount - 1);
		if (std::ranges::find(input.mousePressed, true) != input.mousePressed.end())
		{
			activeWindow = InvalidWidgetId;
			RaiseWindow(hoveredWindow);
		}
	}

	Context::WindowState& Context::BeginWindow(WidgetId _id, const Rect& _initialRect)
	{
		RV_ASSERT(inFrame && "BeginFrame과 EndFrame 사이에서만 창을 만들 수 있다");
		RV_ASSERT(!inLayout && "창은 다른 창이나 BeginLayout 밖에서 만든다");

		WindowState& window = windows[_id];
		RV_ASSERT(window.lastFrame != frameCount && "ID가 같은 창이 두 개 있다. 제목에 ##을 붙여 구별한다");
		if (!window.placed)
		{
			window.rect = _initialRect;
			window.placed = true;
		}
		if (window.lastFrame == 0 || window.lastFrame + 1 != frameCount)
		{
			if (window.lastFrame == 0)
				windowOrder.push_back(_id);
			RaiseWindow(_id);
		}
		window.lastFrame = frameCount;
		window.drawList.Reset(atlas->GetWhitePixel(), GetDisplayRect());

		currentWindow = _id;
		currentDrawList = &window.drawList;
		return window;
	}

	void Context::EndWindow()
	{
		RV_ASSERT(currentDrawList->GetClipDepth() == 1 && "PopClipRect를 부르지 않은 PushClipRect가 있다");
		currentWindow = InvalidWidgetId;
		currentDrawList = &drawList;
	}

	// ---------------------------------------------------------------- 그리기

	DrawList& Context::GetDrawList()
	{
		RV_ASSERT(inFrame && "BeginFrame과 EndFrame 사이에서만 그릴 수 있다");
		return *currentDrawList;
	}

	const DrawData& Context::GetDrawData() const
	{
		RV_ASSERT(!inFrame && "EndFrame 뒤에 불러야 한다");
		return drawData;
	}
}
