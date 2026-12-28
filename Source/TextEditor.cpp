#include "TextEditor.h"

#include <algorithm>
#include <cmath>

#include "ReverieGUI/Font.h"
#include "ReverieGUI/Utf8.h"

namespace Reverie
{
	namespace
	{
		constexpr std::size_t MaxUndo = 100;

		std::size_t NextBoundary(std::string_view _text, std::size_t _offset)
		{
			if (_offset < _text.size())
				(void)DecodeUtf8(_text, _offset);
			return _offset;
		}

		// 긴 글자부터 맞춰 본다. 짧은 것부터 보면 한글의 마지막 바이트가 잘못된 글자 하나로 읽힌다.
		std::size_t PreviousBoundary(std::string_view _text, std::size_t _offset)
		{
			for (std::size_t length = std::min<std::size_t>(4, _offset); length > 1; --length)
			{
				if (NextBoundary(_text, _offset - length) == _offset)
					return _offset - length;
			}
			return _offset > 0 ? _offset - 1 : 0;
		}

		std::size_t ClampToBoundary(std::string_view _text, std::size_t _offset)
		{
			if (_offset >= _text.size())
				return _text.size();
			for (std::size_t length = std::min<std::size_t>(3, _offset); length > 0; --length)
			{
				if (NextBoundary(_text, _offset - length) > _offset)
					return _offset - length;
			}
			return _offset;
		}

		std::size_t CountCharacters(std::string_view _text)
		{
			std::size_t count = 0;
			for (std::size_t offset = 0; offset < _text.size(); offset = NextBoundary(_text, offset))
				++count;
			return count;
		}

		// 종류가 바뀌는 곳이 단어의 경계다. 경로나 수식에서 기호마다 멈춘다.
		enum class CharacterKind { Space, Word, Symbol };

		CharacterKind GetKind(std::string_view _text, std::size_t _offset)
		{
			const char32_t codepoint = DecodeUtf8(_text, _offset);
			if (codepoint <= 0x20 || codepoint == 0x3000)
				return CharacterKind::Space;
			const bool isAlphanumeric = (codepoint >= U'0' && codepoint <= U'9') || (codepoint >= U'A' && codepoint <= U'Z') || (codepoint >= U'a' && codepoint <= U'z');
			return isAlphanumeric || codepoint == U'_' || codepoint >= 0x80 ? CharacterKind::Word : CharacterKind::Symbol;
		}

		std::size_t SkipForward(std::string_view _text, std::size_t _offset, CharacterKind _kind)
		{
			while (_offset < _text.size() && GetKind(_text, _offset) == _kind)
				_offset = NextBoundary(_text, _offset);
			return _offset;
		}

		std::size_t SkipBackward(std::string_view _text, std::size_t _offset, CharacterKind _kind)
		{
			while (_offset > 0 && GetKind(_text, PreviousBoundary(_text, _offset)) == _kind)
				_offset = PreviousBoundary(_text, _offset);
			return _offset;
		}

		std::size_t FindStep(std::string_view _text, std::size_t _offset, bool _forward, TextEditor::Step _step)
		{
			if (_step == TextEditor::Step::All)
				return _forward ? _text.size() : 0;
			if (_step == TextEditor::Step::Character)
				return _forward ? NextBoundary(_text, _offset) : PreviousBoundary(_text, _offset);

			// 앞으로든 뒤로든 단어의 시작에서 멈춘다
			if (_forward)
			{
				if (_offset < _text.size())
					_offset = SkipForward(_text, _offset, GetKind(_text, _offset));
				return SkipForward(_text, _offset, CharacterKind::Space);
			}
			_offset = SkipBackward(_text, _offset, CharacterKind::Space);
			return _offset > 0 ? SkipBackward(_text, _offset, GetKind(_text, PreviousBoundary(_text, _offset))) : 0;
		}

		// 여러 줄을 붙여 넣어도 한 줄이 되게 한다
		std::string ToSingleLine(std::string_view _text)
		{
			while (!_text.empty() && (_text.back() == '\n' || _text.back() == '\r'))
				_text.remove_suffix(1);

			std::string result;
			for (std::size_t offset = 0; offset < _text.size();)
			{
				const char32_t codepoint = DecodeUtf8(_text, offset);
				if (codepoint == U'\n' || codepoint == U'\t')
					result += ' ';
				else if (codepoint >= 0x20 && (codepoint < 0x7F || codepoint >= 0xA0))
					AppendUtf8(result, codepoint);
			}
			return result;
		}
	}

	// ---------------------------------------------------------------- 상태

	void TextEditor::Begin(WidgetId _id, const std::string& _text)
	{
		id = _id;
		original = _text;
		expected = _text;
		undo.clear();
		redo.clear();
		scroll = 0.0f;
		SelectAll(_text);
	}

	void TextEditor::Sync(const std::string& _text)
	{
		if (_text == expected)
			return;

		expected = _text;
		cursor = ClampToBoundary(_text, cursor);
		anchor = ClampToBoundary(_text, anchor);
		undo.clear();   // 기록이 지금 글자와 이어지지 않는다
		redo.clear();
		lastEdit = Edit::None;
	}

	std::pair<std::size_t, std::size_t> TextEditor::GetSelection() const
	{
		return { std::min(cursor, anchor), std::max(cursor, anchor) };
	}

	// ---------------------------------------------------------------- 이동

	void TextEditor::MoveTo(std::size_t _offset, bool _extend)
	{
		cursor = _offset;
		if (!_extend)
			anchor = _offset;
		lastEdit = Edit::None;
		idleTime = 0.0;
	}

