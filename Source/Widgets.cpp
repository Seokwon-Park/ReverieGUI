#include "ReverieGUI/Widgets.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <optional>
#include <system_error>
#include <utility>
#include <variant>

#include "ReverieGUI/Context.h"
#include "ReverieGUI/Core.h"
#include "LayoutTree.h"
#include "TextEditor.h"
#include "WidgetStyle.h"

namespace Reverie
{
	namespace
	{
		constexpr int   MaxDecimals = 9;       // float로 뜻이 있는 자릿수
		constexpr float HandleMargin = 3.0f;    // 슬라이더 손잡이의 양옆으로 이만큼은 더 잡힌다

		// 홈을 따라 움직이는 손잡이. _id는 홈의 ID이고 _ratio는 지금 손잡이의 위치(0~1)다.
		// 이번 프레임에 옮겼으면 새 위치를 돌려준다. ButtonBehavior를 먼저 불러야 한다.
		std::optional<double> DragHandle(Context& _context, WidgetId _id, Direction _direction, float _handleLength, float _ratio)
		{
			// held가 아니라 active로 본다. 움직임과 뗌이 한 프레임에 오면 held는 이미 false다.
			const std::optional<LayoutRect> last = _context.GetLayoutRect(_id);
			if (!last || _context.GetActiveId() != _id)
				return std::nullopt;

			const InputState& input = _context.GetInput();
			const bool isRow = _direction == Direction::Row;
			const float travel = (isRow ? last->rect.w : last->rect.h) - _handleLength;
			const float mouse = (isRow ? input.mousePosition.x - last->rect.x : input.mousePosition.y - last->rect.y) - _handleLength * 0.5f;    // 손잡이 가운데 기준
			double& grabOffset = _context.GetActiveValue();

			bool moves = (isRow ? input.mouseDelta.x : input.mouseDelta.y) != 0.0f;
			if (input.IsPressed(MouseButton::Left))
			{
				// 손잡이의 가장자리를 잡아도 손잡이가 튀지 않도록 잡은 위치를 기억한다
				const float offset = mouse - _ratio * travel;
				if (std::abs(offset) <= _handleLength * 0.5f)
					grabOffset = offset;
				else
					moves = true;
			}
			return moves && travel > 0.0f ? std::optional(std::clamp((mouse - grabOffset) / travel, 0.0, 1.0)) : std::nullopt;
		}

		// 사용자가 바꾼 값을 보이는 자릿수와 범위에 맞춘다
		float ToFieldValue(double _value, float _min, float _max, int _decimals)
		{
			const double scale = std::pow(10.0, _decimals);
			return static_cast<float>(std::clamp(std::round(_value * scale) / scale, static_cast<double>(_min), static_cast<double>(_max)));
		}

		bool SetFieldValue(float& _value, double _next, float _min, float _max, int _decimals)
		{
			const float next = ToFieldValue(_next, _min, _max, _decimals);
			const bool changed = next != _value;
			_value = next;
			return changed;
		}

		// 포커스가 있는 숫자 칸에서 왼쪽 키를 누르면 -1, 오른쪽 키를 누르면 1. Shift와 함께 누르면 열 배다.
		double TakeSteps(Context& _context, WidgetId _id)
		{
			for (const auto& [key, step] : { std::pair{ Key::Left, -1.0 }, std::pair{ Key::Right, 1.0 } })
			{
				if (const std::optional<KeyModifiers> modifiers = _context.TakeKey(_id, key))
					return modifiers->shift ? step * 10.0 : step;
			}
			return 0.0;
		}

		// 화면에 보일 숫자. 메모리를 잡지 않고, 로캘과 상관없이 소수점은 항상 '.'이다.
		class NumberText
		{
		public:
			NumberText(float _value, int _decimals)
			{
				const std::to_chars_result result = std::to_chars(buffer, buffer + sizeof(buffer), _value, std::chars_format::fixed, std::clamp(_decimals, 0, MaxDecimals));
				text = { buffer, static_cast<std::size_t>(result.ptr - buffer) };
				if (text.starts_with('-') && text.find_first_not_of("-0.") == std::string_view::npos)
					text.remove_prefix(1);    // "-0.00"
			}
			NumberText(const NumberText&) = delete;
			NumberText& operator=(const NumberText&) = delete;

			[[nodiscard]] std::string_view Get() const { return text; }

		private:
			char             buffer[64];    // float의 최댓값은 39자리
			std::string_view text;
		};

		constexpr double CaretBlinkTime = 0.53;    // 켜져 있는 시간이자 꺼져 있는 시간

		// 앱이 넣은 줄바꿈 때문에 한 줄 칸의 모양이 깨지지 않게 한다. 바이트 위치는 그대로다.
		std::string ToVisibleLine(std::string_view _text)
		{
			std::string result(_text);
			std::replace_if(result.begin(), result.end(), [](char _byte) { return static_cast<unsigned char>(_byte) < 0x20; }, ' ');
			return result;
		}

