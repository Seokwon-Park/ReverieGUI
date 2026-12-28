#include "ReverieWin32.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <Windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <imm.h>

#include "ReverieGUI/Context.h"
#include "ReverieGUI/Utf8.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "imm32.lib")
#pragma comment(lib, "dwmapi.lib")

static_assert(std::is_same_v<HWND, HWND__*> && sizeof(WPARAM) == sizeof(std::uintptr_t) && sizeof(LPARAM) == sizeof(std::intptr_t));

namespace Reverie
{
	namespace
	{
		// 캡처 중에는 창 왼쪽이나 위로 나가 음수가 될 수 있어서 LOWORD/HIWORD를 쓰면 안 된다
		Vec2 GetPosition(LPARAM _lParam)
		{
			return { static_cast<float>(GET_X_LPARAM(_lParam)), static_cast<float>(GET_Y_LPARAM(_lParam)) };
		}

		std::string ToUtf8(std::wstring_view _text)
		{
			const int length = WideCharToMultiByte(CP_UTF8, 0, _text.data(), static_cast<int>(_text.size()), nullptr, 0, nullptr, nullptr);
			std::string result(static_cast<std::size_t>(length), '\0');
			WideCharToMultiByte(CP_UTF8, 0, _text.data(), static_cast<int>(_text.size()), result.data(), length, nullptr, nullptr);
			return result;
		}

		std::wstring ToUtf16(std::string_view _text)
		{
			const int length = MultiByteToWideChar(CP_UTF8, 0, _text.data(), static_cast<int>(_text.size()), nullptr, 0);
			std::wstring result(static_cast<std::size_t>(length), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, _text.data(), static_cast<int>(_text.size()), result.data(), length);
			return result;
		}

		std::string ReadClipboard(HWND _window)
		{
			if (!OpenClipboard(_window))
				return {};

			std::string result;
			if (const HANDLE handle = GetClipboardData(CF_UNICODETEXT))
			{
				if (const auto* text = static_cast<const wchar_t*>(GlobalLock(handle)))
				{
					// 다른 프로그램이 끝의 0을 빠뜨렸어도 메모리 밖을 읽지 않는다
					result = ToUtf8({ text, wcsnlen(text, GlobalSize(handle) / sizeof(wchar_t)) });
					GlobalUnlock(handle);
				}
			}
			CloseClipboard();
			return result;
		}

		void WriteClipboard(HWND _window, std::string_view _text)
		{
			const std::wstring text = ToUtf16(_text);
			const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
			if (memory == nullptr)
				return;
			if (void* target = GlobalLock(memory))
			{
				std::memcpy(target, text.c_str(), (text.size() + 1) * sizeof(wchar_t));
				GlobalUnlock(memory);
			}

			bool given = false;
			if (OpenClipboard(_window))
			{
				EmptyClipboard();
				given = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;   // 성공하면 Windows가 메모리의 주인이다
				CloseClipboard();
			}
			if (!given)
				GlobalFree(memory);
		}

		// 메시지가 만들어진 순간의 상태. 메시지가 밀려 있어도 맞는다.
		KeyModifiers GetModifiers()
		{
			return { GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0, GetKeyState(VK_MENU) < 0 };
		}

