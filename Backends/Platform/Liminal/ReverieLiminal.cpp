#include "ReverieLiminal.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <Liminal/Liminal.h>

#include "ReverieGUI/Context.h"
#include "ReverieGUI/Utf8.h"

namespace Reverie
{
	namespace
	{
		std::optional<MouseButton> ToButton(Liminal::MouseButton _button)
		{
			switch (_button)
			{
			case Liminal::MouseButton::Left: return MouseButton::Left;
			case Liminal::MouseButton::Right: return MouseButton::Right;
			case Liminal::MouseButton::Middle: return MouseButton::Middle;
			default: return std::nullopt;
			}
		}

		KeyModifiers ToModifiers(Liminal::Modifiers _modifiers)
		{
			return { (_modifiers & Liminal::Mod::Control) != 0, (_modifiers & Liminal::Mod::Shift) != 0, (_modifiers & Liminal::Mod::Alt) != 0 };
		}

		// Liminal의 키는 글자가 아니라 자리다. Ctrl+C 같은 단축키는 미국 배열(한글 두벌식도 같다)의 자리로 판정한다.
		std::optional<Key> ToKey(const Liminal::KeyData& _key)
		{
			// NumLock이 꺼져 있으면 숫자판은 방향키다
			if ((_key.mods & Liminal::Mod::NumLock) == 0)
			{
				switch (_key.key)
				{
				case Liminal::Key::KP4: return Key::Left;
				case Liminal::Key::KP6: return Key::Right;
				case Liminal::Key::KP8: return Key::Up;
				case Liminal::Key::KP2: return Key::Down;
				case Liminal::Key::KP7: return Key::Home;
				case Liminal::Key::KP1: return Key::End;
				case Liminal::Key::KP9: return Key::PageUp;
				case Liminal::Key::KP3: return Key::PageDown;
				case Liminal::Key::KP0: return Key::Insert;
				case Liminal::Key::KPDecimal: return Key::Delete;
				default: break;
				}
			}

			// 두 쪽 모두 이어진 순서다
			const auto offset = [&](Liminal::Key _first) { return static_cast<int>(_key.key) - static_cast<int>(_first); };
			const auto advance = [](Key _first, int _offset) { return static_cast<Key>(static_cast<int>(_first) + _offset); };
			if (_key.key >= Liminal::Key::A && _key.key <= Liminal::Key::Z)
				return advance(Key::A, offset(Liminal::Key::A));
			if (_key.key >= Liminal::Key::D1 && _key.key <= Liminal::Key::D9)
				return advance(Key::D1, offset(Liminal::Key::D1));
			if (_key.key >= Liminal::Key::F1 && _key.key <= Liminal::Key::F12)
				return advance(Key::F1, offset(Liminal::Key::F1));

			switch (_key.key)
			{
			case Liminal::Key::Left: return Key::Left;
			case Liminal::Key::Right: return Key::Right;
			case Liminal::Key::Up: return Key::Up;
			case Liminal::Key::Down: return Key::Down;
			case Liminal::Key::Home: return Key::Home;
			case Liminal::Key::End: return Key::End;
			case Liminal::Key::PageUp: return Key::PageUp;
			case Liminal::Key::PageDown: return Key::PageDown;
			case Liminal::Key::Insert: return Key::Insert;
			case Liminal::Key::Backspace: return Key::Backspace;
			case Liminal::Key::Delete: return Key::Delete;
			case Liminal::Key::Enter: case Liminal::Key::KPEnter: return Key::Enter;
			case Liminal::Key::Escape: return Key::Escape;
			case Liminal::Key::Tab: return Key::Tab;
			case Liminal::Key::Space: return Key::Space;
			case Liminal::Key::D0: return Key::D0;
			case Liminal::Key::Minus: return Key::Minus;
			case Liminal::Key::Equal: return Key::Equal;
			case Liminal::Key::LeftBracket: return Key::LeftBracket;
			case Liminal::Key::RightBracket: return Key::RightBracket;
			case Liminal::Key::Backslash: return Key::Backslash;
			case Liminal::Key::Semicolon: return Key::Semicolon;
			case Liminal::Key::Apostrophe: return Key::Apostrophe;
			case Liminal::Key::Grave: return Key::Grave;
			case Liminal::Key::Comma: return Key::Comma;
			case Liminal::Key::Period: return Key::Period;
			case Liminal::Key::Slash: return Key::Slash;
			default: return std::nullopt;
			}
		}