		// 이번 프레임의 키와 글자를 순서대로 적용한다
		InputTextResult EditText(Context& _context, TextEditor& _editor, std::string& _text, std::size_t _maxLength)
		{
			using Step = TextEditor::Step;
			InputTextResult result;

			for (const KeyboardEvent& event : _context.GetInput().keyboard)
			{
				if (const auto* character = std::get_if<CharacterEvent>(&event))
				{
					result.changed |= _editor.Type(_text, character->codepoint, _maxLength);
					continue;
				}

				const auto& [key, modifiers, repeated] = std::get<KeyEvent>(event);
				if (modifiers.alt)
					continue;
				const bool shift = modifiers.shift;
				const Step step = modifiers.ctrl ? Step::Word : Step::Character;

				switch (key)
				{
				case Key::Left:  _editor.Move(_text, false, step, shift); break;
				case Key::Right: _editor.Move(_text, true, step, shift); break;
				case Key::Up:
				case Key::Home:  _editor.Move(_text, false, Step::All, shift); break;
				case Key::Down:
				case Key::End:   _editor.Move(_text, true, Step::All, shift); break;

				case Key::Backspace: result.changed |= _editor.Delete(_text, false, step); break;
				case Key::Delete:    result.changed |= _editor.Delete(_text, true, step); break;

				case Key::Enter:
					result.submitted = true;
					_context.EndTextInput();
					return result;
				case Key::Escape:
					result.changed = _text != _editor.GetOriginal();
					_text = _editor.GetOriginal();
					_context.EndTextInput();
					return result;
				case Key::Tab:
					break;    // Context가 포커스를 옮긴다

				default:
					if (!modifiers.ctrl)
						break;
					if (key == Key::A)
						_editor.SelectAll(_text);
					if ((key == Key::C || key == Key::X) && _editor.HasSelection())
					{
						const auto [begin, end] = _editor.GetSelection();
						_context.SetClipboardText(std::string_view(_text).substr(begin, end - begin));
						if (key == Key::X)
							result.changed |= _editor.DeleteSelection(_text);
					}
					if (key == Key::V)
						result.changed |= _editor.Paste(_text, _context.GetClipboardText(), _maxLength);
					if (key == Key::Z && !shift)
						result.changed |= _editor.Undo(_text);
					if (key == Key::Y || (key == Key::Z && shift))
						result.changed |= _editor.Redo(_text);
					break;
				}
			}
			return result;
		}

		// 편집 중인 칸을 그리는 데 필요한 것. 그릴 때는 편집 상태가 이미 다른 위젯의 것일 수 있어서 복사해 둔다.
		struct EditView
		{
			std::string text;                       // 조합 중인 글자까지 포함한다
			float       selection[2] = {};          // 왼쪽과 오른쪽 끝
			float       composition[2] = {};
			float       caret = 0.0f;
			float       caretWidth = 1.0f;          // 조합 중인 글자의 밑줄도 이 두께다
			float       width = 0.0f;
			float       scroll = 0.0f;
			bool        caretVisible = false;
		};

		EditView BuildEditView(Context& _context, TextEditor& _editor, const std::string& _text, float _visibleWidth)
		{
			const InputState& input = _context.GetInput();
			Font* font = _context.GetDefaultFont();
			const std::size_t cursor = _editor.GetCursor();
			const auto [selectionBegin, selectionEnd] = _editor.GetSelection();

			EditView view;
			view.caretWidth = _context.GetPixelGrid().SnapLength(view.caretWidth);
			view.text = _text;
			view.text.insert(cursor, input.composition);
			view.text = ToVisibleLine(view.text);
			const auto offsetOf = [&](std::size_t _index) { return GetTextOffset(font, view.text, _index); };

			if (_editor.HasSelection())
			{
				view.selection[0] = offsetOf(selectionBegin);
				view.selection[1] = offsetOf(selectionEnd);
			}
			if (!input.composition.empty())
			{
				view.composition[0] = offsetOf(cursor);
				view.composition[1] = offsetOf(cursor + input.composition.size());
				_editor.idleTime = 0.0;
			}
			view.caret = offsetOf(cursor + input.compositionCursor);
			view.width = offsetOf(view.text.size()) + view.caretWidth;

			// 커서가 보일 만큼만 민다. 글자를 지워 오른쪽이 비면 다시 당긴다.
			_editor.scroll = std::clamp(_editor.scroll, view.caret + view.caretWidth - _visibleWidth, std::max(view.caret, view.caret + view.caretWidth - _visibleWidth));
			_editor.scroll = std::clamp(_editor.scroll, 0.0f, std::max(0.0f, view.width - _visibleWidth));
			view.scroll = _editor.scroll;

			view.caretVisible = input.windowFocused && std::fmod(_editor.idleTime, CaretBlinkTime * 2.0) < CaretBlinkTime;
			_editor.idleTime += _context.GetDeltaTime();
			return view;
		}