		std::optional<Key> ToKey(WPARAM _virtualKey)
		{
			// 두 쪽 모두 이어진 순서다. 글자와 숫자의 가상 키는 그 글자의 코드와 같다
			const auto advance = [&](Key _first, int _base) { return static_cast<Key>(static_cast<int>(_first) + static_cast<int>(_virtualKey) - _base); };
			if (_virtualKey >= 'A' && _virtualKey <= 'Z')
				return advance(Key::A, 'A');
			if (_virtualKey >= '0' && _virtualKey <= '9')
				return advance(Key::D0, '0');
			if (_virtualKey >= VK_F1 && _virtualKey <= VK_F12)
				return advance(Key::F1, VK_F1);

			switch (_virtualKey)
			{
			case VK_LEFT: return Key::Left;
			case VK_RIGHT: return Key::Right;
			case VK_UP: return Key::Up;
			case VK_DOWN: return Key::Down;
			case VK_HOME: return Key::Home;
			case VK_END: return Key::End;
			case VK_PRIOR: return Key::PageUp;
			case VK_NEXT: return Key::PageDown;
			case VK_INSERT: return Key::Insert;
			case VK_BACK: return Key::Backspace;
			case VK_DELETE: return Key::Delete;
			case VK_RETURN: return Key::Enter;
			case VK_ESCAPE: return Key::Escape;
			case VK_TAB: return Key::Tab;
			case VK_SPACE: return Key::Space;
			case VK_OEM_MINUS: return Key::Minus;
			case VK_OEM_PLUS: return Key::Equal;
			case VK_OEM_4: return Key::LeftBracket;
			case VK_OEM_6: return Key::RightBracket;
			case VK_OEM_5: return Key::Backslash;
			case VK_OEM_1: return Key::Semicolon;
			case VK_OEM_7: return Key::Apostrophe;
			case VK_OEM_3: return Key::Grave;
			case VK_OEM_COMMA: return Key::Comma;
			case VK_OEM_PERIOD: return Key::Period;
			case VK_OEM_2: return Key::Slash;
			default: return std::nullopt;    // 입력기가 가져간 키(VK_PROCESSKEY)도 여기로 온다
			}
		}

		// 입력기의 상태를 쓰는 동안만 붙잡는다. 입력기가 꺼진 창이면 handle이 nullptr이다.
		struct InputMethod
		{
			explicit InputMethod(HWND _window) : window(_window), handle(ImmGetContext(_window)) {}
			~InputMethod()
			{
				if (handle != nullptr)
					ImmReleaseContext(window, handle);
			}
			InputMethod(const InputMethod&) = delete;
			InputMethod& operator=(const InputMethod&) = delete;

			[[nodiscard]] std::wstring GetString(DWORD _kind) const
			{
				const LONG bytes = handle != nullptr ? ImmGetCompositionStringW(handle, _kind, nullptr, 0) : 0;
				if (bytes <= 0)
					return {};
				std::wstring result(static_cast<std::size_t>(bytes) / sizeof(wchar_t), L'\0');
				ImmGetCompositionStringW(handle, _kind, result.data(), static_cast<DWORD>(bytes));
				return result;
			}

			HWND window = nullptr;
			HIMC handle = nullptr;
		};

		void FinishInputMethod(HWND _window, bool _keepText)
		{
			if (const InputMethod method(_window); method.handle != nullptr)
				ImmNotifyIME(method.handle, NI_COMPOSITIONSTR, _keepText ? CPS_COMPLETE : CPS_CANCEL, 0);
		}
	}

	Win32Platform::Win32Platform(Context& _context, bool _takesInput)
		: context(_context), takesInput(_takesInput)
	{
		context.SetClipboard({ [this] { return ReadClipboard(window); }, [this](std::string_view _text) { WriteClipboard(window, _text); } });
	}

	Win32Platform::~Win32Platform()
	{
		context.SetClipboard({});
		context.SetDesktop({}, {});
		for (const Win32DetachedWindow& detached : detachedWindows)
		{
			SetWindowLongPtrW(detached.handle, GWLP_USERDATA, 0);
			DestroyWindow(detached.handle);
		}
		if (!inputMethodOn && IsWindow(window))
			ImmAssociateContextEx(window, nullptr, IACE_DEFAULT);
	}

