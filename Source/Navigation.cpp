#include "Navigation.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

#include "TextEditor.h"
#include "ReverieGUI/Context.h"
#include "ReverieGUI/Core.h"

namespace Reverie
{
	namespace
	{
		// 글자를 치는 칸이 쓰는 것. EditText와 맞춘다
		bool IsEditingKey(const KeyEvent& _event)
		{
			if (_event.modifiers.alt)
				return _event.modifiers.ctrl;    // AltGr로 글자를 치는 배열이 있다
			if (!_event.modifiers.ctrl)
				return _event.key < Key::F1 || _event.key > Key::F12;
			switch (_event.key)
			{
			case Key::A: case Key::C: case Key::V: case Key::X: case Key::Y: case Key::Z:
			case Key::Backspace: case Key::Delete:
				return true;
			default:
				return IsNavigationKey(_event.key) && _event.key != Key::F10;
			}
		}
	}

	// ---------------------------------------------------------------- 위젯이 부르는 것

	void Context::SetKeyboardNavigation(bool _enabled)
	{
		navigation = _enabled;
		if (_enabled)
			return;
		focusVisible = mouseIgnored = false;
		focusReturns.clear();
		beforeMenu = {};
		if (!editing)
			SetFocus(InvalidWidgetId);
	}

	Context::FocusEntry Context::MakeFocusEntry(WidgetId _id) const
	{
		return { .id = _id, .window = currentWindow, .scroll = currentScroll, .menuBar = IsPopupOpen(currentWindow) ? InvalidWidgetId : currentMenuBar, .listRow = currentRow };
	}

	ButtonState Context::ControlBehavior(WidgetId _id, const Rect& _rect, const ControlDesc& _desc)
	{
		ButtonState state = ButtonBehavior(_id, _rect);
		if (disabled || !navigation || (currentWindow != InvalidWidgetId && windows.at(currentWindow).behindTab))
			return state;

		FocusEntry& entry = focusOrder.emplace_back(MakeFocusEntry(_id));
		entry.rect = _rect;
		entry.row = _desc.row;
		entry.selected = _desc.selected;
		entry.isDefault = _desc.isDefault;
		if (focusRow.list != InvalidWidgetId && focusRow == currentRow)
		{
			focusRow = {};
			MoveFocus({ _id });
			arrivedId = _id;
			arrivedFrame = frameCount;
			arrivedModifiers = {};
		}
		if (focusId != _id)
			return state;

		focusSeen = true;
		editing = false;
		if (TakeKey(_id, Key::Enter) || TakeKey(_id, Key::Space))
			state.activated = state.clicked = true;
		state.focused = focusVisible;
		return state;
	}

	bool Context::FocusBehavior(WidgetId _id)
	{
		RV_ASSERT(inFrame && _id != InvalidWidgetId);
		if (currentWindow != InvalidWidgetId && windows.at(currentWindow).behindTab)
			return false;    // 보이지 않는 칸에 글자가 들어가면 안 된다
		if (disabled)
		{
			if (focusId == _id)
				SetFocus(InvalidWidgetId);    // 치는 동안 고칠 수 없게 됐다
			return false;
		}
		focusOrder.emplace_back(MakeFocusEntry(_id)).text = true;
		if (focusId != _id)
			return false;

		focusSeen = true;
		if (!editing && TakeKey(_id, Key::Enter))
		{
			editing = true;
			input.keyboard.clear();    // Enter보다 먼저 친 글자는 이 칸의 것이 아니다
		}
		return editing;
	}

	void Context::SetFocus(WidgetId _id)
	{
		const bool edits = _id != InvalidWidgetId;    // 글자를 치는 칸이 아니면 ControlBehavior가 끈다
		if (focusId == _id && editing == edits)
			return;
		focusId = _id;
		editing = edits;
		focusIsNew = true;
		focusVisible &= edits;
		caretRect = {};
		textEditor->End();   // 같은 위젯으로 돌아와도 처음부터 다시 시작한다
	}

	void Context::EndTextInput()
	{
		if (!navigation)
			SetFocus(InvalidWidgetId);
		editing = false;
		caretRect = {};
		textEditor->End();
	}