		void DrawEditView(DrawList& _draw, const Rect& _rect, const EditView& _view, Font* _font, const Theme& _theme)
		{
			const float left = _rect.x - _view.scroll;
			const bool overflows = _view.width > _rect.w;
			if (overflows)
				_draw.PushClipRect(_rect);
			if (_view.selection[1] > _view.selection[0])
				_draw.AddRectFilled({ left + _view.selection[0], _rect.y, _view.selection[1] - _view.selection[0], _rect.h }, _theme.selection);
			if (_font != nullptr)
				_draw.AddText(*_font, { left, _rect.y }, _theme.text, _view.text);
			if (_view.composition[1] > _view.composition[0])
				_draw.AddRectFilled({ left + _view.composition[0], _rect.Bottom() - _view.caretWidth, _view.composition[1] - _view.composition[0], _view.caretWidth }, _theme.text);
			if (_view.caretVisible)
				_draw.AddRectFilled({ left + _view.caret, _rect.y, _view.caretWidth, _rect.h }, _theme.text);
			if (overflows)
				_draw.PopClipRect();
		}

		// 칸 안에서 글자가 놓이는 곳. 지난 프레임의 위치다.
		Rect GetTextRect(const Context& _context, WidgetId _id)
		{
			const std::optional<LayoutRect> last = _context.GetLayoutRect(_id);
			if (!last)
				return {};
			const float x = _context.GetPixelGrid().SnapLength(_context.GetTheme().paddingX);
			const float y = _context.GetPixelGrid().SnapLength(_context.GetTheme().paddingY);
			return { last->rect.x + x, last->rect.y + y, std::max(0.0f, last->rect.w - x * 2.0f), std::max(0.0f, last->rect.h - y * 2.0f) };
		}

		// 포커스가 있는 칸의 한 프레임. 편집을 막 시작했으면 전체를 선택한다.
		// _pressed면 이번 프레임에 누른 곳으로 커서를 옮긴다.
		InputTextResult UpdateEditing(Context& _context, WidgetId _id, std::string& _text, std::size_t _maxLength, bool _pressed)
		{
			const InputState& input = _context.GetInput();
			TextEditor& editor = _context.GetTextEditor();
			const bool wasEditing = editor.GetId() == _id;
			if (wasEditing)
				editor.Sync(_text);
			else
				editor.Begin(_id, _text);

			const bool selecting = _context.GetActiveId() == _id && input.mouseDelta.x != 0.0f && input.mouseClickCount == 1;
			if (_pressed || selecting)
			{
				const float x = input.mousePosition.x - GetTextRect(_context, _id).x + editor.scroll;
				const std::size_t index = FindTextIndex(_context.GetDefaultFont(), ToVisibleLine(_text), x);
				if (_pressed && input.mouseClickCount == 2)
					editor.SelectWord(_text, index);
				else if (_pressed && input.mouseClickCount > 2)
					editor.SelectAll(_text);
				else
					editor.MoveTo(index, !_pressed || (wasEditing && input.mouseModifiers.shift));
			}

			InputTextResult result = EditText(_context, editor, _text, _maxLength);
			if (!input.composition.empty() && _context.IsEditing(_id))
				result.changed |= editor.DeleteSelection(_text);    // 조합하는 글자가 선택을 대신한다
			return result;
		}

		// 지금 열린 상자에 편집 중인 글자, 선택, 커서를 그린다
		void AddEditingText(Context& _context, WidgetId _id, const std::string& _text)
		{
			const Rect rect = GetTextRect(_context, _id);
			EditView view = BuildEditView(_context, _context.GetTextEditor(), _text, rect.w);
			_context.SetCaretRect({ rect.x + view.caret - view.scroll, rect.y, view.caretWidth, rect.h });
			_context.SetBoxDrawing([view = std::move(view), font = _context.GetDefaultFont(), theme = _context.GetTheme()](DrawList& _draw, const Rect& _rect)
			{
				DrawEditView(_draw, _rect, view, font, theme);
			});
		}

		// 전체가 숫자 하나일 때만 값이 있다. 앞뒤 공백과 '+'는 괜찮다.
		std::optional<double> ParseNumber(std::string_view _text)
		{
			while (_text.starts_with(' '))
				_text.remove_prefix(1);
			while (_text.ends_with(' '))
				_text.remove_suffix(1);
			if (_text.starts_with('+') && !_text.starts_with("+-"))
				_text.remove_prefix(1);

			double number = 0.0;
			const std::from_chars_result result = std::from_chars(_text.data(), _text.data() + _text.size(), number);
			const bool isWhole = result.ec == std::errc() && result.ptr == _text.data() + _text.size();
			return isWhole && std::isfinite(number) ? std::optional(number) : std::nullopt;    // "inf"와 "nan"도 읽히므로 거른다
		}