	std::optional<std::intptr_t> Win32Platform::HandleMessage(HWND__* _window, unsigned int _message, std::uintptr_t _wParam, std::intptr_t _lParam)
	{
		const std::uint32_t downBefore = buttonsDown;
		const bool ownedBefore = mouseOwned;
		const std::optional<std::intptr_t> result = ReadMessage(_window, _message, _wParam, _lParam);
		if (result || !takesInput)
			return result;

		// 뗌은 그 버튼의 누름을 UI가 가져갔을 때만 가져간다. 아니면 앱에서 버튼이 눌린 채로 남는다.
		const auto ownsRelease = [&](MouseButton _button) { return ownedBefore && (downBefore & (1u << static_cast<int>(_button))) != 0; };
		bool taken = false;
		switch (_message)
		{
		case WM_MOUSEMOVE:
		case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
		case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
		case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK:
		case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK:
		case WM_XBUTTONDOWN: case WM_XBUTTONDBLCLK:
			taken = mouseOwned;
			break;
		case WM_LBUTTONUP: taken = ownsRelease(MouseButton::Left); break;
		case WM_RBUTTONUP: taken = ownsRelease(MouseButton::Right); break;
		case WM_MBUTTONUP: taken = ownsRelease(MouseButton::Middle); break;

		// 키를 떼는 것은 늘 앱에도 알린다. 글자를 입력하기 전부터 누르고 있던 키일 수 있다.
		case WM_KEYDOWN: case WM_SYSKEYDOWN:
		{
			const std::optional<Key> key = ToKey(_wParam);
			taken = key ? context.WantsKey(*key, GetModifiers()) : context.WantsTextInput();
			break;
		}
		case WM_CHAR:
			taken = context.WantsTextInput();
			break;
		}
		if (!taken)
			return std::nullopt;
		if (_message >= WM_MOUSEFIRST && _message <= WM_MOUSELAST)
			return 0;    // DefWindowProc은 제목 줄 위에서 오른쪽 버튼을 떼면 앱의 창의 시스템 메뉴를 띄운다
		return DefWindowProcW(_window, _message, _wParam, _lParam);    // Alt+F4 같은 것은 그대로 동작한다
	}

