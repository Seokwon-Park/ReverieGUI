#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ReverieGUI/WidgetId.h"

namespace Reverie
{
	class Font;

	// 한 줄 글자의 커서, 선택, 되돌리기. 글자 자체는 앱이 가지고 있고 부를 때마다 받는다.
	// 위치는 모두 바이트 단위이고 항상 글자의 경계에 있다.
	class TextEditor
	{
	public:
		enum class Step { Character, Word, All };

		void Begin(WidgetId _id, const std::string& _text);   // 전체를 선택한 채로 시작한다
		void End() { id = InvalidWidgetId; }
		void Sync(const std::string& _text);                  // 앱이 글자를 바꿨으면 거기에 맞춘다

		[[nodiscard]] WidgetId           GetId() const { return id; }
		[[nodiscard]] std::size_t        GetCursor() const { return cursor; }
		[[nodiscard]] const std::string& GetOriginal() const { return original; }
		[[nodiscard]] bool               HasSelection() const { return cursor != anchor; }
		[[nodiscard]] std::pair<std::size_t, std::size_t> GetSelection() const;   // 앞, 뒤

		// _extend면 선택을 늘리고 아니면 푼다
		void MoveTo(std::size_t _offset, bool _extend);
		void Move(const std::string& _text, bool _forward, Step _step, bool _extend);
		void SelectAll(const std::string& _text);
		void SelectWord(const std::string& _text, std::size_t _offset);

		// 글자를 바꾸는 것. 바뀌었으면 true
		bool Type(std::string& _text, char32_t _codepoint, std::size_t _maxLength);
		bool Paste(std::string& _text, std::string_view _inserted, std::size_t _maxLength);
		bool Delete(std::string& _text, bool _forward, Step _step);   // 선택이 있으면 선택만 지운다
		bool DeleteSelection(std::string& _text);
		bool Undo(std::string& _text) { return Restore(_text, undo, redo); }
		bool Redo(std::string& _text) { return Restore(_text, redo, undo); }

		float  scroll = 0.0f;        // 왼쪽으로 밀려 안 보이는 폭
		double idleTime = 0.0;       // 마지막 조작 뒤로 지난 시간. 커서 깜박임에 쓴다

		// 앱이 글자 대신 숫자를 가진 위젯용
		std::string numberText;           // 편집 중인 글자
		float       numberBefore = 0.0f;  // 편집을 시작할 때의 값

	private:
		enum class Edit { None, Typing, Deleting };

		struct Snapshot
		{
			std::string text;
			std::size_t cursor = 0;
			std::size_t anchor = 0;
		};

		void SaveForUndo(const std::string& _text, Edit _edit, bool _startsGroup);
		void Replace(std::string& _text, std::size_t _begin, std::size_t _end, std::string_view _inserted);
		bool Restore(std::string& _text, std::vector<Snapshot>& _from, std::vector<Snapshot>& _to);
		[[nodiscard]] std::size_t GetRoom(const std::string& _text, std::size_t _maxLength) const;

		WidgetId    id = InvalidWidgetId;
		std::size_t cursor = 0;
		std::size_t anchor = 0;      // 선택의 반대쪽 끝. cursor와 같으면 선택이 없다

		std::string original;        // 포커스를 받을 때의 글자. Esc로 돌아간다
		std::string expected;        // 마지막으로 본 글자. 다르면 앱이 바꾼 것이다

		std::vector<Snapshot> undo;
		std::vector<Snapshot> redo;
		Edit                  lastEdit = Edit::None;   // 이어서 친 글자는 한 번에 되돌린다
	};

	// 글꼴이 없으면 모든 글자의 폭이 0이다
	[[nodiscard]] float       GetTextOffset(Font* _font, std::string_view _text, std::size_t _index);   // _index 앞까지의 폭. 정수 픽셀
	[[nodiscard]] std::size_t FindTextIndex(Font* _font, std::string_view _text, float _x);            // _x에 가장 가까운 경계
}