		void DrawLabel(DrawList& _draw, Font& _font, const Theme& _theme, std::string_view _text, const Rect& _rect)
		{
			if (_text.empty())
				return;

			// 클립을 걸면 드로우 콜이 나뉘므로 글자가 넘칠 때만 건다
			const Vec2 size = _font.MeasureText(_text);
			const Rect inner = { _rect.x + _theme.paddingX, _rect.y, std::max(0.0f, _rect.w - _theme.paddingX * 2.0f), _rect.h };
			const bool overflows = size.x > inner.w || size.y > inner.h;
			const float x = inner.x + std::max(0.0f, (inner.w - size.x) * 0.5f);
			const float y = inner.y + (inner.h - size.y) * 0.5f;

			if (overflows)
				_draw.PushClipRect(inner);
			_draw.AddText(_font, { x, y }, _theme.text, _text);
			if (overflows)
				_draw.PopClipRect();
		}
	}

	// ---------------------------------------------------------------- 레이아웃 안에서 쓰는 것

	BoxScope::BoxScope(Context& _context, const BoxDesc& _desc, WidgetId _id)
		: context(_context)
	{
		context.OpenBox(_desc, _id);
	}

	BoxScope::~BoxScope()
	{
		context.CloseBox();
	}

	ThemeScope::ThemeScope(Context& _context)
		: context(_context)
		, before(_context.GetTheme())
	{
	}

	ThemeScope::ThemeScope(Context& _context, const Theme& _theme)
		: ThemeScope(_context)
	{
		context.GetTheme() = _theme;
	}

	ThemeScope::~ThemeScope()
	{
		context.GetTheme() = before;
	}

	Theme* ThemeScope::operator->() const
	{
		return &context.GetTheme();
	}

	DisabledScope::DisabledScope(Context& _context, bool _disabled)
		: context(_context)
		, before(_context.IsDisabled())
	{
		context.SetDisabled(before || _disabled);
	}

	DisabledScope::~DisabledScope()
	{
		context.SetDisabled(before);
	}

	ScrollScope::ScrollScope(Context& _context, std::string_view _name, const ScrollDesc& _desc)
		: context(_context)
		, id(_context.GetId(_name))
		, barId(HashId("##Scrollbar", id))
		, stickToEnd(_desc.stickToEnd)
		, barInset(_desc.style.rounding * 0.5f)
		, hasHeader(_desc.header.build != nullptr)
		, outer(_context.scrollScope)
	{
		// 바깥 상자 안에 [내용 | 스크롤바]를 놓는다. 밀려 올라간 내용이 테두리를 덮지 않게 그만큼 띄운다.
		BoxStyle style = _desc.style;
		style.clip = false;
		context.OpenBox(
		{
			.width = _desc.width,
			.height = _desc.height,
			.padding = Padding::All(style.border.A() != 0 ? style.borderThickness : 0.0f),
			.style = style,
		});
		if (hasHeader)
		{
			headerHeight = context.GetPixelGrid().SnapLength(_desc.header.height);
			headerColor = _desc.header.background;
			context.OpenBox({ .width = Size::Grow(), .height = Size::Grow(), .direction = Direction::Column, .style = { .clip = true } });    // [제목 줄 | 내용]
			const BoxScope header(context, { .width = Size::Grow(), .height = Size::Fixed(headerHeight), .style = { .background = headerColor, .clip = true } });
			_desc.header.build();
		}

		// 제목 줄은 함께 밀리지 않으므로 이 영역의 것이 아니다
		context.scrollScope = this;
		context.currentScroll = id;
		focusBegin = context.focusOrder.size();
		context.OpenBox(
		{
			.width = Size::Grow(),
			.height = Size::Grow(),
			.direction = Direction::Column,
			.padding = _desc.padding,
			.gap = _desc.gap,
			.style = { .clip = true },
		}, id);
		context.PushId(_name);
	}

	ScrollScope::~ScrollScope()
	{
		if (!updated)
			UpdateOffset();
		if (const std::optional<LayoutRect> last = context.GetLayoutRect(id); last && !revealed)
		{
			const auto begin = context.focusOrder.begin() + static_cast<std::ptrdiff_t>(focusBegin);
			const auto focused = std::ranges::find(begin, context.focusOrder.end(), context.focusId, &Context::FocusEntry::id);
			if (focused != context.focusOrder.end() && focused->window == context.currentWindow)    // 안에서 연 팝업에 있는 것은 이 영역과 상관없다
				RevealFocus(*last);
		}

		context.scrollScope = outer;
		context.currentScroll = outer != nullptr ? outer->id : InvalidWidgetId;
		context.layout->SetScroll(StaysAtEnd() ? Size::Unlimited : offset);    // 새 내용의 길이는 레이아웃이 끝나야 안다. 아주 크게 주면 거기서 끝에 맞춰 자른다
		context.CloseBox();
		if (hasHeader)
			context.CloseBox();
		if (maxOffset > 0.0f)
			AddScrollbar();
		context.PopId();
		context.CloseBox();
	}