		Liminal::CursorShape ToCursorShape(MouseCursor _cursor)
		{
			switch (_cursor)
			{
			case MouseCursor::Arrow: return Liminal::CursorShape::Arrow;
			case MouseCursor::Text: return Liminal::CursorShape::IBeam;
			case MouseCursor::ResizeHorizontal: return Liminal::CursorShape::ResizeEW;
			case MouseCursor::ResizeVertical: return Liminal::CursorShape::ResizeNS;
			case MouseCursor::ResizeDiagonalDown: return Liminal::CursorShape::ResizeNWSE;
			case MouseCursor::ResizeDiagonalUp: return Liminal::CursorShape::ResizeNESW;
			}
			return Liminal::CursorShape::Arrow;
		}
	}

	LiminalPlatform::LiminalPlatform(Context& _context, Liminal::Window& _window, bool _takesInput)
		: context(_context)
		, window(_window)
		, takesInput(_takesInput)
		, mouseWindow(_window.GetID())
	{
		context.SetClipboard({ [] { return std::string(Liminal::GetClipboardText()); }, [](std::string_view _text) { Liminal::SetClipboardText(std::string(_text).c_str()); } });
		context.SetScale(window.GetContentScale());
	}

	LiminalPlatform::~LiminalPlatform()
	{
		context.SetClipboard({});
		context.SetDesktop({}, {});
		SetMouseOwned(false);       // 앱이 정해 둔 커서로 되돌린다
		for (const LiminalDetachedWindow& detached : detachedWindows)
			Liminal::Window::Destroy(detached.window);
		window.StartTextInput();    // Liminal의 기본값
	}

	bool LiminalPlatform::HandleEvent(const Liminal::Event& _event)
	{
		const Liminal::Window* source = FindWindow(_event.window);
		if (source == nullptr)
			return false;

		const std::uint32_t downBefore = buttonsDown;
		const bool ownedBefore = mouseOwned;
		ReadEvent(*source, _event);
		if (source != &window)
			return true;
		if (!takesInput)
			return false;

		switch (_event.type)
		{
		case Liminal::EventType::MouseMove:
		case Liminal::EventType::MouseWheel:
		case Liminal::EventType::MouseButtonDown:
			return mouseOwned;

		// 뗌은 그 버튼의 누름을 UI가 가져갔을 때만 가져간다. 아니면 앱에서 버튼이 눌린 채로 남는다.
		case Liminal::EventType::MouseButtonUp:
		{
			const std::optional<MouseButton> button = ToButton(_event.button.button);
			return button && ownedBefore && (downBefore & (1u << static_cast<int>(*button))) != 0;
		}

		case Liminal::EventType::KeyDown:
		{
			const std::optional<Key> key = ToKey(_event.key);
			return key ? context.WantsKey(*key, ToModifiers(_event.key.mods)) : context.WantsTextInput();
		}
		case Liminal::EventType::TextInput:
		case Liminal::EventType::TextComposition:
			return context.WantsTextInput();
		default:
			return false;
		}
	}

	void LiminalPlatform::ReadEvent(const Liminal::Window& _source, const Liminal::Event& _event)
	{
		switch (_event.type)
		{
		case Liminal::EventType::MouseMove: OnMouseMove(_source, _event); break;
		case Liminal::EventType::MouseEnter: mouseWindow = _event.window; break;

		case Liminal::EventType::MouseLeave:
			if (mouseWindow != _event.window)
				break;    // 우리의 다른 창으로 옮겨 간 것은 나간 것이 아니다
			mouseWindow = 0;
			if (buttonsDown == 0)   // 끌고 있는 중에는 밖에서도 위치를 계속 받는다
			{
				context.AddMouseLeave();
				SetMouseOwned(false);
			}
			break;

		case Liminal::EventType::MouseButtonDown: OnButton(_event, true); break;
		case Liminal::EventType::MouseButtonUp: OnButton(_event, false); break;
		case Liminal::EventType::MouseWheel: context.AddMouseWheel(_event.wheel.dy); break;

		case Liminal::EventType::KeyDown: OnKey(_event); break;
		case Liminal::EventType::TextInput: context.AddCharacter(_event.text.codepoint); break;
		case Liminal::EventType::TextComposition: OnComposition(_event); break;

		case Liminal::EventType::WindowFocus: context.AddWindowFocus(true); break;
		case Liminal::EventType::WindowBlur: context.AddWindowFocus(false); break;
		default: break;
		}
	}