	std::optional<KeyModifiers> Context::TakeKey(WidgetId _id, Key _key)
	{
		if (disabled || !navigation || focusId != _id || editing || wasEditing || input.keyboard.empty() || input.IsDown(MouseButton::Left))
			return std::nullopt;
		if (!popups.empty() && popups.back().id != currentWindow)
			return std::nullopt;    // 키는 맨 위의 팝업이 쓴다
		const auto* event = std::get_if<KeyEvent>(&input.keyboard.back());
		if (event == nullptr || event->key != _key || event->modifiers.ctrl || event->modifiers.alt)
			return std::nullopt;

		// 누르고 있어도 한 번만 눌린다. 테두리가 없으면 무엇이 눌릴지 보이지 않으므로 누르지 않는다.
		const bool activates = _key == Key::Enter || _key == Key::Space;
		if (activates && (!focusVisible || event->repeated))
			return std::nullopt;

		const KeyModifiers modifiers = event->modifiers;
		input.keyboard.pop_back();
		focusVisible = true;
		keyTaken = true;
		return modifiers;
	}

	KeyModifiers Context::GetClickModifiers() const
	{
		if (input.IsReleased(MouseButton::Left))
			return input.mouseModifiers;
		return arrivedFrame == frameCount ? arrivedModifiers : KeyModifiers{};
	}

	bool Context::TakeShortcut(const Shortcut& _shortcut, bool _repeats)
	{
		RV_ASSERT(inFrame && "BeginFrame과 EndFrame 사이에서 부른다");
		const bool isBehind = !popups.empty() || (currentWindow != InvalidWidgetId && currentWindow != activeWindow);
		if (disabled || _shortcut.IsEmpty() || (isBehind && !IsInTopModal()))
			return false;

		const auto matches = [&](const KeyboardEvent& _event)
		{
			const auto* key = std::get_if<KeyEvent>(&_event);
			if (key == nullptr || key->key != _shortcut.key || key->modifiers != _shortcut.modifiers || (key->repeated && !_repeats))
				return false;
			if ((editing || wasEditing) && IsEditingKey(*key))
				return false;
			return !(focusVisible && IsNavigationKey(key->key) && !key->modifiers.ctrl && !key->modifiers.alt);
		};
		const auto found = std::ranges::find_if(input.keyboard, matches);
		if (found == input.keyboard.end())
			return false;
		input.keyboard.erase(found);
		return true;
	}

	bool Context::WantsKey(Key _key, KeyModifiers _modifiers) const
	{
		if (WantsTextInput() || IsModalOpen())
			return true;
		if (_key == Key::Escape)
			return !popups.empty() || activeId != InvalidWidgetId || focusVisible || IsPicking();
		if (!navigation || !IsNavigationKey(_key) || _modifiers.alt)
			return false;
		if (_modifiers.ctrl)
			return _key == Key::Tab && activeWindow != InvalidWidgetId;
		if (!popups.empty())
			return true;
		switch (_key)
		{
		case Key::Enter: case Key::Space: return focusVisible;
		case Key::Tab: return focusId != InvalidWidgetId || activeWindow != InvalidWidgetId;
		case Key::F10: return std::ranges::any_of(focusOrder, [](const FocusEntry& _entry) { return _entry.menuBar != InvalidWidgetId; });
		default: return focusId != InvalidWidgetId;
		}
	}

	// ---------------------------------------------------------------- 찾기

	const Context::FocusEntry* Context::FindFocusEntry(WidgetId _id) const
	{
		const auto found = std::ranges::find(focusOrder, _id, &FocusEntry::id);
		return _id != InvalidWidgetId && found != focusOrder.end() ? &*found : nullptr;
	}

	const Context::FocusEntry* Context::FindFirstFocus(WidgetId _window, bool _last) const
	{
		const FocusEntry* result = nullptr;
		for (const FocusEntry& entry : focusOrder)
		{
			if (entry.window == _window && (result == nullptr || _last))
				result = &entry;
		}
		if (result == nullptr || !result->row)
			return result;

		const FocusEntry* first = nullptr;
		for (const FocusEntry& entry : focusOrder)
		{
			if (!entry.IsSameList(*result))
				continue;
			if (entry.selected)
				return &entry;
			if (first == nullptr)
				first = &entry;
		}
		return first;
	}

	std::optional<LayoutRect> Context::GetFocusRect(const FocusEntry& _entry) const
	{
		return _entry.rect ? std::optional(LayoutRect{ .rect = *_entry.rect, .visible = *_entry.rect }) : GetLayoutRect(_entry.id);
	}