	float ScrollScope::UpdateOffset(float _added)
	{
		constexpr float MinHandleLength = 24.0f;

		if (updated)
			return offset;
		updated = true;
		offset = lastOffset = context.GetScroll(id);
		const std::optional<LayoutRect> last = context.GetLayoutRect(id);
		if (last)
		{
			const float viewLength = last->rect.h;
			const float contentLength = last->content.y + _added;
			const float trackLength = std::max(0.0f, viewLength - barInset * 2.0f);
			maxOffset = std::max(0.0f, contentLength - viewLength);
			lastMaxOffset = std::max(0.0f, last->content.y - viewLength);
			handleLength = maxOffset > 0.0f ? std::min(trackLength, std::max(MinHandleLength, trackLength * viewLength / contentLength)) : 0.0f;
		}
		if (maxOffset > 0.0f)
		{
			(void)context.UpdateButton(barId, context.GetLayoutRect(barId).value_or(LayoutRect{}).visible, false);    // 색은 AddScrollbar가 정한다
			if (const std::optional<double> ratio = DragHandle(context, barId, Direction::Column, handleLength, std::clamp(offset / maxOffset, 0.0f, 1.0f)))
				offset = static_cast<float>(*ratio * maxOffset);
			ApplyMouse(*last);

			// 줄은 아직 부르지 않았으므로 지난 프레임의 끝에 포커스가 있던 곳을 본다
			const Context::FocusEntry& focused = context.lostEntry;
			if (focused.id == context.focusId && focused.scroll == id && focused.window == context.currentWindow)
				RevealFocus(*last);
		}

		const float next = StaysAtEnd() ? Size::Unlimited : offset;
		return last ? std::min(next, maxOffset) : next;
	}

	void ScrollScope::ApplyMouse(const LayoutRect& _last)
	{
		constexpr float LinesPerStep = 3.0f;

		// 안쪽 영역이 먼저 닫히므로 휠도 안쪽이 먼저 가져간다. ListRows가 있는 영역은 줄을 만들기 전에 가져간다
		InputState& input = context.input;
		const std::optional<LayoutRect> bar = context.GetLayoutRect(barId);
		const bool mouseOver = context.IsMouseOnCurrentWindow()
			&& (_last.visible.Contains(input.mousePosition) || (bar && bar->visible.Contains(input.mousePosition)));
		if (mouseOver && input.mouseWheel != 0.0f)
		{
			const Font* font = context.GetDefaultFont();
			offset -= input.mouseWheel * LinesPerStep * (font != nullptr ? font->GetLineSpacing() : 20.0f);
			offset = std::clamp(offset, 0.0f, maxOffset);
			input.mouseWheel = 0.0f;
		}

		// 끌고 있는 것을 위아래 끝에 가져가면 가려진 곳까지 갈 수 있게 민다. 끝에 가까울수록 빠르다.
		if (mouseOver && context.IsDragging() && !context.dragScrolled)
		{
			constexpr float MaxEdge = 24.0f;
			constexpr float MaxSpeed = 600.0f;    // 1초에 미는 거리
			const Rect& view = _last.visible;
			const float edge = std::min(MaxEdge, view.h * 0.25f);
			const float above = view.y + edge - input.mousePosition.y;
			const float below = input.mousePosition.y - (view.Bottom() - edge);
			const float depth = above > 0.0f ? -above : std::max(0.0f, below);
			const float next = std::clamp(offset + depth / edge * MaxSpeed * context.GetDeltaTime(), 0.0f, maxOffset);
			context.dragScrolled = next != offset;    // 안쪽이 끝에 닿았으면 바깥쪽이 이어서 민다
			offset = next;
		}
	}

	// 키보드로 간 위젯이 가려져 있으면 보이는 만큼만 민다
	void ScrollScope::RevealFocus(const LayoutRect& _last)
	{
		const std::optional<LayoutRect> target = context.revealFocus && maxOffset > 0.0f ? context.GetLayoutRect(context.focusId) : std::nullopt;
		if (!target)
			return;
		revealed = true;
		const float margin = context.GetTheme().gap;
		const float above = _last.rect.y + margin - target->rect.y;
		const float below = target->rect.Bottom() + margin - _last.rect.Bottom();
		if (above > 0.0f)
			offset -= above;
		else if (below > 0.0f)
			offset += std::min(below, -above);    // 영역보다 큰 위젯은 위쪽을 보인다
		offset = std::clamp(offset, 0.0f, maxOffset);
	}