	void TextEditor::Move(const std::string& _text, bool _forward, Step _step, bool _extend)
	{
		// 선택이 있을 때 화살표만 누르면 선택의 그쪽 끝으로 간다
		if (HasSelection() && !_extend && _step == Step::Character)
			MoveTo(_forward ? GetSelection().second : GetSelection().first, false);
		else
			MoveTo(FindStep(_text, cursor, _forward, _step), _extend);
	}

	void TextEditor::SelectAll(const std::string& _text)
	{
		MoveTo(0, false);
		MoveTo(_text.size(), true);
	}

	void TextEditor::SelectWord(const std::string& _text, std::size_t _offset)
	{
		if (_text.empty())
			return;
		// 끝을 누르면 마지막 글자가 든 단어를 고른다
		const std::size_t inside = _offset < _text.size() ? _offset : PreviousBoundary(_text, _offset);
		const CharacterKind kind = GetKind(_text, inside);
		MoveTo(SkipBackward(_text, inside, kind), false);
		MoveTo(SkipForward(_text, inside, kind), true);
	}

	// ---------------------------------------------------------------- 편집

	void TextEditor::SaveForUndo(const std::string& _text, Edit _edit, bool _startsGroup)
	{
		redo.clear();
		idleTime = 0.0;
		const bool continues = _edit != Edit::None && _edit == lastEdit && !_startsGroup;
		lastEdit = _edit;
		if (continues)
			return;
		if (undo.size() == MaxUndo)
			undo.erase(undo.begin());
		undo.push_back({ _text, cursor, anchor });
	}

	void TextEditor::Replace(std::string& _text, std::size_t _begin, std::size_t _end, std::string_view _inserted)
	{
		_text.replace(_begin, _end - _begin, _inserted);
		cursor = anchor = _begin + _inserted.size();
		expected = _text;
	}

	std::size_t TextEditor::GetRoom(const std::string& _text, std::size_t _maxLength) const
	{
		if (_maxLength == 0)
			return std::string::npos;
		const auto [begin, end] = GetSelection();   // 선택은 지워질 것이므로 세지 않는다
		const std::size_t used = CountCharacters(_text) - CountCharacters(std::string_view(_text).substr(begin, end - begin));
		return used < _maxLength ? _maxLength - used : 0;
	}

	bool TextEditor::Type(std::string& _text, char32_t _codepoint, std::size_t _maxLength)
	{
		if (GetRoom(_text, _maxLength) == 0)
			return false;

		std::string inserted;
		AppendUtf8(inserted, _codepoint);
		SaveForUndo(_text, Edit::Typing, _codepoint == U' ' || HasSelection());   // 단어마다 되돌린다
		const auto [begin, end] = GetSelection();
		Replace(_text, begin, end, inserted);
		return true;
	}

	bool TextEditor::Paste(std::string& _text, std::string_view _inserted, std::size_t _maxLength)
	{
		std::string inserted = ToSingleLine(_inserted);
		std::size_t length = 0;
		for (std::size_t room = GetRoom(_text, _maxLength); room > 0 && length < inserted.size(); --room)
			length = NextBoundary(inserted, length);
		inserted.resize(length);
		if (inserted.empty())
			return false;

		SaveForUndo(_text, Edit::None, true);
		const auto [begin, end] = GetSelection();
		Replace(_text, begin, end, inserted);
		return true;
	}

	bool TextEditor::Delete(std::string& _text, bool _forward, Step _step)
	{
		if (HasSelection())
			return DeleteSelection(_text);

		const std::size_t target = FindStep(_text, cursor, _forward, _step);
		if (target == cursor)
			return false;
		SaveForUndo(_text, Edit::Deleting, _step != Step::Character);
		Replace(_text, std::min(cursor, target), std::max(cursor, target), {});
		return true;
	}

	bool TextEditor::DeleteSelection(std::string& _text)
	{
		if (!HasSelection())
			return false;
		SaveForUndo(_text, Edit::None, true);
		const auto [begin, end] = GetSelection();
		Replace(_text, begin, end, {});
		return true;
	}

	bool TextEditor::Restore(std::string& _text, std::vector<Snapshot>& _from, std::vector<Snapshot>& _to)
	{
		if (_from.empty())
			return false;
		_to.push_back({ _text, cursor, anchor });
		Snapshot snapshot = std::move(_from.back());
		_from.pop_back();

		const bool changed = _text != snapshot.text;
		_text = std::move(snapshot.text);
		expected = _text;
		cursor = snapshot.cursor;
		anchor = snapshot.anchor;
		lastEdit = Edit::None;
		idleTime = 0.0;
		return changed;
	}

	// ---------------------------------------------------------------- 글자와 픽셀

	// DrawList::AddText와 같은 식이라야 커서가 글자 사이에 정확히 선다
	float GetTextOffset(Font* _font, std::string_view _text, std::size_t _index)
	{
		float pen = 0.0f;
		for (std::size_t offset = 0; _font != nullptr && offset < _index && offset < _text.size();)
			pen += _font->GetGlyph(DecodeUtf8(_text, offset)).advance;
		return _font != nullptr ? std::round(pen) / _font->GetPixelGrid().scale : 0.0f;
	}

	std::size_t FindTextIndex(Font* _font, std::string_view _text, float _x)
	{
		if (_font == nullptr)
			return _text.size();
		const float x = _x * _font->GetPixelGrid().scale;
		float pen = 0.0f;
		for (std::size_t offset = 0; offset < _text.size();)
		{
			const std::size_t begin = offset;
			const float advance = _font->GetGlyph(DecodeUtf8(_text, offset)).advance;
			if (x < pen + advance * 0.5f)
				return begin;
			pen += advance;
		}
		return _text.size();
	}
}