	void LiminalPlatform::Update(bool _appWantsText)
	{
		const InputState& input = context.GetInput();

		// 앱을 누르면 어느 버튼이든 키보드도 앱으로 간다
		if (takesInput && !mouseOwned && std::ranges::find(input.mousePressed, true) != input.mousePressed.end())
			context.SetFocus(InvalidWidgetId);

		// 마우스가 가만히 있어도 그 아래에서 창이 열리거나 닫힐 수 있다
		if (buttonsDown == 0)
			SetMouseOwned(input.mouseInside && context.WantsMouse());

		UpdateTextInput(_appWantsText);
		context.SetScale(window.GetContentScale());    // 창이 배율이 다른 모니터로 갈 수 있다
		if (detaching)
		{
			UpdateDetachedWindows();
			UpdateDesktop();
		}
		UpdateCursor();
	}

	void LiminalPlatform::SetMouseOwned(bool _owned)
	{
		if (mouseOwned == _owned)
			return;
		mouseOwned = _owned;
		UpdateCursor();
	}

	void LiminalPlatform::UpdateCursor()
	{
		const Liminal::CursorShape wanted = ToCursorShape(context.GetMouseCursor());
		for (const LiminalDetachedWindow& detached : detachedWindows)
		{
			if (detached.window->GetCursorShape() != wanted)
				detached.window->SetCursorShape(wanted);
		}

		const Liminal::CursorShape current = window.GetCursorShape();
		if (!takesInput)
		{
			// 바뀔 때만 정한다. 그 사이에 앱이 정한 모양은 그대로 둔다
			if (wanted != shownCursor)
				window.SetCursorShape(wanted);
			shownCursor = wanted;
		}
		else if (mouseOwned)
		{
			if (!cursorReplaced || current != shownCursor)
				appCursor = current;
			if (current != wanted)
				window.SetCursorShape(wanted);
			shownCursor = wanted;
			cursorReplaced = true;
		}
		else if (cursorReplaced)
		{
			cursorReplaced = false;
			if (current == shownCursor)    // 아니면 앱이 새로 정했다
				window.SetCursorShape(appCursor);
		}
	}

	// 위치는 어느 창에서 왔든 앱의 창 기준으로 바꾼다
	void LiminalPlatform::OnMouseMove(const Liminal::Window& _source, const Liminal::Event& _event)
	{
		// 논리 좌표로 바꾸며 생긴 소수점 오차를 없앤다
		const float scale = _source.GetContentScale();
		mouseX = std::round(_event.motion.x * scale);
		mouseY = std::round(_event.motion.y * scale);
		if (&_source != &window)
		{
			std::int32_t from[2] = {};
			std::int32_t to[2] = {};
			_source.GetContentPosition(from[0], from[1]);
			window.GetContentPosition(to[0], to[1]);
			mouseX += static_cast<float>(from[0] - to[0]);
			mouseY += static_cast<float>(from[1] - to[1]);
		}

		context.AddMousePosition({ mouseX, mouseY });
		if (buttonsDown == 0)
			SetMouseOwned(&_source != &window || context.WantsMouse({ mouseX, mouseY }));
	}

	void LiminalPlatform::OnButton(const Liminal::Event& _event, bool _down)
	{
		const std::optional<MouseButton> button = ToButton(_event.button.button);
		if (!button)
			return;

		const std::uint32_t before = buttonsDown;
		const std::uint32_t bit = 1u << static_cast<int>(*button);
		buttonsDown = _down ? (before | bit) : (before & ~bit);
		if (!_down && _event.button.canceled)
			context.AddMouseCancel();    // 뗀 것이 아니라 빼앗겼다. 누르고 있던 버튼마다 온다
		else
			context.AddMouseButton(*button, _down, ToModifiers(_event.button.mods));

		if (before != 0 && buttonsDown == 0)
		{
			if (mouseWindow == 0)
				context.AddMouseLeave();    // 우리 창이 없는 곳에서 뗐다
			SetMouseOwned(mouseWindow != 0 && context.WantsMouse({ mouseX, mouseY }));
		}
	}