	void ScrollScope::AddScrollbar()
	{
		const Theme& theme = context.GetTheme();
		const bool held = context.GetActiveId() == barId;
		const Color color = held ? theme.controlHeld : context.GetHoveredId() == barId ? theme.controlHovered : theme.control;
		const float thickness = std::max(2.0f, theme.scrollbarWidth - 4.0f);
		const float ratio = std::clamp(offset / maxOffset, 0.0f, 1.0f);

		const BoxScope side(context, { .height = Size::Grow(), .direction = Direction::Column });
		if (hasHeader)
		{
			const BoxScope corner(context, { .width = Size::Fixed(theme.scrollbarWidth), .height = Size::Fixed(headerHeight), .style = { .background = headerColor } });
		}
		const BoxScope column(context, { .height = Size::Grow(), .padding = Padding::Symmetric(0.0f, barInset) });
		const BoxScope track(context, { .width = Size::Fixed(theme.scrollbarWidth), .height = Size::Grow(), .direction = Direction::Column, .alignX = Align::Center }, barId);
		if (ratio > 0.0f)
			Spacer(context, ratio);
		{
			const BoxScope handle(context, { .width = Size::Fixed(thickness), .height = Size::Fixed(handleLength), .style = { .background = color, .rounding = theme.rounding } });
		}
		if (ratio < 1.0f)
			Spacer(context, 1.0f - ratio);
	}

	void Text(Context& _context, std::string_view _text)
	{
		_context.AddTextBox(_text, _context.GetTheme().text);
	}

	void Text(Context& _context, std::string_view _text, Color _color)
	{
		_context.AddTextBox(_text, _color);
	}

	void TextWrapped(Context& _context, std::string_view _text)
	{
		_context.AddTextBox(_text, _context.GetTheme().text, true);
	}

	void TextWrapped(Context& _context, std::string_view _text, Color _color)
	{
		_context.AddTextBox(_text, _color, true);
	}

	void Spacer(Context& _context, float _weight)
	{
		// 부모가 Row든 Column이든 늘어나도록 두 축 모두 Grow다
		_context.OpenBox({ .width = Size::Grow(_weight), .height = Size::Grow(_weight) });
		_context.CloseBox();
	}

	void Image(Context& _context, TextureId _texture, Size _width, Size _height)
	{
		const BoxScope box(_context, { .width = _width, .height = _height });
		if (_texture != InvalidTexture)
			_context.SetBoxDrawing([_texture](DrawList& _draw, const Rect& _rect) { _draw.AddImage(_texture, _rect); });
	}

	bool Button(Context& _context, std::string_view _label, Size _width)
	{
		const WidgetId id = _context.GetId(_label);
		const ButtonState state = _context.ControlBehavior(id);
		AddButton(_context, id, _label, _width, state, _context.GetTheme().border);
		return state.clicked;
	}

	bool Checkbox(Context& _context, std::string_view _label, bool& _value)
	{
		const Theme& theme = _context.GetTheme();
		const WidgetId id = _context.GetId(_label);
		const ButtonState state = _context.ControlBehavior(id);
		if (state.clicked)
			_value = !_value;

		const BoxScope row(_context, { .height = Size::Fixed(GetControlHeight(_context)), .gap = theme.gap, .alignY = Align::Center }, id);
		{
			const Font* font = _context.GetDefaultFont();
			const Size size = Size::Fixed(font != nullptr ? font->GetAscent() : 16.0f);
			const BoxScope box(_context,
			{
				.width = size,
				.height = size,
				.style = { .background = GetFieldColor(theme, state), .border = theme.border, .borderThickness = theme.borderThickness, .rounding = theme.rounding },
			});
			if (_value)
				_context.SetBoxDrawing([color = theme.text](DrawList& _draw, const Rect& _rect) { DrawCheck(_draw, _rect, color); });
		}
		if (const std::string_view visible = GetVisiblePart(_label); !visible.empty())
			Text(_context, visible);
		return state.clicked;
	}