	std::optional<std::intptr_t> Win32Platform::ReadMessage(HWND__* _window, unsigned int _message, std::uintptr_t _wParam, std::intptr_t _lParam)
	{
		constexpr int Left = static_cast<int>(MouseButton::Left);
		constexpr int Right = static_cast<int>(MouseButton::Right);
		constexpr int Middle = static_cast<int>(MouseButton::Middle);
		const Vec2 position = GetPosition(_lParam);    // 마우스 메시지가 아니면 뜻이 없다
		window = _window;

		switch (_message)
		{
		case WM_MOUSEMOVE: OnMouseMove(_window, position.x, position.y); break;
		case WM_MOUSELEAVE: OnMouseLeave(_window); break;

		// CS_DBLCLKS가 있는 창은 두 번째 누름을 DBLCLK로 보낸다
		case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: OnButton(_window, Left, true, _wParam, position.x, position.y); break;
		case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: OnButton(_window, Right, true, _wParam, position.x, position.y); break;
		case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: OnButton(_window, Middle, true, _wParam, position.x, position.y); break;
		case WM_LBUTTONUP: OnButton(_window, Left, false, _wParam, position.x, position.y); break;
		case WM_RBUTTONUP: OnButton(_window, Right, false, _wParam, position.x, position.y); break;
		case WM_MBUTTONUP: OnButton(_window, Middle, false, _wParam, position.x, position.y); break;

		case WM_MOUSEWHEEL:
			context.AddMouseWheel(static_cast<float>(GET_WHEEL_DELTA_WPARAM(_wParam)) / WHEEL_DELTA);
			break;

		// 마우스가 움직일 때마다 온다. 화살표일 때는 앱이 정한 커서를 그대로 둔다.
		// 마우스를 가져갔을 때는 뒤에 있는 것이 정한 커서가 남지 않게 화살표도 직접 그린다.
		case WM_SETCURSOR:
			if (LOWORD(_lParam) != HTCLIENT || (context.GetMouseCursor() == MouseCursor::Arrow && !(takesInput && mouseOwned)))
				break;
			ApplyCursor(_window);
			return TRUE;

		// Alt와 함께 누른 키와 F10은 SYSKEY로 온다
		case WM_KEYDOWN: case WM_SYSKEYDOWN:
			if (const std::optional<Key> key = ToKey(_wParam))
				context.AddKey(*key, GetModifiers(), (_lParam & (1 << 30)) != 0);
			[[fallthrough]];
		case WM_SYSKEYUP:
			if (_wParam == VK_F10 && context.WantsKey(Key::F10))
				return 0;    // DefWindowProc에 넘기면 창의 시스템 메뉴가 키보드를 가져간다
			break;

		case WM_SYSCHAR:
			if (GetMenu(_window) == nullptr && _wParam != VK_SPACE)
				return 0;    // Alt+글자. DefWindowProc에 넘기면 없는 메뉴를 찾다가 소리를 낸다
			break;

		case WM_CHAR:
			OnCharacter(static_cast<wchar_t>(_wParam));
			break;

		// 조합 중인 글자는 InputText가 그린다. DefWindowProc에 넘기면 Windows도 작은 창에 그린다.
		case WM_IME_SETCONTEXT:
			if (!context.WantsTextInput())
				break;
			return DefWindowProcW(_window, _message, _wParam, _lParam & ~static_cast<LPARAM>(ISC_SHOWUICOMPOSITIONWINDOW));

		case WM_IME_STARTCOMPOSITION:
			if (!context.WantsTextInput())
				break;
			composing = true;
			composingId = context.GetFocusId();
			MoveCandidateWindow(_window);
			return 0;

		case WM_IME_COMPOSITION:
			if (!context.WantsTextInput())
				break;
			OnComposition(_window, _lParam);
			return 0;    // DefWindowProc에 넘기면 완성된 글자가 WM_CHAR로 한 번 더 온다

		case WM_IME_ENDCOMPOSITION:
			if (composing)
				context.AddComposition({}, 0);
			composing = false;
			break;

		case WM_SETFOCUS:
			context.AddWindowFocus(true);
			break;

		case WM_KILLFOCUS:
			context.AddWindowFocus(false);    // 밖으로 나간 창은 포커스를 받지 않으므로 다른 프로그램이나 앱의 다른 창으로 갔다
			EndComposition(_window, true);
			[[fallthrough]];
		case WM_CANCELMODE:
			if (buttonsDown != 0 && (!takesInput || mouseOwned) && GetCapture() == _window)
				ReleaseCapture();   // 바로 아래 WM_CAPTURECHANGED로 이어진다
			break;

		case WM_CAPTURECHANGED:
			// 우리가 놓은 것이면 buttonsDown이 이미 0이다. 남아 있으면 빼앗겼으므로 뗌이 오지 않는다.
			if (buttonsDown != 0 && reinterpret_cast<HWND>(_lParam) != _window)
			{
				buttonsDown = 0;
				context.AddMouseCancel();
				leaveWindow = nullptr;
				TrackLeave(_window);
			}
			break;
		}
		return std::nullopt;
	}

	void Win32Platform::UpdateScale(HWND__* _window)
	{
		if (const UINT dpi = GetDpiForWindow(_window); dpi != 0)
			context.SetScale(static_cast<float>(dpi) / USER_DEFAULT_SCREEN_DPI);
	}

	void Win32Platform::Update(HWND__* _window, bool _appWantsText)
	{
		window = _window;

		const InputState& input = context.GetInput();

		// 앱을 누르면 어느 버튼이든 키보드도 앱으로 간다
		if (takesInput && !mouseOwned && std::ranges::find(input.mousePressed, true) != input.mousePressed.end())
			context.SetFocus(InvalidWidgetId);

		// 마우스가 가만히 있어도 그 아래에서 창이 열리거나 닫힐 수 있다
		if (buttonsDown == 0)
			SetMouseOwned(input.mouseInside && context.WantsMouse());

		// 누르고 있거나 마우스가 가만히 있으면 WM_SETCURSOR가 오지 않으므로 바뀔 때 직접 바꾼다
		if (context.GetMouseCursor() != shownCursor)
		{
			shownCursor = context.GetMouseCursor();
			if (input.mouseInside && (!takesInput || mouseOwned))
				ApplyCursor(_window);
		}

		// 앱이 포커스를 옮겼으면 조합하던 글자가 다른 위젯에 들어가지 않게 버린다
		if (composing && !context.IsEditing(static_cast<WidgetId>(composingId)))
			EndComposition(_window, false);

		if (const bool wantsText = context.WantsTextInput() || _appWantsText; wantsText != inputMethodOn)
		{
			inputMethodOn = wantsText;
			ImmAssociateContextEx(_window, nullptr, inputMethodOn ? IACE_DEFAULT : 0);
		}

		UpdateScale(_window);    // 창이 배율이 다른 모니터로 갈 수 있다
		if (detaching)
		{
			UpdateDetachedWindows();
			UpdateDesktop();
		}
	}

