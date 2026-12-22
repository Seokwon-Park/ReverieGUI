#include "ReverieWin32.h"

#include <cstring>
#include <cwchar>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <Windows.h>
#include <windowsx.h>
#include <imm.h>

#include "ReverieGUI/Context.h"
#include "ReverieGUI/Utf8.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "imm32.lib")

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
			switch (_virtualKey)
			{
			case VK_LEFT: return Key::Left;
			case VK_RIGHT: return Key::Right;
			case VK_UP: return Key::Up;
			case VK_DOWN: return Key::Down;
			case VK_HOME: return Key::Home;
			case VK_END: return Key::End;
			case VK_BACK: return Key::Backspace;
			case VK_DELETE: return Key::Delete;
			case VK_RETURN: return Key::Enter;
			case VK_ESCAPE: return Key::Escape;
			case VK_TAB: return Key::Tab;
			case 'A': return Key::A;
			case 'C': return Key::C;
			case 'V': return Key::V;
			case 'X': return Key::X;
			case 'Y': return Key::Y;
			case 'Z': return Key::Z;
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
	}

	Win32Platform::Win32Platform(Context& _context)
		: context(_context)
	{
		context.SetClipboard({ [this] { return ReadClipboard(window); }, [this](std::string_view _text) { WriteClipboard(window, _text); } });
	}

	Win32Platform::~Win32Platform()
	{
		context.SetClipboard({});
		if (!inputMethodOn && IsWindow(window))
			ImmAssociateContextEx(window, nullptr, IACE_DEFAULT);
	}

	std::optional<std::intptr_t> Win32Platform::HandleMessage(HWND__* _window, unsigned int _message, std::uintptr_t _wParam, std::intptr_t _lParam)
	{
		constexpr int Left = static_cast<int>(MouseButton::Left);
		constexpr int Right = static_cast<int>(MouseButton::Right);
		constexpr int Middle = static_cast<int>(MouseButton::Middle);
		window = _window;

		switch (_message)
		{
		case WM_MOUSEMOVE:
			context.AddMousePosition(GetPosition(_lParam));
			TrackLeave(_window);
			break;

		case WM_MOUSELEAVE:
			trackingLeave = false;
			if (buttonsDown == 0)   // 끌고 있는 중에는 밖에서도 위치를 계속 받는다
				context.AddMouseLeave();
			break;

		// CS_DBLCLKS가 있는 창은 두 번째 누름을 DBLCLK로 보낸다
		case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: OnButton(_window, Left, true, _wParam, _lParam); break;
		case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: OnButton(_window, Right, true, _wParam, _lParam); break;
		case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: OnButton(_window, Middle, true, _wParam, _lParam); break;
		case WM_LBUTTONUP: OnButton(_window, Left, false, _wParam, _lParam); break;
		case WM_RBUTTONUP: OnButton(_window, Right, false, _wParam, _lParam); break;
		case WM_MBUTTONUP: OnButton(_window, Middle, false, _wParam, _lParam); break;

		case WM_MOUSEWHEEL:
			context.AddMouseWheel(static_cast<float>(GET_WHEEL_DELTA_WPARAM(_wParam)) / WHEEL_DELTA);
			break;

		// 마우스가 움직일 때마다 온다. 화살표일 때는 앱이 정한 커서를 그대로 둔다.
		case WM_SETCURSOR:
			if (LOWORD(_lParam) != HTCLIENT || context.GetMouseCursor() == MouseCursor::Arrow)
				break;
			ApplyCursor(_window);
			return TRUE;

		case WM_KEYDOWN:
			if (const std::optional<Key> key = ToKey(_wParam))
				context.AddKey(*key, GetModifiers());
			break;

		case WM_CHAR:
			OnCharacter(static_cast<wchar_t>(_wParam));
			break;

		// 조합 중인 글자는 InputText가 그린다. DefWindowProc에 넘기면 Windows도 작은 창에 그린다.
		case WM_IME_SETCONTEXT:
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
			context.AddWindowFocus(false);
			EndComposition(_window, true);
			[[fallthrough]];
		case WM_CANCELMODE:
			if (buttonsDown != 0 && GetCapture() == _window)
				ReleaseCapture();   // 바로 아래 WM_CAPTURECHANGED로 이어진다
			break;

		case WM_CAPTURECHANGED:
			// 우리가 놓은 것이면 buttonsDown이 이미 0이다. 남아 있으면 빼앗겼으므로 뗌이 오지 않는다.
			if (buttonsDown != 0 && reinterpret_cast<HWND>(_lParam) != _window)
			{
				buttonsDown = 0;
				context.AddMouseCancel();
				trackingLeave = false;
				TrackLeave(_window);
			}
			break;
		}
		return std::nullopt;
	}

	void Win32Platform::Update(HWND__* _window)
	{
		window = _window;

		// 누르고 있거나 마우스가 가만히 있으면 WM_SETCURSOR가 오지 않으므로 바뀔 때 직접 바꾼다
		if (context.GetMouseCursor() != shownCursor)
		{
			shownCursor = context.GetMouseCursor();
			if (context.GetInput().mouseInside)
				ApplyCursor(_window);
		}

		// 앱이 포커스를 옮겼으면 조합하던 글자가 다른 위젯에 들어가지 않게 버린다
		if (composing && context.GetFocusId() != composingId)
			EndComposition(_window, false);

		if (context.WantsTextInput() != inputMethodOn)
		{
			inputMethodOn = context.WantsTextInput();
			ImmAssociateContextEx(_window, nullptr, inputMethodOn ? IACE_DEFAULT : 0);
		}
	}

	void Win32Platform::OnButton(HWND__* _window, int _button, bool _down, std::uintptr_t _wParam, std::intptr_t _lParam)
	{
		// 누른 곳으로 포커스가 옮겨 가기 전에 조합하던 글자를 원래 칸에 넣는다
		if (_down)
			EndComposition(_window, true);

		context.AddMousePosition(GetPosition(_lParam));
		context.AddMouseButton(static_cast<MouseButton>(_button), _down, { (_wParam & MK_CONTROL) != 0, (_wParam & MK_SHIFT) != 0, GetKeyState(VK_MENU) < 0 });

		const std::uint32_t before = buttonsDown;
		const std::uint32_t bit = 1u << _button;
		buttonsDown = _down ? (buttonsDown | bit) : (buttonsDown & ~bit);

		if (before == 0 && buttonsDown != 0)
		{
			SetCapture(_window);
		}
		else if (before != 0 && buttonsDown == 0)
		{
			if (GetCapture() == _window)
				ReleaseCapture();

			// 창 밖에서 뗐으면 다시 요청하는 즉시 WM_MOUSELEAVE가 온다
			trackingLeave = false;
			TrackLeave(_window);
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
		if (trackingLeave)
			return;

		TRACKMOUSEEVENT track = {};
		track.cbSize = sizeof(track);
		track.dwFlags = TME_LEAVE;
		track.hwndTrack = _window;
		trackingLeave = TrackMouseEvent(&track) != FALSE;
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
		if (const InputMethod method(_window); method.handle != nullptr)
			ImmNotifyIME(method.handle, NI_COMPOSITIONSTR, _keepText ? CPS_COMPLETE : CPS_CANCEL, 0);
		if (composing)
			context.AddComposition({}, 0);
		composing = false;
	}

	void Win32Platform::MoveCandidateWindow(HWND__* _window)
	{
		const InputMethod method(_window);
		if (method.handle == nullptr)
			return;

		const Rect& caret = context.GetCaretRect();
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