	bool Slider(Context& _context, std::string_view _label, float& _value, const SliderDesc& _desc)
	{
		RV_ASSERT(_desc.min <= _desc.max);
		RV_ASSERT(_desc.decimals >= 0 && _desc.decimals <= MaxDecimals);

		const Theme& theme = _context.GetTheme();
		const WidgetId id = _context.GetId(_label);
		const ButtonState state = _context.ControlBehavior(id);
		bool changed = false;

		const float trackHeight = theme.sliderTrackHeight;
		const float handleSlot = theme.sliderHandleWidth + HandleMargin * 2.0f;
		const double range = static_cast<double>(_desc.max) - _desc.min;
		const auto getRatio = [&] { return range > 0.0 ? static_cast<float>(std::clamp((_value - _desc.min) / range, 0.0, 1.0)) : 0.0f; };

		if (const std::optional<double> ratio = DragHandle(_context, id, Direction::Row, handleSlot, getRatio()))
			changed = SetFieldValue(_value, _desc.min + *ratio * range, _desc.min, _desc.max, _desc.decimals);
		if (const double steps = TakeSteps(_context, id); steps != 0.0)
			changed = SetFieldValue(_value, _desc.min + getRatio() * range + steps * std::max(range * 0.01, std::pow(10.0, -_desc.decimals)), _desc.min, _desc.max, _desc.decimals);
		else if (_context.TakeKey(id, Key::Home))
			changed = SetFieldValue(_value, _desc.min, _desc.min, _desc.max, _desc.decimals);
		else if (_context.TakeKey(id, Key::End))
			changed = SetFieldValue(_value, _desc.max, _desc.min, _desc.max, _desc.decimals);

		const Size height = Size::Fixed(GetControlHeight(_context));
		const BoxScope row(_context, { .width = _desc.width, .height = height, .gap = theme.gap, .alignY = Align::Center });
		AddFieldLabel(_context, _label);
		{
			// 손잡이 양쪽의 홈이 비율대로 늘어나 손잡이를 제자리로 민다
			const float ratio = getRatio();
			const BoxScope track(_context, { .width = Size::Grow(), .height = height, .alignY = Align::Center }, id);
			const auto addGroove = [&](float _weight, Color _color)
			{
				if (_weight > 0.0f)
					const BoxScope groove(_context, { .width = Size::Grow(_weight), .height = Size::Fixed(trackHeight), .style = { .background = _color } });
			};
			addGroove(ratio, theme.accent);
			{
				const BoxScope slot(_context, { .width = Size::Fixed(handleSlot), .alignX = Align::Center });
				const float gap = _context.IsDisabled() ? theme.sliderHandleWidth * 0.5f : 0.0f;    // 반투명한 손잡이에 홈이 비치지 않게 비운다
				_context.SetBoxDrawing([trackHeight, gap, left = theme.accent, right = GetFieldColor(theme, state)](DrawList& _draw, const Rect& _rect)
				{
					// 양쪽 홈을 손잡이 밑까지 잇는다
					const float thickness = _draw.GetPixelGrid().SnapLength(trackHeight);
					const float y = _draw.GetPixelGrid().Snap(_rect.y + (_rect.h - thickness) * 0.5f);
					const float half = _draw.GetPixelGrid().SnapDown(_rect.w * 0.5f);
					const float hidden = _draw.GetPixelGrid().SnapDown(gap);
					_draw.AddRectFilled({ _rect.x, y, half - hidden, thickness }, left);
					_draw.AddRectFilled({ _rect.x + half + hidden, y, _rect.w - half - hidden, thickness }, right);
				});
				const Color color = state.held || state.hovered ? theme.text : theme.textDim;
				const BoxScope handle(_context, { .width = Size::Fixed(theme.sliderHandleWidth), .height = Size::Fixed(theme.sliderHandleHeight), .style = { .background = color, .rounding = theme.rounding } });
			}
			addGroove(1.0f - ratio, GetFieldColor(theme, state));
		}
		if (Font* font = _context.GetDefaultFont())
		{
			// 숫자의 길이가 바뀌어도 홈의 폭이 흔들리지 않도록 가장 긴 값의 자리를 잡아 둔다
			const float width = std::max(font->MeasureText(NumberText(_desc.min, _desc.decimals).Get()).x, font->MeasureText(NumberText(_desc.max, _desc.decimals).Get()).x);
			const BoxScope number(_context, { .width = Size::Fit(width), .alignX = Align::End });
			Text(_context, NumberText(_value, _desc.decimals).Get());
		}
		return changed;
	}

