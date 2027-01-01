#include "ReverieGUI/Context.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>
#include <variant>

#include "DockTree.h"
#include "FontAtlas.h"
#include "Inspector.h"
#include "LayoutTree.h"
#include "Navigation.h"
#include "TextEditor.h"
#include "ReverieGUI/Core.h"

namespace Reverie
{
	Context::Context()
		: atlas(std::make_unique<FontAtlas>())
		, textEditor(std::make_unique<TextEditor>())
		, layout(std::make_unique<LayoutTree>())
		, dock(std::make_unique<DockTree>())
	{
	}

	Context::~Context()
	{
		RV_ASSERT(!inFrame && "EndFrame을 부르지 않고 Context를 파괴했다");
	}

	// ---------------------------------------------------------------- 배율

	void Context::SetScale(float _scale)
	{
		RV_ASSERT(!inFrame && "프레임 밖에서 부른다");
		RV_ASSERT(std::isfinite(_scale) && _scale > 0.0f);
		if (_scale == pixels.scale || !std::isfinite(_scale) || _scale <= 0.0f)
			return;

		// 화면에서 제자리에 있어야 하는 것만 바꾼다. 앱의 창 안에 있는 창은 UI와 함께 커진다
		const float ratio = pixels.scale / _scale;
		for (Vec2* position : { &input.mousePosition, &lastPressPosition, &rightPressPosition })
			*position = { position->x * ratio, position->y * ratio };
		for (Rect& screen : screens)
			screen = { screen.x * ratio, screen.y * ratio, screen.w * ratio, screen.h * ratio };
		for (auto& [id, window] : windows)
		{
			if (!window.detached)
				continue;
			for (Rect* rect : { &window.rect, &window.shown, &window.hitRect })
			{
				rect->x *= ratio;
				rect->y *= ratio;
			}
		}

		pixels.scale = _scale;
		atlas->SetPixelGrid(pixels);
		CloseAllPopups();
		contentMoved = true;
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
	void Context::AddKey(Key _key, KeyModifiers _modifiers, bool _repeated) { inputQueue.push_back(KeyEvent{ _key, _modifiers, _repeated }); }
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
	//   이동 -> 누름    위젯은 한 프레임 먼저 hovered가 되어야 눌린다
	//   누름 -> 이동    누른 위치가 아니라 옮긴 위치에서 누른 것이 된다
	//   스크롤 -> 누름  마우스 아래의 위젯이 바뀌었으므로 이동과 같다. 창이 열리거나 움직였을 때도 그렇다
	//   누름 <-> 글자   누르면 포커스가 옮겨 가므로 글자가 엉뚱한 위젯에 들어간다
	//   포커스를 옮기는 키 뒤의 키와 글자도 포커스가 옮겨 간 다음에 처리한다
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
			if (const auto* moveEvent = std::get_if<MousePositionEvent>(&event))
			{
				const Vec2 position = { moveEvent->position.x / pixels.scale, moveEvent->position.y / pixels.scale };
				if (input.mouseInside && input.mousePosition == position)
					continue;
				if (buttonChanged)
					break;
				if (input.mouseInside)
				{
					input.mouseDelta.x += position.x - input.mousePosition.x;
					input.mouseDelta.y += position.y - input.mousePosition.y;
				}
				input.mousePosition = position;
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
				if (button->down && mouseIgnored)
				{
					mouseIgnored = false;
					contentMoved = true;    // 마우스 아래의 위젯을 다시 찾은 다음에 누른다
				}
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
				if (!focus->focused)
					CloseAllPopups();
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
					const bool isTyping = editing && key->key != Key::Tab && key->key != Key::Enter && key->key != Key::Escape && key->key != Key::F10;
					if (!isTyping && IsNavigationKey(key->key))
					{
						// 버튼을 누른 Space가 그 버튼이 시작한 편집에 글자로 들어가지 않게 한다
						const auto* next = !editing && key->key == Key::Space && consumed + 1 < inputQueue.size() ? std::get_if<CharacterEvent>(&inputQueue[consumed + 1]) : nullptr;
						consumed += next != nullptr && next->codepoint == U' ' ? 2 : 1;
						break;
					}
				}
			}
		}

		inputQueue.erase(inputQueue.begin(), inputQueue.begin() + static_cast<std::ptrdiff_t>(consumed));
		if (moved || input.mouseWheel != 0.0f)
			mouseIgnored = false;
		if (moved && !popups.empty() && !popups.back().modal)
			focusVisible = false;    // 메뉴에서는 키보드와 마우스 중 마지막에 쓴 것 하나만 줄을 가리킨다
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

	Font* Context::AddFont(std::span<const std::uint8_t> _file, float _size)
	{
		Font* font = atlas->AddFont(_file, _size);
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
		displayPixels = { std::max(0.0f, _displaySize.x), std::max(0.0f, _displaySize.y) };
		displaySize = { displayPixels.x / pixels.scale, displayPixels.y / pixels.scale };

		time += deltaTime;
		ProcessInputQueue();
		contentMoved = false;
		if (IsDragging() && !input.keyboard.empty())
		{
			// 끄는 동안의 Esc는 끌기만 취소한다
			const auto* key = std::get_if<KeyEvent>(&input.keyboard.back());
			if (key != nullptr && key->key == Key::Escape)
			{
				activeId = InvalidWidgetId;
				input.keyboard.pop_back();
			}
		}
		popupBacked = false;
		keyTaken = false;
		wasEditing = editing;
		UpdateWindowMove();
		UpdateMouseTarget();    // 지난 프레임의 focusOrder를 본다
		UpdateDropTarget();
		dragScrolled = false;
		focusSeen = false;
		focusOrder.clear();
		focusRow = std::exchange(nextFocusRow, {});
		nextHoveredId = InvalidWidgetId;
		activeSeen = false;
		mouseCursor = MouseCursor::Arrow;
		lastWidgetId = InvalidWidgetId;
		tooltipShown = false;
		windowArea = GetDisplayRect();
		if (nextDockLayout != nullptr)
		{
			dock->Set(*nextDockLayout);
			nextDockLayout.reset();
			moveStartDock.reset();    // 앱이 정한 배치를 Esc가 되돌리지 않는다
		}

		drawList.Reset(atlas->GetWhitePixel(), GetDisplayRect(), pixels);
		drawData.lists.clear();   // 지난 프레임의 결과는 여기서 무효가 된다
		drawData.textureRequests.clear();
		detachedWindows.clear();
	}

	void Context::EndFrame()
	{
		RV_ASSERT(inFrame && "BeginFrame 없이 EndFrame을 불렀다");
		RV_ASSERT(!inLayout && "EndLayout을 부르지 않은 BeginLayout이 있다");
		RV_ASSERT(outerLayers.empty() && "창이나 팝업이 끝나기 전에 EndFrame을 불렀다");
		RV_ASSERT(drawList.GetClipDepth() == 1 && "PopClipRect를 부르지 않은 PushClipRect가 있다");
		RV_ASSERT(idStack.size() == 1 && "PopId를 부르지 않은 PushId가 있다");
		RV_ASSERT(!disabled && "DisabledScope가 끝나기 전에 EndFrame을 불렀다");

		const bool dragged = IsDragging() && !input.IsReleased(MouseButton::Left);
		const bool labeled = dragged && !drag.label.empty();
		if (labeled)
			DrawDragLabel();
		const bool guided = DrawDockGuides();

		inFrame = false;
		inLayout = false;
		idStack.resize(1);
		layoutRects.swap(nextLayoutRects);
		nextLayoutRects.clear();
		if (dragged && dropAccepted)
			DrawDropMark();

		// 뗀 프레임까지는 active를 유지해야 위젯이 클릭을 알 수 있으므로 여기서 푼다.
		// 누르고 있는 위젯이 화면에서 사라졌을 때도 푼다.
		UpdateFocus();
		DrawFocusMark();
		if (inspector != nullptr)
			DrawInspectedMark();
		const bool stays = nextHoveredId == hoveredId && std::ranges::find(input.mouseDown, true) == input.mouseDown.end();
		hoveredTime = stays ? hoveredTime + deltaTime : 0.0f;
		hoveredId = nextHoveredId;
		if (!activeSeen || !input.IsDown(MouseButton::Left))
			activeId = InvalidWidgetId;
		if (activeId == InvalidWidgetId)
			drag = {};

		drawData.displaySize = displayPixels;
		drawData.totalVertices = 0;
		drawData.totalIndices = 0;
		const auto addList = [](DrawData& _data, const DrawList& _list)
		{
			if (_list.IsEmpty())
				return;
			_data.totalVertices += static_cast<std::uint32_t>(_list.GetVertices().size());
			_data.totalIndices += static_cast<std::uint32_t>(_list.GetIndices().size());
			_data.lists.push_back(&_list);
		};
		const auto addLayer = [&](WidgetId _id, WindowState& _window)
		{
			if (!_window.detached)
			{
				addList(drawData, _window.drawList);
				return;
			}
			const Rect shown = pixels.ToPixels(_window.shown);
			const float x = std::floor(shown.x);
			const float y = std::floor(shown.y);
			const Rect area = { x, y, std::ceil(shown.Right()) - x, std::ceil(shown.Bottom()) - y };
			_window.drawList.MoveOrigin(area);
			DetachedWindow& detached = detachedWindows.emplace_back(DetachedWindow{ .id = _id, .rect = area, .takesMouse = _id != TooltipId && _id != DragLabelId, .background = theme.border });
			detached.drawData.displaySize = { area.w, area.h };
			addList(detached.drawData, _window.drawList);
		};
		CloseMissingPopups();
		const std::size_t modals = CountModals();
		const WidgetId topModal = modals > 0 && windows.contains(popups[modals - 1].id) && windows.at(popups[modals - 1].id).lastFrame == frameCount ? popups[modals - 1].id : InvalidWidgetId;
		const auto addBehindModal = [&](WidgetId _id, WindowState& _window)
		{
			if (topModal != InvalidWidgetId && _window.detached)
				_window.drawList.AddRectFilled(_window.shown, theme.modalDim);    // 앱의 창에 덮는 것은 이 OS 창에 닿지 않는다
			addLayer(_id, _window);
		};

		addList(drawData, drawList);
		ApplySavedOrder();
		for (const WidgetId id : windowOrder)
		{
			if (WindowState& window = windows.at(id); window.lastFrame == frameCount && !window.hidden)
				addBehindModal(id, window);
		}
		bool behind = topModal != InvalidWidgetId;
		for (const PopupState& popup : popups)
		{
			if (popup.id == topModal)
			{
				modalDimList.Reset(atlas->GetWhitePixel(), GetDisplayRect(), pixels);
				modalDimList.AddRectFilled(GetDisplayRect(), theme.modalDim);
				addList(drawData, modalDimList);
				behind = false;
			}
			if (const auto found = windows.find(popup.id); found != windows.end() && found->second.lastFrame == frameCount)
				behind ? addBehindModal(popup.id, found->second) : addLayer(popup.id, found->second);
		}
		if (tooltipShown)
			addLayer(TooltipId, windows.at(TooltipId));
		if (labeled)
			addLayer(DragLabelId, windows.at(DragLabelId));
		if (guided)
			addList(drawData, dockGuideList);

		if (inspector != nullptr)
		{
			addList(drawData, inspector->markList);
			inspector->drawCalls = 0;
			inspector->vertices = 0;
			const auto count = [this](const DrawData& _data)
			{
				inspector->vertices += _data.totalVertices;
				for (const DrawList* list : _data.lists)
					inspector->drawCalls += static_cast<std::uint32_t>(list->GetCommands().size());
			};
			count(drawData);
			for (const DetachedWindow& detached : detachedWindows)
				count(detached.drawData);
			inspector->frameTime = inspector->frameTime > 0.0f ? inspector->frameTime + (deltaTime - inspector->frameTime) * 0.05f : deltaTime;
			inspector->EndFrame();
		}

		if (const auto active = windows.find(activeWindow); active != windows.end() && active->second.lastFrame != frameCount)
			activeWindow = InvalidWidgetId;    // 닫혔다

		// 창이나 팝업이 열리거나 닫히거나 순서가 바뀌었다
		if (FindMouseTarget(frameCount) != mouseTarget)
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

	void Context::SetDisabled(bool _disabled)
	{
		disabled = _disabled;
		currentDrawList->SetOpacity(GetOpacity());    // 레이아웃 밖에 바로 그리는 것도 흐려진다
	}

	ButtonState Context::ButtonBehavior(WidgetId _id, const Rect& _rect)
	{
		return UpdateButton(_id, _rect, disabled);
	}

	ButtonState Context::UpdateButton(WidgetId _id, const Rect& _rect, bool _disabled)
	{
		RV_ASSERT(inFrame && "BeginFrame과 EndFrame 사이에서만 위젯을 부를 수 있다");
		RV_ASSERT(_id != InvalidWidgetId);
		lastWidgetId = _id;
		if (inspector != nullptr)
			inspector->AddWidget(_id, _disabled);

		const bool pressed = input.IsPressed(MouseButton::Left);
		const bool down = input.IsDown(MouseButton::Left);

		// 클립에 가려진 부분은 눌리지 않는다.
		// 앞의 창에 가려진 위젯도 마찬가지다.
		const bool mouseOver = IsMouseOnCurrentWindow()
			&& _rect.Intersect(currentDrawList->GetClipRect()).Contains(input.mousePosition);

		// 다른 곳에서 누른 채 끌고 들어온 마우스에는 반응하지 않는다
		const bool available = activeId == _id || (activeId == InvalidWidgetId && (!down || pressed));

		// 누를 수 없는 위젯도 마우스는 가린다. 그래야 뒤에 있는 것이 대신 눌리지 않고, 왜 누를 수 없는지 툴팁으로 알려 줄 수 있다.
		if (mouseOver && available)
			nextHoveredId = _id;
		if (_disabled)
		{
			if (activeId == _id)
				activeId = InvalidWidgetId;    // 누르고 있는 동안 누를 수 없게 됐다
			return {};
		}

		// 이번 프레임에 위에 다른 위젯이 겹쳐 있는지는 아직 모른다. 그래서 지난 프레임의 결과로 판정한다.
		const bool hovered = mouseOver && available && hoveredId == _id;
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
			activeRow = currentRow;
			state.held = down;
			state.clicked = mouseOver && input.IsReleased(MouseButton::Left) && !IsDragging();    // 끌고 와서 놓은 것은 클릭이 아니다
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
		layout->Begin(idStack.back(), _rect, _root, pixels);
	}

	void Context::EndLayout()
	{
		RV_ASSERT(inLayout && "BeginLayout 없이 EndLayout을 불렀다");
		if (!inLayout)
			return;
		RV_ASSERT(layout->GetDepth() == 1 && "CloseBox를 부르지 않은 OpenBox가 있다");

		const bool hidden = currentWindow != InvalidWidgetId && windows.at(currentWindow).hidden;
		layout->Compute();
		if (currentWindow != InvalidWidgetId && !windows.at(currentWindow).placed)
		{
			// 팝업과 툴팁의 자리는 내용의 크기를 알게 된 지금 정해졌다
			const Rect& rect = layout->GetNodes().front().result.rect;
			WindowState& window = windows.at(currentWindow);
			window.detached = NeedsDetaching(currentWindow, rect);
			window.drawList.SetFullClip(window.detached ? rect : GetDisplayRect());
		}
		layout->Draw(*currentDrawList);
		for (const LayoutTree::Node& node : layout->GetNodes())
		{
			if (node.scrolls)
			{
				ScrollState& state = scrolls[node.id];
				contentMoved |= state.shown != node.scroll && !hidden;
				// 가려진 창은 앱이 내용을 건너뛰어 비어 있을 수 있다. 그 때문에 줄어들지는 않게 한다.
				state = { hidden ? std::max(state.offset, node.scroll) : node.scroll, node.scroll };
			}
			if (node.id == InvalidWidgetId)
				continue;
			[[maybe_unused]] const bool added = nextLayoutRects.emplace(node.id, node.result).second;
			RV_ASSERT(added && "ID가 같은 위젯이 두 개 있다. 라벨에 ##을 붙이거나 PushId로 구별한다");
		}
		// 디버그 창 자신과, 저절로 떴다가 사라지는 것은 적지 않는다
		if (inspector != nullptr && !hidden && (currentWindow == InvalidWidgetId || (currentWindow != inspector->window && currentWindow != TooltipId && currentWindow != DragLabelId)))
			inspector->AddLayout(currentWindow, *layout, pixels.scale);
		PopId();
		inLayout = false;
	}

	void Context::OpenBox(const BoxDesc& _desc, WidgetId _id)
	{
		RV_ASSERT(inLayout && "BeginLayout과 EndLayout 사이에서만 상자를 만들 수 있다");
		if (inLayout)
			layout->Open(_id, _desc, GetOpacity());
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
			layout->AddText(*defaultFont, _text, _color, _wrap, GetOpacity());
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

	bool Context::IsExpanded(WidgetId _id, bool _default) const
	{
		const auto found = expanded.find(_id);
		return found != expanded.end() ? found->second : _default;
	}

	ButtonState Context::ButtonBehavior(WidgetId _id)
	{
		const auto found = layoutRects.find(_id);
		return ButtonBehavior(_id, found != layoutRects.end() ? found->second.visible : Rect{});
	}

	ButtonState Context::ControlBehavior(WidgetId _id, const ControlDesc& _desc)
	{
		const auto found = layoutRects.find(_id);
		const ButtonState state = ControlBehavior(_id, found != layoutRects.end() ? found->second.visible : Rect{}, _desc);
		if (!focusOrder.empty() && focusOrder.back().id == _id)
			focusOrder.back().rect.reset();    // 레이아웃이 이번 프레임의 위치를 정한다
		return state;
	}

	// ---------------------------------------------------------------- 창

	std::optional<Rect> Context::GetWindowRect(WidgetId _id) const
	{
		const auto found = windows.find(_id);
		return found != windows.end() && found->second.placed ? std::optional(found->second.rect) : std::nullopt;
	}

	void Context::SetWindowRect(WidgetId _id, const Rect& _rect)
	{
		WindowState& window = windows[_id];
		window.rect = _rect;
		window.placed = true;
	}

	void Context::RaiseWindow(WidgetId _id)
	{
		if (std::ranges::find(windowOrder, _id) == windowOrder.end())
			return;    // 아직 한 번도 열지 않았다. 열면 맨 앞에 나타난다
		OrderWindow(_id);
		dock->Select(_id);
		activeWindow = _id;
	}

	void Context::OrderWindow(WidgetId _id)
	{
		// 붙은 창끼리는 겹치지 않으므로 순서가 상관없다
		const auto found = std::ranges::find(windowOrder, _id);
		if (windows.at(_id).docked)
			std::rotate(windowOrder.begin(), found, found + 1);
		else
			std::rotate(found, found + 1, windowOrder.end());
	}

	Context::MouseTarget Context::FindMouseTarget(std::uint64_t _frame) const
	{
		if (!input.mouseInside)
			return {};
		if (mouseIgnored || IsPicking())
			return { .blocked = true };
		for (auto popup = popups.rbegin(); popup != popups.rend(); ++popup)
		{
			const auto window = windows.find(popup->id);
			if (window != windows.end() && window->second.lastFrame == _frame && window->second.hitRect.Contains(input.mousePosition))
				return { .window = popup->id };
			if (popup->modal)
				break;    // 뒤의 모달 창은 가려지지 않은 부분도 반응하지 않는다
		}
		if (!popups.empty())
			return { .blocked = true };
		const WidgetId window = FindWindowAt(input.mousePosition, _frame);
		if (window != InvalidWidgetId && windows.at(window).docked && IsOnDockSplitter(input.mousePosition))
			return {};    // 붙은 창의 가장자리에서는 창보다 경계가 먼저다
		return { .window = window };
	}

	WidgetId Context::FindWindowAt(Vec2 _position, std::uint64_t _frame) const
	{
		// OS 창은 언제나 앱의 창보다 앞에 있다
		WidgetId result = InvalidWidgetId;
		for (auto id = windowOrder.rbegin(); id != windowOrder.rend(); ++id)
		{
			const WindowState& window = windows.at(*id);
			if (window.lastFrame != _frame || !window.hitRect.Contains(_position))
				continue;
			if (window.detached)
				return *id;
			if (result == InvalidWidgetId)
				result = *id;
		}
		return result;
	}

	bool Context::IsOnUI(Vec2 _position) const
	{
		if (!popups.empty() || IsPicking() || FindWindowAt(_position, inFrame ? frameCount - 1 : frameCount) != InvalidWidgetId)
			return true;
		return hoveredId != InvalidWidgetId && _position == input.mousePosition;    // 창 밖에 바로 놓은 위젯
	}

	void Context::UpdateMouseTarget()
	{
		if (UpdatePicking())
		{
			mouseTarget = { .blocked = true };    // 골라도 떠 있는 팝업은 닫히지 않고, 눌린 위젯도 없다
			return;
		}

		// Esc는 맨 위의 팝업을 닫는 데 쓰고 뒤의 위젯에는 전하지 않는다. 팝업 안에서 편집하는 중이면 편집부터 끝낸다.
		// 모달 창은 ModalButton이 받는다.
		if (!popups.empty() && !popups.back().modal && !input.keyboard.empty())
		{
			const auto* key = std::get_if<KeyEvent>(&input.keyboard.back());
			const FocusEntry* focus = FindFocusEntry(focusId);
			if (key != nullptr && key->key == Key::Escape && !(editing && focus != nullptr && focus->window == popups.back().id))
			{
				// 하위 메뉴를 연 줄에 마우스가 그대로 있어도 다시 열리지 않게 한다. 다른 곳에 갔다 오면 풀린다.
				if (popups.back().submenu)
					hoveredTime = -std::numeric_limits<float>::infinity();
				popups.pop_back();
				popupBacked = true;
				input.keyboard.pop_back();
			}
		}

		// 사용자가 보고 누른 것은 지난 프레임의 화면이다
		mouseTarget = FindMouseTarget(frameCount - 1);
		if (std::ranges::find(input.mousePressed, true) == input.mousePressed.end())
			return;

		// 누른 팝업의 자식을 닫는다. 팝업 밖을 눌렀으면 모두 닫는다.
		// 하위 메뉴는 그대로 둔다. 닫으면 부모의 다른 줄을 고르는 데 두 번 눌러야 한다.
		const auto pressed = std::ranges::find(popups, mouseTarget.window, &PopupState::id);
		const bool onPopup = pressed != popups.end();
		const auto firstClosed = onPopup ? std::find_if_not(pressed + 1, popups.end(), [](const PopupState& _popup) { return _popup.submenu; }) : popups.begin() + static_cast<std::ptrdiff_t>(CountModals());
		if (firstClosed != popups.end())
		{
			popups.erase(firstClosed, popups.end());
			if (input.IsPressed(MouseButton::Left))
				mouseTarget = { .blocked = true };                // 닫기만 한다. 연 버튼을 다시 눌러도 또 열리지 않는다
			else
				mouseTarget = FindMouseTarget(frameCount - 1);    // 다른 곳을 우클릭하면 바로 그곳의 메뉴를 열 수 있다
		}

		if (!onPopup && !mouseTarget.blocked)
		{
			activeWindow = InvalidWidgetId;
			RaiseWindow(mouseTarget.window);
		}
		if (input.IsPressed(MouseButton::Right))
		{
			rightPressPosition = input.mousePosition;
			rightPressTarget = mouseTarget;
		}
	}

	// 층의 레이아웃은 부른 쪽이 시작한다
	Context::WindowState& Context::BeginLayer(WidgetId _id)
	{
		RV_ASSERT(inFrame && "BeginFrame과 EndFrame 사이에서만 창과 팝업을 만들 수 있다");
		WindowState& window = windows[_id];
		RV_ASSERT(window.lastFrame != frameCount && "ID가 같은 창이나 팝업이 두 개 있다. 이름에 ##을 붙여 구별한다");
		if (window.lastFrame + 1 != frameCount)
			window.detached = false;    // 새로 열렸다. 자리가 정해지면 다시 따진다
		window.lastFrame = frameCount;
		window.drawList.Reset(atlas->GetWhitePixel(), window.detached ? window.shown : GetDisplayRect(), pixels);    // 위젯은 지난 프레임의 자리로 판정한다

		outerLayers.push_back({ std::move(layout), inLayout, currentWindow, currentDrawList, treeDepth, disabled });
		if (spareLayouts.empty())
			spareLayouts.push_back(std::make_unique<LayoutTree>());
		layout = std::move(spareLayouts.back());
		spareLayouts.pop_back();
		inLayout = false;
		treeDepth = 0;
		currentWindow = _id;
		currentDrawList = &window.drawList;
		SetDisabled(false);
		return window;
	}

	void Context::EndLayer()
	{
		RV_ASSERT(currentDrawList->GetClipDepth() == 1 && "PopClipRect를 부르지 않은 PushClipRect가 있다");
		SavedLayer& outer = outerLayers.back();
		spareLayouts.push_back(std::move(layout));
		layout = std::move(outer.layout);
		inLayout = outer.inLayout;
		currentWindow = outer.window;
		currentDrawList = outer.drawList;
		treeDepth = outer.treeDepth;
		SetDisabled(outer.disabled);
		outerLayers.pop_back();
	}

	Context::WindowState& Context::BeginWindow(WidgetId _id, const Rect& _initialRect)
	{
		RV_ASSERT(!inLayout && "창은 다른 창이나 BeginLayout 밖에서 만든다");

		WindowState& window = windows[_id];
		if (!window.placed)
		{
			window.rect = _initialRect;
			window.placed = true;
		}
		if (window.lastFrame == 0)
		{
			windowOrder.push_back(_id);
			window.serial = windowSerial++;
		}
		if (const bool docked = IsWindowDocked(_id); window.docked != docked)
		{
			window.docked = docked;
			OrderWindow(_id);
		}
		if (window.lastFrame + 1 < frameCount || window.lastFrame == 0)
		{
			// 이미 보이던 칸에 새로 열린 것이면 앞에 나온다. 칸이 통째로 새로 나타날 때는 배치가 고른 탭을 따른다.
			OrderWindow(_id);
			if (window.docked && !dock->GetTabs(_id).empty())
				dock->Select(_id);
			if (!window.docked || dock->IsSelected(_id))
				activeWindow = _id;
		}
		return BeginLayer(_id);
	}

	void Context::BeginFloating(WidgetId _id, const BoxDesc& _root, std::function<Vec2(Vec2)> _place)
	{
		BeginLayer(_id);
		inLayout = true;
		idStack.push_back(_id);
		layout->BeginFloating(_id, _root, std::move(_place), pixels);
	}

	void Context::EndFloating()
	{
		EndLayout();
		WindowState& window = windows.at(currentWindow);
		const Rect rect = nextLayoutRects.at(currentWindow).rect;
		if (rect != window.shown && currentWindow != TooltipId && currentWindow != DragLabelId)    // 둘은 마우스를 받지 않는다
			contentMoved = true;
		window.shown = window.hitRect = rect;
		EndLayer();
	}

	// ---------------------------------------------------------------- 팝업

	void Context::OpenPopup(WidgetId _id)
	{
		OpenPopup(_id, { input.mousePosition.x, input.mousePosition.y, 0.0f, 0.0f });
	}

	void Context::OpenPopup(WidgetId _id, const Rect& _anchor)
	{
		RV_ASSERT(_id != InvalidWidgetId && _id != currentWindow);
		const auto parent = std::ranges::find(popups, currentWindow, &PopupState::id);
		const auto first = popups.begin() + static_cast<std::ptrdiff_t>(CountModals());
		popups.erase(parent != popups.end() ? std::max(parent + 1, first) : first, popups.end());
		popups.push_back({ _id, _anchor, frameCount });
		if (keyTaken)
			FocusPopup(_id);
	}

	void Context::ClosePopup(WidgetId _id)
	{
		popups.erase(std::ranges::find(popups, _id, &PopupState::id), popups.end());
	}

	void Context::CloseAllPopups()
	{
		popups.erase(popups.begin() + static_cast<std::ptrdiff_t>(CountModals()), popups.end());
	}

	void Context::OpenModal(WidgetId _id)
	{
		RV_ASSERT(inFrame && _id != InvalidWidgetId);
		if (IsPopupOpen(_id))
			return;
		CloseAllPopups();
		popups.push_back({ .id = _id, .openedFrame = frameCount, .takesFocus = true, .modal = true });
		focusReturns.push_back({ _id, { focusId, editing } });
		activeId = InvalidWidgetId;    // 끌던 것은 놓친다. 뒤쪽은 이제 뗌을 받지 못한다
	}

	std::size_t Context::CountModals() const
	{
		return static_cast<std::size_t>(std::ranges::find(popups, false, &PopupState::modal) - popups.begin());
	}

	WidgetId Context::GetOpenMenuBar() const
	{
		const std::size_t first = CountModals();
		return first < popups.size() ? popups[first].menuBar : InvalidWidgetId;
	}

	bool Context::IsMenuWindow(WidgetId _id) const
	{
		const auto popup = std::ranges::find(popups, _id, &PopupState::id);
		return popup != popups.end() && !popup->modal;
	}

	bool Context::TakeModalKey(Key _key)
	{
		if (disabled || !IsInTopModal() || input.keyboard.empty())
			return false;
		const auto* event = std::get_if<KeyEvent>(&input.keyboard.back());
		if (event == nullptr || event->key != _key || event->modifiers != KeyModifiers{} || event->repeated)
			return false;
		const bool typing = editing || wasEditing;
		if (_key == Key::Escape ? typing : focusVisible && !typing && focusId != InvalidWidgetId)
			return false;    // Esc는 편집부터 끝내고, Enter는 포커스가 보이는 위젯이 먼저 받는다
		input.keyboard.pop_back();
		return true;
	}

	void Context::CloseSubmenu()
	{
		const auto current = std::ranges::find(popups, currentWindow, &PopupState::id);
		if (current != popups.end() && current + 1 != popups.end() && (current + 1)->submenu)
			popups.erase(current + 1, popups.end());
	}

	bool Context::IsPopupOpen(WidgetId _id) const
	{
		return std::ranges::find(popups, _id, &PopupState::id) != popups.end();
	}

	// 팝업을 연 위젯이 사라지면 팝업도 불리지 않는다. 그대로 두면 보이지 않는 팝업이 입력을 막는다.
	void Context::CloseMissingPopups()
	{
		const auto isMissing = [this](const PopupState& _popup)
		{
			const auto window = windows.find(_popup.id);
			const bool called = window != windows.end() && window->second.lastFrame == frameCount;
			return !called && _popup.openedFrame != frameCount;    // 이미 지나간 자리의 팝업을 방금 열었으면 다음 프레임에 불린다
		};
		popups.erase(std::ranges::find_if(popups, isMissing), popups.end());
	}

	bool Context::IsRightClicked(WidgetId _id) const
	{
		if (disabled || !input.IsReleased(MouseButton::Right) || !IsMouseOnCurrentWindow() || rightPressTarget != mouseTarget)
			return false;
		const auto found = layoutRects.find(_id);
		return found != layoutRects.end() && found->second.visible.Contains(input.mousePosition) && found->second.visible.Contains(rightPressPosition);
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