	void Win32Platform::SetMouseOwned(bool _owned)
	{
		if (mouseOwned == _owned)
			return;
		mouseOwned = _owned;
		if (takesInput && _owned)
			ApplyCursor(window);    // 앱이 정한 커서가 남아 있다
	}

	// _window는 마우스가 있는 창이고, 위치는 언제나 앱의 창 기준이다
	void Win32Platform::OnMouseMove(HWND__* _window, float _x, float _y)
	{
		mouseWindow = _window;
		context.AddMousePosition({ _x, _y });
		TrackLeave(_window);
		if (buttonsDown == 0)
			SetMouseOwned(_window != window || context.WantsMouse({ _x, _y }));
	}

	void Win32Platform::OnMouseLeave(HWND__* _window)
	{
		if (leaveWindow == _window)
			leaveWindow = nullptr;
		if (buttonsDown != 0 || mouseWindow != _window)
			return;   // 끌고 있는 중에는 밖에서도 위치를 계속 받는다. 우리의 다른 창으로 옮겨 간 것도 나간 것이 아니다
		mouseWindow = nullptr;
		context.AddMouseLeave();
		SetMouseOwned(false);
	}

	void Win32Platform::OnButton(HWND__* _window, int _button, bool _down, std::uintptr_t _wParam, float _x, float _y)
	{
		const Vec2 position = { _x, _y };
		if (_down && buttonsDown == 0)
		{
			mouseWindow = _window;
			SetMouseOwned(_window != window || context.WantsMouse(position));
		}

		// 누른 곳으로 포커스가 옮겨 가기 전에 조합하던 글자를 원래 칸에 넣는다. 앱의 칸에서 조합하던 것도 그렇다.
		if (_down && composing)
			EndComposition(window, true);
		else if (_down && takesInput && mouseOwned)
			FinishInputMethod(window, true);

		context.AddMousePosition(position);
		context.AddMouseButton(static_cast<MouseButton>(_button), _down, { (_wParam & MK_CONTROL) != 0, (_wParam & MK_SHIFT) != 0, GetKeyState(VK_MENU) < 0 });

		const std::uint32_t before = buttonsDown;
		const std::uint32_t bit = 1u << _button;
		buttonsDown = _down ? (buttonsDown | bit) : (buttonsDown & ~bit);

		const bool captures = !takesInput || mouseOwned;
		if (before == 0 && buttonsDown != 0)
		{
			// 끄는 동안 OS 창이 생기거나 없어져도 끊기지 않도록 언제나 앱의 창이 붙잡는다
			if (captures)
				SetCapture(window);
		}
		else if (before != 0 && buttonsDown == 0)
		{
			if (captures && GetCapture() == window)
				ReleaseCapture();
			SetMouseOwned(context.WantsMouse(position));

			// 우리 창이 없는 곳에서 뗐으면 다시 요청하는 즉시 WM_MOUSELEAVE가 온다
			POINT screen = { std::lround(_x), std::lround(_y) };
			ClientToScreen(window, &screen);
			const HWND under = WindowFromPoint(screen);
			mouseWindow = IsDetached(under) ? under : window;
			leaveWindow = nullptr;
			TrackLeave(mouseWindow);
		}
	}