	bool DragFloat(Context& _context, std::string_view _label, float& _value, const DragFloatDesc& _desc)
	{
		RV_ASSERT(_desc.min <= _desc.max);
		RV_ASSERT(_desc.decimals >= 0 && _desc.decimals <= MaxDecimals);

		const Theme& theme = _context.GetTheme();
		const InputState& input = _context.GetInput();
		const WidgetId id = _context.GetId(_label);
		const ButtonState state = _context.ButtonBehavior(id);
		bool changed = false;

		const bool active = _context.GetActiveId() == id;
		const bool pressed = active && input.IsPressed(MouseButton::Left);
		if (pressed && (input.mouseClickCount == 2 || input.mouseModifiers.ctrl))
			_context.SetFocus(id);

		if (_context.FocusBehavior(id))
		{
			TextEditor& editor = _context.GetTextEditor();
			const bool wasEditing = editor.GetId() == id;
			if (!wasEditing)
			{
				editor.numberText = _desc.mixed ? std::string_view() : NumberText(_value, _desc.decimals).Get();
				editor.numberBefore = _value;
			}

			// 끝날 때 한 번에 넣지 않고 칠 때마다 넣는다. 다른 칸을 누르면 편집이 끝난 것을 알 수 없기 때문이다.
			if (UpdateEditing(_context, id, editor.numberText, 0, pressed && wasEditing).changed)
			{
				const std::optional<double> number = ParseNumber(editor.numberText);
				const float before = _value;
				const bool typed = number && editor.numberText != editor.GetOriginal();
				if (typed)
					SetFieldValue(_value, *number, _desc.min, _desc.max, _desc.decimals);
				else
					_value = editor.numberBefore;    // 보이는 자릿수보다 자세한 값도 그대로 돌아온다
				changed = _value != before || (_desc.mixed && typed);
			}
		}
		else if (active)
		{
			// float에 바로 더하면 큰 값이나 반올림 때문에 작은 움직임이 사라진다. 그래서 double에 따로 모은다.
			double& exact = _context.GetActiveValue();
			if (pressed || _value != ToFieldValue(exact, _desc.min, _desc.max, _desc.decimals))
				exact = std::isnan(_value) ? 0.0 : _value;    // 처음 눌렀거나 끄는 동안 앱이 값을 바꿨다
			if (input.dragDelta.x != 0.0f)
			{
				// 끝에서 더 끌고 간 만큼 되돌아와야 하는 일이 없도록 모으는 값도 자른다
				exact = std::clamp(exact + static_cast<double>(input.dragDelta.x) * _desc.speed, static_cast<double>(_desc.min), static_cast<double>(_desc.max));
				changed = SetFieldValue(_value, exact, _desc.min, _desc.max, _desc.decimals) || _desc.mixed;
			}
		}
		else if (const double steps = TakeSteps(_context, id); steps != 0.0)
		{
			// 1픽셀에 바뀌는 양이 보이는 자릿수보다 작아도 누를 때마다 바뀌어 보여야 한다
			const double step = std::max(static_cast<double>(_desc.speed), std::pow(10.0, -_desc.decimals));
			changed = SetFieldValue(_value, (std::isnan(_value) ? 0.0 : _value) + steps * step, _desc.min, _desc.max, _desc.decimals) || _desc.mixed;
		}
		const bool editing = _context.IsEditing(id);
		if (state.hovered || state.held)
			_context.SetMouseCursor(editing ? MouseCursor::Text : MouseCursor::ResizeHorizontal);

		const BoxScope row(_context, { .width = _desc.width, .gap = theme.gap, .alignY = Align::Center });
		AddFieldLabel(_context, _label);
		const BoxScope field(_context,
		{
			.width = Size::Grow(),
			.height = Size::Fixed(GetControlHeight(_context)),
			.padding = Padding::Symmetric(theme.paddingX, theme.paddingY),
			.style = { .background = editing ? theme.field : GetFieldColor(theme, state), .border = editing ? theme.accent : theme.border, .borderThickness = theme.borderThickness, .rounding = theme.rounding },
		}, id);
		const BoxScope content(_context, { .width = Size::Grow(), .height = Size::Grow(), .alignX = Align::Center, .style = { .clip = true } });
		if (editing)
			AddEditingText(_context, id, _context.GetTextEditor().numberText);
		else if (_desc.mixed && !changed)
			Text(_context, MixedText, theme.textDim);
		else
			Text(_context, NumberText(_value, _desc.decimals).Get());
		return changed;
	}

	InputTextResult InputText(Context& _context, std::string_view _label, std::string& _text, const InputTextDesc& _desc)
	{
		const Theme& theme = _context.GetTheme();
		const InputState& input = _context.GetInput();
		const WidgetId id = _context.GetId(_label);
		const ButtonState state = _context.ButtonBehavior(id);
		const bool pressed = _context.GetActiveId() == id && input.IsPressed(MouseButton::Left);
		if (pressed)
			_context.SetFocus(id);

		InputTextResult result;
		if (_context.FocusBehavior(id))
			result = UpdateEditing(_context, id, _text, _desc.maxLength, pressed);
		const bool editing = _context.IsEditing(id);
		if (state.hovered || state.held)
			_context.SetMouseCursor(MouseCursor::Text);

		const BoxScope row(_context, { .width = _desc.width, .gap = theme.gap, .alignY = Align::Center });
		AddFieldLabel(_context, _label);
		const BoxScope field(_context,
		{
			.width = Size::Grow(),
			.height = Size::Fixed(GetControlHeight(_context)),
			.padding = Padding::Symmetric(theme.paddingX, theme.paddingY),
			.style = { .background = state.hovered && !editing ? theme.fieldHovered : theme.field, .border = editing ? theme.accent : theme.border, .borderThickness = theme.borderThickness, .rounding = theme.rounding },
		}, id);
		const BoxScope content(_context, { .width = Size::Grow(), .height = Size::Grow(), .style = { .clip = true } });

		if (editing)
			AddEditingText(_context, id, _text);
		if (_text.empty() && !(editing && !input.composition.empty()))
			Text(_context, _desc.hint, theme.textDim);
		else if (!editing)
			Text(_context, ToVisibleLine(_text));
		return result;
	}

	// ---------------------------------------------------------------- 위치를 직접 정하는 것

	bool Button(Context& _context, std::string_view _label, const Rect& _rect)
	{
		const Theme& theme = _context.GetTheme();
		const ButtonState state = _context.ControlBehavior(_context.GetId(_label), _rect);

		_context.GetDrawList().AddRectFilled(_rect, GetButtonColor(theme, state), theme.rounding);
		_context.GetDrawList().AddRect(_rect, theme.border, theme.rounding, theme.borderThickness);
		if (Font* font = _context.GetDefaultFont())
			DrawLabel(_context.GetDrawList(), *font, theme, GetVisiblePart(_label), _rect);
		return state.clicked;
	}
}