	const Context::FocusEntry* Context::FindFocusToward(const FocusEntry& _from, Key _key) const
	{
		const std::optional<LayoutRect> start = GetFocusRect(_from);
		if (!start)
			return nullptr;
		const Rect& from = start->rect;

		if (_key == Key::Home || _key == Key::End)
		{
			const FocusEntry* result = nullptr;
			for (const FocusEntry& entry : focusOrder)
			{
				if (entry.window == _from.window && entry.scroll == _from.scroll && (result == nullptr || _key == Key::End))
					result = &entry;
			}
			return result;
		}

		const bool isPage = _key == Key::PageUp || _key == Key::PageDown;
		const float page = isPage ? GetLayoutRect(_from.scroll).value_or(LayoutRect{}).rect.h : 0.0f;
		const FocusEntry* result = nullptr;
		float best = std::numeric_limits<float>::infinity();
		for (const FocusEntry& entry : focusOrder)
		{
			const std::optional<LayoutRect> place = entry.window == _from.window && entry.id != _from.id ? GetFocusRect(entry) : std::nullopt;
			if (!place)
				continue;

			// 다른 스크롤 영역의 가려진 위젯은 바깥의 위젯과 자리가 겹칠 수 있다
			const bool isSameScroll = entry.scroll == _from.scroll;
			const Rect& to = isSameScroll ? place->rect : place->visible;
			if (to.IsEmpty() || (isPage && !isSameScroll))
				continue;

			const float x = to.x + to.w * 0.5f - (from.x + from.w * 0.5f);
			const float y = to.y + to.h * 0.5f - (from.y + from.h * 0.5f);
			const float gapX = std::max({ 0.0f, to.x - from.Right(), from.x - to.Right() });
			const float gapY = std::max({ 0.0f, to.y - from.Bottom(), from.y - to.Bottom() });
			const bool besideX = to.x < from.Right() && from.x < to.Right();
			const bool besideY = to.y < from.Bottom() && from.y < to.Bottom();

			// 같은 줄에 있는 것끼리는 좌우로, 아니면 위아래로 옮긴다
			float score = 0.0f;
			switch (_key)
			{
			case Key::Left:  if (!besideY || besideX || x >= 0.0f) continue; score = gapX + std::abs(y) * 0.1f; break;
			case Key::Right: if (!besideY || besideX || x <= 0.0f) continue; score = gapX + std::abs(y) * 0.1f; break;
			case Key::Up:    if (besideY || y >= 0.0f) continue; score = gapY + gapX * 2.0f + std::abs(to.x - from.x) * 0.01f; break;
			case Key::Down:  if (besideY || y <= 0.0f) continue; score = gapY + gapX * 2.0f + std::abs(to.x - from.x) * 0.01f; break;
			default:
				// 한 화면 안에서 가장 먼 것
				if (besideY || (_key == Key::PageUp ? y >= 0.0f : y <= 0.0f) || std::abs(y) > std::max(page, from.h) + 0.5f)
					continue;
				score = gapX * 2.0f - std::abs(y);
				break;
			}
			if (score < best)
			{
				best = score;
				result = &entry;
			}
		}
		return result;
	}

	// ---------------------------------------------------------------- 옮기기

	void Context::MoveFocus(const FocusTarget& _target)
	{
		SetFocus(_target.id);
		editing = _target.editing;
		focusVisible = _target.id != InvalidWidgetId;
	}

	void Context::StepFocus(bool _backward)
	{
		const FocusEntry* current = FindFocusEntry(focusId);
		if (navigation && !editing && !popups.empty() && (current == nullptr || current->window != popups.back().id))
		{
			FocusPopup(popups.back().id);
			return;
		}

		const FocusEntry* target = nullptr;
		if (current == nullptr)
		{
			if (!navigation)
				return;
			target = FindFirstFocus(activeWindow, _backward);
		}
		else
		{
			// 한 바퀴를 돌면 자기 자신이 나오므로 반드시 멈춘다
			const std::size_t count = focusOrder.size();
			std::size_t index = static_cast<std::size_t>(current - focusOrder.data());
			do
			{
				index = (index + (_backward ? count - 1 : 1)) % count;
				target = &focusOrder[index];
			} while (target != current && (target->window != current->window || target->IsSameList(*current)));

			if (target->row && target != current)
			{
				const auto isSelected = [&](const FocusEntry& _entry) { return _entry.selected && _entry.IsSameList(*target); };
				const auto isInList = [&](const FocusEntry& _entry) { return _entry.IsSameList(*target); };
				const auto selected = std::ranges::find_if(focusOrder, isSelected);
				target = selected != focusOrder.end() ? &*selected : &*std::ranges::find_if(focusOrder, isInList);
			}
		}
		if (target != nullptr)
			MoveFocus({ target->id, target->text });
	}