	void Win32Platform::ApplyCursor(HWND__* _window) const
	{
		LPCWSTR name = nullptr;
		switch (context.GetMouseCursor())
		{
		case MouseCursor::Arrow: break;
		case MouseCursor::Text: name = IDC_IBEAM; break;
		case MouseCursor::ResizeHorizontal: name = IDC_SIZEWE; break;
		case MouseCursor::ResizeVertical: name = IDC_SIZENS; break;
		case MouseCursor::ResizeDiagonalDown: name = IDC_SIZENWSE; break;
		case MouseCursor::ResizeDiagonalUp: name = IDC_SIZENESW; break;
		}
		SetCursor(name != nullptr ? LoadCursorW(nullptr, name) : reinterpret_cast<HCURSOR>(GetClassLongPtrW(_window, GCLP_HCURSOR)));
	}

	void Win32Platform::TrackLeave(HWND__* _window)
	{
		if (leaveWindow == _window)
			return;

		TRACKMOUSEEVENT track = {};
		track.cbSize = sizeof(track);
		track.dwFlags = TME_LEAVE;
		track.hwndTrack = _window;
		leaveWindow = TrackMouseEvent(&track) != FALSE ? _window : nullptr;
	}

	// ---------------------------------------------------------------- 앱의 창 밖으로 나간 창

	bool Win32Platform::IsDetached(HWND__* _window) const
	{
		return _window != nullptr && std::ranges::find(detachedWindows, _window, &Win32DetachedWindow::handle) != detachedWindows.end();
	}

	void Win32Platform::SetRevealed(HWND__* _window, bool _revealed)
	{
		// 창은 떠 있는 채로 화면에만 보이지 않는다. ShowWindow와 달리 창을 만든 스레드를 기다리지 않는다.
		const BOOL cloaked = !_revealed;
		DwmSetWindowAttribute(_window, DWMWA_CLOAK, &cloaked, sizeof(cloaked));
	}

	std::intptr_t __stdcall Win32Platform::DetachedWindowProc(HWND__* _window, unsigned int _message, std::uintptr_t _wParam, std::intptr_t _lParam)
	{
		auto* platform = reinterpret_cast<Win32Platform*>(GetWindowLongPtrW(_window, GWLP_USERDATA));
		return platform != nullptr ? platform->HandleDetachedMessage(_window, _message, _wParam, _lParam) : DefWindowProcW(_window, _message, _wParam, _lParam);
	}

	std::intptr_t Win32Platform::HandleDetachedMessage(HWND__* _window, unsigned int _message, std::uintptr_t _wParam, std::intptr_t _lParam)
	{
		const auto button = [&](MouseButton _button, bool _down)
		{
			POINT point = { GET_X_LPARAM(_lParam), GET_Y_LPARAM(_lParam) };
			MapWindowPoints(_window, window, &point, 1);
			OnButton(_window, static_cast<int>(_button), _down, _wParam, static_cast<float>(point.x), static_cast<float>(point.y));
			return 0;
		};

		switch (_message)
		{
		case WM_NCHITTEST:
		{
			const auto found = std::ranges::find(detachedWindows, _window, &Win32DetachedWindow::handle);
			return found != detachedWindows.end() && !detachedStates[static_cast<std::size_t>(found - detachedWindows.begin())].takesMouse ? HTTRANSPARENT : HTCLIENT;
		}

		// 키보드와 한글 입력기는 앱의 창 하나에서만 받는다. 다른 프로그램을 쓰다가 눌렀으면 앱의 창을 앞으로 가져온다.
		case WM_MOUSEACTIVATE:
			if (GetForegroundWindow() != window && IsWindowEnabled(window))
				SetForegroundWindow(window);
			return MA_NOACTIVATE;

		case WM_MOUSEMOVE:
		{
			POINT point = { GET_X_LPARAM(_lParam), GET_Y_LPARAM(_lParam) };
			MapWindowPoints(_window, window, &point, 1);
			OnMouseMove(_window, static_cast<float>(point.x), static_cast<float>(point.y));
			return 0;
		}
		case WM_MOUSELEAVE: OnMouseLeave(_window); return 0;
		case WM_LBUTTONDOWN: return button(MouseButton::Left, true);
		case WM_RBUTTONDOWN: return button(MouseButton::Right, true);
		case WM_MBUTTONDOWN: return button(MouseButton::Middle, true);
		case WM_LBUTTONUP: return button(MouseButton::Left, false);
		case WM_RBUTTONUP: return button(MouseButton::Right, false);
		case WM_MBUTTONUP: return button(MouseButton::Middle, false);

		case WM_MOUSEWHEEL:
			context.AddMouseWheel(static_cast<float>(GET_WHEEL_DELTA_WPARAM(_wParam)) / WHEEL_DELTA);
			return 0;

		case WM_SETCURSOR:
			ApplyCursor(window);
			return TRUE;

		case WM_CLOSE:         // 닫는 것은 위젯이 정한다
		case WM_DPICHANGED:    // 크기는 언제나 픽셀로 정한다
			return 0;
		case WM_ERASEBKGND:
			return 1;
		}
		return DefWindowProcW(_window, _message, _wParam, _lParam);
	}