	void LiminalPlatform::OnKey(const Liminal::Event& _event)
	{
		if (_event.key.usedByIme)
			return;
		if (const std::optional<Key> key = ToKey(_event.key))
			context.AddKey(*key, ToModifiers(_event.key.mods), _event.key.repeat);
	}

	// ---------------------------------------------------------------- 앱의 창 밖으로 나간 창

	Liminal::Window* LiminalPlatform::FindWindow(std::uint32_t _id) const
	{
		if (_id == window.GetID())
			return &window;
		const auto found = std::ranges::find_if(detachedWindows, [_id](const LiminalDetachedWindow& _detached) { return _detached.window->GetID() == _id; });
		return found != detachedWindows.end() ? found->window : nullptr;
	}

	void LiminalPlatform::EnableDetaching()
	{
#ifdef _WIN32
		detaching = true;
#endif
	}

	std::size_t LiminalPlatform::CreateDetachedWindow()
	{
		Liminal::WindowDesc desc;
		desc.title = "";
		desc.width = 1;
		desc.height = 1;
		desc.resizable = false;      // 크기를 바꾸는 것도 위젯이 한다
		desc.visible = false;
		desc.systemImeUI = false;
		desc.decorated = false;
		desc.taskbar = false;
		desc.focusOnShow = false;
		desc.owner = &window;
		desc.focusable = false;      // 키보드와 한글 입력기는 앱의 창 하나에서만 받는다
		if (Liminal::Window* created = Liminal::Window::Create(desc))
		{
			detachedWindows.push_back({ .window = created });
			detachedStates.emplace_back();
			return detachedWindows.size() - 1;
		}
		return detachedWindows.size();
	}

	void LiminalPlatform::ShowDetachedWindow(std::size_t _index, const DetachedWindow& _content)
	{
		Liminal::Window& target = *detachedWindows[_index].window;
		DetachedState& state = detachedStates[_index];
		detachedWindows[_index].content = &_content;
		state.id = _content.id;
		state.idleFrames = 0;
		if (state.takesMouse != _content.takesMouse)
		{
			state.takesMouse = _content.takesMouse;
			target.SetMousePassthrough(!state.takesMouse);
		}

		// 모니터의 배율이 바뀌면 OS 창의 크기가 스스로 달라지므로 정해 둔 값이 아니라 지금 값과 비교한다
		const std::int32_t x = desktopX + static_cast<std::int32_t>(_content.rect.x);
		const std::int32_t y = desktopY + static_cast<std::int32_t>(_content.rect.y);
		const Liminal::Extent size = { static_cast<std::int32_t>(_content.rect.w), static_cast<std::int32_t>(_content.rect.h) };
		std::int32_t currentX = 0;
		std::int32_t currentY = 0;
		target.GetContentPosition(currentX, currentY);
		if (currentX != x || currentY != y || target.GetFramebufferSize() != size)
			target.SetContentRect(x, y, size);

		if (!state.visible)
		{
			state.visible = true;
			target.SetCloaked(true);
			target.Show();
		}
	}

	void LiminalPlatform::UpdateDetachedWindows()
	{
		// 닫힌 창에 앱이 그리던 것이 끝났을 때다. 그 뒤에 다른 창이 다시 쓴다.
		constexpr int HideDelay = 5;

		const std::span<const DetachedWindow> contents = context.GetDetachedWindows();
		std::vector<std::size_t> assigned(contents.size(), detachedWindows.size());
		for (std::size_t slot = 0; slot < detachedWindows.size(); ++slot)
		{
			detachedWindows[slot].content = nullptr;
			const auto content = std::ranges::find(contents, detachedStates[slot].id, &DetachedWindow::id);
			if (detachedStates[slot].visible && content != contents.end())
				assigned[static_cast<std::size_t>(content - contents.begin())] = slot;
		}

		const std::size_t previousCount = detachedWindows.size();
		std::vector<Liminal::Window*> order;
		for (std::size_t i = 0; i < contents.size(); ++i)
		{
			std::size_t slot = assigned[i];
			if (slot == previousCount)
			{
				slot = static_cast<std::size_t>(std::ranges::find(detachedStates, false, &DetachedState::visible) - detachedStates.begin());
				if (slot == detachedWindows.size())
					slot = CreateDetachedWindow();
				if (slot == detachedWindows.size())
					continue;    // 만들지 못했다
			}
			ShowDetachedWindow(slot, contents[i]);
			order.push_back(detachedWindows[slot].window);
		}

		for (std::size_t slot = 0; slot < detachedWindows.size(); ++slot)
		{
			DetachedState& state = detachedStates[slot];
			if (detachedWindows[slot].content != nullptr || !state.visible || ++state.idleFrames < HideDelay)
				continue;
			state.visible = false;
			detachedWindows[slot].window->Hide();
		}

		// 이미 순서가 맞는 뒤쪽의 것은 두고 나머지만 차례로 맨 앞에 올린다.
		// 모두 다시 올리면 뒤에 있어야 할 창이 잠깐 앞으로 나온다.
		auto kept = detachedOrder.begin();
		bool raising = false;
		for (Liminal::Window* target : order)
		{
			if (!raising)
			{
				kept = std::find(kept, detachedOrder.end(), target);
				raising = kept == detachedOrder.end();
				if (!raising)
				{
					++kept;
					continue;
				}
			}
			target->BringToFront();
		}
		detachedOrder = std::move(order);
	}