	void Context::StepWindow(bool _backward)
	{
		std::vector<WidgetId> shown;
		for (const WidgetId id : windowOrder)
		{
			if (const WindowState& window = windows.at(id); window.lastFrame == frameCount && (!window.hidden || window.behindTab))
				shown.push_back(id);
		}
		if (shown.empty())
			return;
		std::ranges::sort(shown, {}, [this](WidgetId _id) { return windows.at(_id).serial; });

		const std::size_t count = shown.size();
		const auto active = std::ranges::find(shown, activeWindow);
		const std::size_t index = active != shown.end() ? static_cast<std::size_t>(active - shown.begin()) + (_backward ? count - 1 : 1) : _backward ? count - 1 : 0;
		SetFocus(InvalidWidgetId);
		enteredWindow = shown[index % count];
		RaiseWindow(enteredWindow);
	}

	void Context::StepMenu(bool _backward)
	{
		const PopupState front = popups[CountModals()];
		std::vector<WidgetId> titles;
		std::size_t index = 0;
		for (const FocusEntry& entry : focusOrder)
		{
			if (entry.menuBar != front.menuBar)
				continue;
			if (HashId("##Popup", entry.id) == front.id)
				index = titles.size();
			titles.push_back(entry.id);
		}
		if (titles.empty())
			return;

		const WidgetId title = titles[(index + (_backward ? titles.size() - 1 : 1)) % titles.size()];
		const std::optional<LayoutRect> rect = GetLayoutRect(title);
		if (!rect)
			return;
		CloseAllPopups();
		std::erase_if(focusReturns, [this](const FocusReturn& _return) { return !IsPopupOpen(_return.popup); });
		MoveFocus({ title });
		popups.push_back({ .id = HashId("##Popup", title), .anchor = rect->rect, .openedFrame = frameCount, .menuBar = front.menuBar });
		FocusPopup(popups.back().id);
	}

	void Context::EnterMenuBar()
	{
		const auto title = std::ranges::find_if(focusOrder, [](const FocusEntry& _entry) { return _entry.menuBar != InvalidWidgetId; });
		if (title == focusOrder.end())
			return;
		beforeMenu = { focusId, editing };
		MoveFocus({ title->id });
	}

	void Context::LeaveMenuBar()
	{
		MoveFocus(beforeMenu);
		beforeMenu = {};
	}

	void Context::HandleFocusKey()
	{
		const auto* event = !input.keyboard.empty() ? std::get_if<KeyEvent>(&input.keyboard.back()) : nullptr;
		if (event == nullptr || event->modifiers.alt)
			return;
		const auto [key, modifiers, repeated] = *event;
		if (key == Key::Tab && !modifiers.ctrl)
		{
			StepFocus(modifiers.shift);
			return;
		}
		if (!navigation || !IsNavigationKey(key) || input.IsDown(MouseButton::Left))
			return;
		if (key == Key::Tab)
		{
			if (popups.empty())
				StepWindow(modifiers.shift);
			return;
		}
		if (modifiers.ctrl)
			return;

		const FocusEntry* current = FindFocusEntry(focusId);
		const bool onMenuBar = current != nullptr && current->menuBar != InvalidWidgetId && focusVisible;
		if (key == Key::F10)
		{
			if (!popups.empty() || modifiers.shift || repeated)
				return;
			if (onMenuBar)
				LeaveMenuBar();
			else
				EnterMenuBar();
			return;
		}
		if (editing || wasEditing || key == Key::Enter || key == Key::Space)
			return;
		if (key != Key::Escape)
			MoveFocusByKey(key, modifiers);
		else if (onMenuBar)
			LeaveMenuBar();
		else
			focusVisible = false;
	}