	std::size_t Win32Platform::CreateDetachedWindow()
	{
		constexpr const wchar_t* ClassName = L"ReverieGUI.DetachedWindow";
		static const ATOM windowClass = []
		{
			WNDCLASSEXW desc = {};
			desc.cbSize = sizeof(desc);
			desc.style = CS_OWNDC;    // OpenGL로 그리려면 필요하다
			desc.lpfnWndProc = DetachedWindowProc;
			desc.hInstance = GetModuleHandleW(nullptr);
			desc.lpszClassName = ClassName;
			return RegisterClassExW(&desc);
		}();
		if (windowClass == 0)
			return detachedWindows.size();

		const HWND created = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, ClassName, L"", WS_POPUP, 0, 0, 1, 1, window, nullptr, GetModuleHandleW(nullptr), nullptr);
		if (created == nullptr)
			return detachedWindows.size();
		SetWindowLongPtrW(created, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
		detachedWindows.push_back({ .handle = created });
		detachedStates.emplace_back();
		return detachedWindows.size() - 1;
	}

	void Win32Platform::ShowDetachedWindow(std::size_t _index, const DetachedWindow& _content)
	{
		const HWND handle = detachedWindows[_index].handle;
		DetachedState& state = detachedStates[_index];
		detachedWindows[_index].content = &_content;
		state.id = _content.id;
		state.takesMouse = _content.takesMouse;
		state.idleFrames = 0;

		const int x = desktopX + static_cast<int>(_content.rect.x);
		const int y = desktopY + static_cast<int>(_content.rect.y);
		const int width = static_cast<int>(_content.rect.w);
		const int height = static_cast<int>(_content.rect.h);
		if (state.x != x || state.y != y || state.width != width || state.height != height)
		{
			state.x = x;
			state.y = y;
			state.width = width;
			state.height = height;
			SetWindowPos(handle, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
		}
		if (!state.visible)
		{
			state.visible = true;
			SetRevealed(handle, false);
			ShowWindow(handle, SW_SHOWNA);
		}
	}

	void Win32Platform::UpdateDetachedWindows()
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
		std::vector<HWND> order;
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
			order.push_back(detachedWindows[slot].handle);
		}

		for (std::size_t slot = 0; slot < detachedWindows.size(); ++slot)
		{
			DetachedState& state = detachedStates[slot];
			if (detachedWindows[slot].content != nullptr || !state.visible || ++state.idleFrames < HideDelay)
				continue;
			state.visible = false;
			ShowWindow(detachedWindows[slot].handle, SW_HIDE);
		}

		// 맨 앞의 것부터 차례로 그 바로 뒤에 놓는다
		if (order != detachedOrder)
		{
			detachedOrder = order;
			HWND front = HWND_TOP;
			for (auto handle = order.rbegin(); handle != order.rend(); ++handle)
			{
				SetWindowPos(*handle, front, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
				front = *handle;
			}
		}
	}