	void LiminalPlatform::UpdateDesktop()
	{
		// 다른 프로그램이 지금 최소화할 수도 있다. 위치를 먼저 읽어야 화면 밖으로 옮겨진 값을 걸러 낸다
		std::int32_t x = 0;
		std::int32_t y = 0;
		window.GetContentPosition(x, y);
		if (window.IsMinimized())
			return;    // 최소화된 창의 위치는 뜻이 없다. 딸린 창도 OS가 함께 숨긴다

		desktopX = x;
		desktopY = y;

		std::vector<Liminal::MonitorInfo> monitors(Liminal::GetMonitors(nullptr, 0));
		monitors.resize(std::min(monitors.size(), Liminal::GetMonitors(monitors.data(), monitors.size())));
		std::vector<Rect> screens;
		for (const Liminal::MonitorInfo& monitor : monitors)
			screens.push_back({ static_cast<float>(monitor.workX), static_cast<float>(monitor.workY), static_cast<float>(monitor.workWidth), static_cast<float>(monitor.workHeight) });
		context.SetDesktop({ static_cast<float>(x), static_cast<float>(y) }, screens);
	}

	// ---------------------------------------------------------------- 글자와 한글 조합

	void LiminalPlatform::OnComposition(const Liminal::Event& _event)
	{
		const std::string_view text = _event.text.utf8;
		if (!composing && (text.empty() || !context.WantsTextInput()))
			return;    // 앱의 입력란에서 조합하고 있다
		if (!text.empty() && !composing)
			composingId = context.GetFocusId();
		composing = !text.empty();

		// Liminal의 커서는 글자 단위이고 Context는 바이트 단위다
		std::size_t offset = 0;
		for (std::int32_t i = 0; i < _event.text.cursor && offset < text.size(); ++i)
			(void)DecodeUtf8(text, offset);
		context.AddComposition(text, offset);
	}

	void LiminalPlatform::UpdateTextInput(bool _appWantsText)
	{
		// 앱이 포커스를 옮겼으면 조합하던 글자가 다른 위젯에 들어가지 않게 버린다.
		// 마우스로 옮긴 것이면 누르기 전에 Liminal이 이미 확정했다.
		if (composing && !context.IsEditing(composingId))
		{
			window.StopTextInput();
			context.AddComposition({}, 0);
			composing = false;
		}

		if (context.WantsTextInput() || _appWantsText)
			window.StartTextInput();
		else
			window.StopTextInput();
		if (!context.WantsTextInput())
		{
			caret[2] = -1;    // 앱이 자기 입력란의 위치로 바꿀 수 있으므로 다음에는 다시 알린다
			return;
		}

		// 한자 후보 창이 뜰 곳. Liminal은 논리 좌표를 받는다.
		const float scale = window.GetContentScale();
		const Rect rect = context.GetCaretRect();
		const std::int32_t next[4] =
		{
			static_cast<std::int32_t>(std::floor(rect.x / scale)), static_cast<std::int32_t>(std::floor(rect.y / scale)),
			static_cast<std::int32_t>(std::ceil(rect.w / scale)), static_cast<std::int32_t>(std::ceil(rect.h / scale)),
		};
		if (!std::equal(std::begin(next), std::end(next), std::begin(caret)))
		{
			std::copy(std::begin(next), std::end(next), std::begin(caret));
			window.SetTextInputRect(next[0], next[1], next[2], next[3]);
		}
	}
}