	void Context::MoveFocusByKey(Key _key, KeyModifiers _modifiers)
	{
		const FocusEntry* current = FindFocusEntry(focusId);
		const WidgetId popup = !popups.empty() ? popups.back().id : InvalidWidgetId;
		if (popup != InvalidWidgetId)
		{
			// 마우스로 쓰던 메뉴면 마우스가 가리키던 줄에서 시작한다
			const FocusEntry* hovered = !mouseIgnored && !popups.back().modal ? FindFocusEntry(hoveredId) : nullptr;
			if (hovered != nullptr && hovered->window == popup)
			{
				if (current == nullptr || current->window != popup)
					FocusPopup(popup);
				popups.back().takesFocus = false;
				current = hovered;
			}
			mouseIgnored = true;
		}

		const bool isInside = current != nullptr && (popup == InvalidWidgetId || current->window == popup);
		const FocusEntry* target = isInside ? FindFocusToward(*current, _key) : nullptr;
		if (target == nullptr && popup != InvalidWidgetId)
		{
			if (_key == Key::Left && popups.back().submenu)
			{
				popups.pop_back();
				popupBacked = true;
				return;
			}
			if ((_key == Key::Left || _key == Key::Right) && GetOpenMenuBar() != InvalidWidgetId)
			{
				StepMenu(_key == Key::Left);
				return;
			}
			if (!isInside)
			{
				FocusPopup(popup);
				return;
			}
			if (current->row && (_key == Key::Up || _key == Key::Down))
				target = FindFocusToward(*current, _key == Key::Up ? Key::End : Key::Home);    // 메뉴는 끝에서 처음으로 돈다
		}
		if (!isInside)
			return;
		if (target == nullptr)
			target = current;
		MoveFocus({ target->id });
		if (target != current)
		{
			arrivedId = target->id;
			arrivedFrame = frameCount + 1;
			arrivedModifiers = _modifiers;
		}
	}

	// ---------------------------------------------------------------- 팝업과 창

	void Context::FocusPopup(WidgetId _id)
	{
		const auto popup = std::ranges::find(popups, _id, &PopupState::id);
		if (popup == popups.end())
			return;
		popup->takesFocus = true;
		focusVisible = true;
		mouseIgnored = true;
		if (focusReturns.empty() || focusReturns.back().popup != _id)
			focusReturns.push_back({ _id, { focusId, editing } });
	}

	void Context::UpdatePopupFocus()
	{
		// 닫힌 팝업을 열기 전으로 돌아간다. 그 사이에 앱이 포커스를 정했으면 그대로 둔다.
		std::optional<FocusTarget> target;
		for (; !focusReturns.empty() && !IsPopupOpen(focusReturns.back().popup); focusReturns.pop_back())
			target = focusReturns.back().target;
		if (target && !focusIsNew)
		{
			// 메뉴를 골랐으면 메뉴 바에 머물지 않고 하던 일로 돌아간다
			const FocusEntry* opener = FindFocusEntry(target->id);
			if (popups.empty() && !popupBacked && opener != nullptr && opener->menuBar != InvalidWidgetId)
			{
				target = beforeMenu;
				beforeMenu = {};
			}
			const bool isVisible = focusVisible;
			MoveFocus(*target);
			focusVisible &= isVisible;
		}

		if (!popups.empty() && popups.back().takesFocus)
		{
			PopupState& popup = popups.back();
			const FocusEntry* current = FindFocusEntry(focusId);
			const auto isDefault = [&popup](const FocusEntry& _entry) { return _entry.window == popup.id && _entry.isDefault; };
			const auto found = std::ranges::find_if(focusOrder, isDefault);
			const bool isVisible = focusVisible;
			if (popup.modal && current != nullptr && current->window == popup.id)
			{
				popup.takesFocus = false;    // 앱이 정했다
			}
			else if (const FocusEntry* first = found != focusOrder.end() ? &*found : FindFirstFocus(popup.id))
			{
				MoveFocus({ first->id });
				popup.takesFocus = false;
			}
			else if (popup.modal && !focusIsNew)
			{
				SetFocus(InvalidWidgetId);    // 아직 비어 있어도 뒤쪽은 키를 받지 않는다
			}
			if (popup.modal)
				focusVisible = isVisible;    // 마우스로 열었으면 테두리를 그리지 않는다
		}
		if (popups.empty())
			mouseIgnored = false;
	}