	void Win32Platform::UpdateDesktop()
	{
		if (IsIconic(window))
			return;    // 최소화된 창은 화면 밖 먼 곳에 있다. 딸린 창도 Windows가 함께 숨긴다

		POINT origin = {};
		ClientToScreen(window, &origin);
		desktopX = origin.x;
		desktopY = origin.y;

		std::vector<Rect> screens;
		EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR _monitor, HDC, LPRECT, LPARAM _result) -> BOOL
		{
			MONITORINFO info = {};
			info.cbSize = sizeof(info);
			if (GetMonitorInfoW(_monitor, &info))
			{
				const RECT& area = info.rcWork;
				reinterpret_cast<std::vector<Rect>*>(_result)->push_back({ static_cast<float>(area.left), static_cast<float>(area.top),
					static_cast<float>(area.right - area.left), static_cast<float>(area.bottom - area.top) });
			}
			return TRUE;
		}, reinterpret_cast<LPARAM>(&screens));
		context.SetDesktop({ static_cast<float>(origin.x), static_cast<float>(origin.y) }, screens);
	}

	// ---------------------------------------------------------------- 글자와 한글 조합

	void Win32Platform::OnCharacter(wchar_t _unit)
	{
		if (IS_HIGH_SURROGATE(_unit))
		{
			highSurrogate = _unit;
			return;
		}
		if (!IS_LOW_SURROGATE(_unit))
			context.AddCharacter(_unit);
		else if (highSurrogate != 0)
			context.AddCharacter(0x10000 + ((static_cast<char32_t>(highSurrogate) - HIGH_SURROGATE_START) << 10) + (_unit - LOW_SURROGATE_START));
		highSurrogate = 0;
	}

	void Win32Platform::OnComposition(HWND__* _window, std::intptr_t _lParam)
	{
		const InputMethod method(_window);

		// "한" 다음에 "글"을 치기 시작하면 완성된 "한"과 조합 중인 "ㄱ"이 한 메시지로 온다
		if ((_lParam & GCS_RESULTSTR) != 0)
		{
			for (const wchar_t unit : method.GetString(GCS_RESULTSTR))
				OnCharacter(unit);
		}

		const std::wstring text = (_lParam & (GCS_COMPSTR | GCS_CURSORPOS)) != 0 ? method.GetString(GCS_COMPSTR) : std::wstring();
		std::size_t cursor = text.size();
		if (PRIMARYLANGID(LOWORD(GetKeyboardLayout(0))) != LANG_KOREAN)    // 한글은 커서가 늘 조합하는 글자 뒤에 있다
		{
			const LONG position = method.handle != nullptr ? ImmGetCompositionStringW(method.handle, GCS_CURSORPOS, nullptr, 0) : -1;
			if (position >= 0 && static_cast<std::size_t>(position) < cursor)
				cursor = static_cast<std::size_t>(position);
		}
		context.AddComposition(ToUtf8(text), ToUtf8(std::wstring_view(text).substr(0, cursor)).size());
		MoveCandidateWindow(_window);
	}

	void Win32Platform::EndComposition(HWND__* _window, bool _keepText)
	{
		if (!composing)
			return;

		// 남길 글자는 이 함수가 끝나기 전에 WM_IME_COMPOSITION으로 돌아온다
		FinishInputMethod(_window, _keepText);
		if (composing)
			context.AddComposition({}, 0);
		composing = false;
	}

	void Win32Platform::MoveCandidateWindow(HWND__* _window)
	{
		const InputMethod method(_window);
		if (method.handle == nullptr)
			return;

		const Rect caret = context.GetCaretRect();
		const POINT position = { static_cast<LONG>(caret.x), static_cast<LONG>(caret.y) };

		COMPOSITIONFORM composition = {};
		composition.dwStyle = CFS_POINT;
		composition.ptCurrentPos = position;
		ImmSetCompositionWindow(method.handle, &composition);

		CANDIDATEFORM candidate = {};
		candidate.dwStyle = CFS_EXCLUDE;    // 글자를 가리지 않는다
		candidate.ptCurrentPos = position;
		candidate.rcArea = { position.x, position.y, static_cast<LONG>(caret.Right()), static_cast<LONG>(caret.Bottom()) };
		ImmSetCandidateWindow(method.handle, &candidate);
	}
}