	void Context::UpdateWindowFocus()
	{
		if (enteredWindow == InvalidWidgetId)
			return;
		const auto window = windows.find(enteredWindow);
		if (activeWindow != enteredWindow || focusId != InvalidWidgetId || window == windows.end())
		{
			enteredWindow = InvalidWidgetId;    // 그 사이에 다른 곳으로 갔다
			return;
		}
		if (window->second.lastFrame != frameCount || window->second.hidden)
			return;    // 다른 탭에 가려져 있던 창은 다음 프레임에 나타난다

		const FocusEntry* target = FindFocusEntry(window->second.lastFocus);
		if (target == nullptr || target->window != enteredWindow)
			target = FindFirstFocus(enteredWindow);
		if (target != nullptr)
			MoveFocus({ target->id });
		enteredWindow = InvalidWidgetId;
	}

	// 지운 항목이나 다른 폴더로 바뀐 목록처럼 포커스가 있던 위젯이 사라지면 그 자리에서 가까운 것으로 옮긴다
	void Context::ReplaceLostFocus()
	{
		const FocusEntry* nearest = nullptr;
		float best = std::numeric_limits<float>::infinity();
		for (const FocusEntry& entry : focusOrder)
		{
			const std::optional<LayoutRect> place = focusVisible && !editing && lostEntry.id == focusId && entry.IsSameList(lostEntry) ? GetFocusRect(entry) : std::nullopt;
			if (!place)
				continue;
			const float distance = std::abs(place->rect.x - lostRect.x) + std::abs(place->rect.y - lostRect.y);
			if (distance < best)
			{
				best = distance;
				nearest = &entry;
			}
		}
		MoveFocus({ nearest != nullptr ? nearest->id : InvalidWidgetId });
	}

	// ---------------------------------------------------------------- 프레임의 끝

	void Context::UpdateFocus()
	{
		const FocusEntry* current = FindFocusEntry(focusId);
		if (current != nullptr && !current->text)
			editing = false;

		if (input.IsPressed(MouseButton::Left))
		{
			// 편집하는 중에 연 메뉴를 누르거나 닫아도 편집하던 칸은 그대로 남는다
			const bool onPopup = std::ranges::find(popups, mouseTarget.window, &PopupState::id) != popups.end();
			const bool openedMenu = GetOpenMenuBar() != InvalidWidgetId && popups[CountModals()].openedFrame == frameCount;
			const bool keepsFocus = mouseTarget.blocked || openedMenu || (onPopup && current != nullptr && current->window != mouseTarget.window);
			if (activeId != focusId && !keepsFocus)
			{
				SetFocus(FindFocusEntry(activeId) != nullptr ? activeId : InvalidWidgetId);
				editing = false;
			}
			focusVisible = false;
			beforeMenu = {};
		}

		HandleFocusKey();
		UpdatePopupFocus();
		UpdateWindowFocus();
		if (!focusSeen && !focusIsNew && focusId != InvalidWidgetId)
			ReplaceLostFocus();
		revealFocus = focusIsNew && !input.IsPressed(MouseButton::Left);
		focusIsNew = false;

		if (const FocusEntry* entry = FindFocusEntry(focusId))
		{
			lostEntry = *entry;
			lostRect = GetFocusRect(*entry).value_or(LayoutRect{}).rect;
			if (entry->window != InvalidWidgetId)
				windows.at(entry->window).lastFocus = focusId;
		}
	}

	void Context::DrawFocusMark()
	{
		constexpr float Thickness = 2.0f;

		const FocusEntry* entry = focusVisible && !editing ? FindFocusEntry(focusId) : nullptr;
		if (entry == nullptr || entry->menuBar != InvalidWidgetId || (entry->row && IsMenuWindow(entry->window)))
			return;    // 메뉴의 줄은 배경색으로 보인다
		const std::optional<LayoutRect> place = GetFocusRect(*entry);
		if (!place || place->visible.IsEmpty())
			return;
		DrawList& list = entry->window == InvalidWidgetId ? drawList : windows.at(entry->window).drawList;
		list.AddRect(place->visible, theme.accent, entry->row ? theme.rowRounding : theme.rounding, Thickness);
	}
}
