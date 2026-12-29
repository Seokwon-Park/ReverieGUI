#include "ReverieGUI/Context.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "DockTree.h"

// 창의 위치, 표의 열 폭, 도킹 배치를 글자로 바꾸고 읽는 곳. 한 줄에 하나씩이고, 칸마다 빈칸으로 나눈다.
//
//   ReverieWindows 1
//   Window 9c41a0f2 60 60 320 240     뒤에 있는 것부터. ID, x, y, 폭, 높이
//   Columns 41c7e2b0 160 80 50        표의 ID와 열의 폭. 사용자가 바꾼 표만 있다
//   Row 1                             비율. End까지가 자식이다
//     Tabs 3 5d20b1c7
//     Column 1
//       Tabs 1 *0ab3d2f1 77e0c4d9     *가 맨 앞의 탭이다
//       Tabs 2 c1d5e6a0
//     End
//   End
//   End                               파일의 끝. 없으면 쓰다가 잘린 것이다
namespace Reverie
{
	namespace
	{
		constexpr std::string_view Header = "ReverieWindows 1";    // 예전 파일을 읽을 수 없게 바뀌면 번호를 올린다
		constexpr float            MaxCoordinate = 1.0e6f;
		constexpr int              MaxDepth = 32;                  // 망가진 파일이 스택을 다 쓰지 않게 한다

		struct SavedWindow
		{
			WidgetId id = InvalidWidgetId;
			Rect     rect;
		};

		struct SavedColumns
		{
			WidgetId           table = InvalidWidgetId;
			std::vector<float> widths;
		};

		void AppendId(std::string& _text, WidgetId _id)
		{
			std::array<char, 8> digits;
			const auto result = std::to_chars(digits.data(), digits.data() + digits.size(), _id, 16);
			_text.append(digits.data(), result.ptr);
		}

		// 다시 읽으면 똑같은 값이 되는 가장 짧은 글자. 언어 설정의 소수점을 따르지 않는다
		void AppendNumber(std::string& _text, float _value)
		{
			std::array<char, 64> digits;
			const auto result = std::to_chars(digits.data(), digits.data() + digits.size(), _value);
			_text += ' ';
			_text.append(digits.data(), result.ptr);
		}

		void AppendNode(std::string& _text, const DockNode& _node, std::size_t _depth)
		{
			const std::string indent(_depth * 2, ' ');
			_text += indent;
			_text += !_node.windows.empty() ? "Tabs" : _node.direction == Direction::Row ? "Row" : "Column";
			AppendNumber(_text, _node.weight);
			for (const WidgetId window : _node.windows)
			{
				_text += window == _node.selected ? " *" : " ";
				AppendId(_text, window);
			}
			_text += '\n';
			if (!_node.windows.empty())
				return;
			for (const DockNode& child : _node.children)
				AppendNode(_text, child, _depth + 1);
			_text += indent + "End\n";
		}

		// 앞에서부터 한 칸씩 떼어 낸다. 남은 것이 없으면 빈 글자다
		std::string_view TakeWord(std::string_view& _line)
		{
			constexpr std::string_view Blank = " \t\r";
			_line.remove_prefix(std::min(_line.find_first_not_of(Blank), _line.size()));
			const std::string_view word = _line.substr(0, _line.find_first_of(Blank));
			_line.remove_prefix(word.size());
			return word;
		}

		// 빈 줄은 건너뛴다. 끝이면 빈 글자다
		std::string_view TakeLine(std::string_view& _text)
		{
			while (!_text.empty())
			{
				std::string_view line = _text.substr(0, _text.find('\n'));
				_text.remove_prefix(std::min(line.size() + 1, _text.size()));
				std::string_view rest = line;
				if (!TakeWord(rest).empty())
					return line;
			}
			return {};
		}

		bool IsEnd(std::string_view _line) { return TakeWord(_line) == "End" && TakeWord(_line).empty(); }

		std::optional<WidgetId> ReadId(std::string_view _word)
		{
			WidgetId id = InvalidWidgetId;
			const auto [end, error] = std::from_chars(_word.data(), _word.data() + _word.size(), id, 16);
			return error == std::errc() && end == _word.data() + _word.size() && id != InvalidWidgetId ? std::optional(id) : std::nullopt;
		}

		std::optional<float> ReadNumber(std::string_view _word)
		{
			float value = 0.0f;
			const auto [end, error] = std::from_chars(_word.data(), _word.data() + _word.size(), value);
			return error == std::errc() && end == _word.data() + _word.size() && std::isfinite(value) && std::abs(value) <= MaxCoordinate ? std::optional(value) : std::nullopt;
		}

		std::optional<SavedWindow> ReadWindow(std::string_view _line)
		{
			const std::optional<WidgetId> id = ReadId(TakeWord(_line));
			std::array<float, 4> numbers = {};
			for (float& number : numbers)
			{
				const std::optional<float> read = ReadNumber(TakeWord(_line));
				if (!read)
					return std::nullopt;
				number = *read;
			}
			if (!id || !TakeWord(_line).empty() || numbers[2] <= 0.0f || numbers[3] <= 0.0f)
				return std::nullopt;
			return SavedWindow{ *id, { numbers[0], numbers[1], numbers[2], numbers[3] } };
		}

		std::optional<SavedColumns> ReadColumns(std::string_view _line)
		{
			const std::optional<WidgetId> table = ReadId(TakeWord(_line));
			if (!table)
				return std::nullopt;
			SavedColumns columns = { *table, {} };
			for (std::string_view word = TakeWord(_line); !word.empty(); word = TakeWord(_line))
			{
				const std::optional<float> width = ReadNumber(word);
				if (!width || *width < 0.0f)
					return std::nullopt;
				columns.widths.push_back(*width);
			}
			return !columns.widths.empty() ? std::optional(std::move(columns)) : std::nullopt;
		}

		// _line은 이 칸의 첫 줄이고, 자식은 _text에서 이어서 읽는다
		std::optional<DockNode> ReadNode(std::string_view _line, std::string_view& _text, int _depth)
		{
			const std::string_view kind = TakeWord(_line);
			const std::optional<float> weight = ReadNumber(TakeWord(_line));
			if (!weight || _depth >= MaxDepth)
				return std::nullopt;

			DockNode node;
			node.weight = *weight;
			if (kind == "Tabs")
			{
				for (std::string_view word = TakeWord(_line); !word.empty(); word = TakeWord(_line))
				{
					const bool isSelected = word.starts_with('*');
					const std::optional<WidgetId> id = ReadId(word.substr(isSelected ? 1 : 0));
					if (!id)
						return std::nullopt;
					node.windows.push_back(*id);
					if (isSelected)
						node.selected = *id;
				}
				return !node.windows.empty() ? std::optional(std::move(node)) : std::nullopt;
			}

			if ((kind != "Row" && kind != "Column") || !TakeWord(_line).empty())
				return std::nullopt;
			node.direction = kind == "Row" ? Direction::Row : Direction::Column;
			while (true)
			{
				const std::string_view line = TakeLine(_text);
				if (IsEnd(line))
					return node;
				std::optional<DockNode> child = ReadNode(line, _text, _depth + 1);    // 중간에 끝났으면 빈 줄이라 실패한다
				if (!child)
					return std::nullopt;
				node.children.push_back(std::move(*child));
			}
		}
	}

	std::string Context::SaveWindows() const
	{
		// 읽기만 하고 이번에 열지 않은 창도 남긴다. 다음에 열면 원래 자리에 나온다
		std::vector<WidgetId> saved;
		for (const auto& [id, window] : windows)
		{
			if (window.placed && std::ranges::find(windowOrder, id) == windowOrder.end())
				saved.push_back(id);
		}
		std::ranges::sort(saved);
		saved.insert(saved.end(), windowOrder.begin(), windowOrder.end());

		std::string text(Header);
		text += '\n';
		for (const WidgetId id : saved)
		{
			const Rect& rect = windows.at(id).rect;
			text += "Window ";
			AppendId(text, id);
			for (const float number : { rect.x, rect.y, rect.w, rect.h })
				AppendNumber(text, number);
			text += '\n';
		}

		std::vector<WidgetId> tables;
		for (const auto& [table, widths] : columnWidths)
			tables.push_back(table);
		std::ranges::sort(tables);
		for (const WidgetId table : tables)
		{
			text += "Columns ";
			AppendId(text, table);
			for (const float width : columnWidths.at(table))
				AppendNumber(text, width);
			text += '\n';
		}

		if (const DockNode node = GetDockLayout(); !node.windows.empty() || !node.children.empty())
			AppendNode(text, node, 0);
		return text += "End\n";
	}

	bool Context::LoadWindows(std::string_view _text)
	{
		std::string_view header = TakeLine(_text);
		if (header.ends_with('\r'))
			header.remove_suffix(1);
		if (header != Header)
			return false;

		std::vector<SavedWindow> saved;
		std::unordered_map<WidgetId, std::vector<float>> savedColumns;
		DockNode dockLayout;
		std::string_view line = TakeLine(_text);
		for (; !line.empty(); line = TakeLine(_text))
		{
			std::string_view rest = line;
			const std::string_view kind = TakeWord(rest);
			if (kind == "Columns")
			{
				std::optional<SavedColumns> columns = ReadColumns(rest);
				if (!columns)
					return false;
				savedColumns[columns->table] = std::move(columns->widths);
				continue;
			}
			if (kind != "Window")
				break;
			const std::optional<SavedWindow> window = ReadWindow(rest);
			if (!window)
				return false;
			saved.push_back(*window);
		}
		if (!IsEnd(line))
		{
			std::optional<DockNode> node = ReadNode(line, _text, 0);
			if (!node || !IsEnd(TakeLine(_text)))
				return false;
			dockLayout = std::move(*node);
		}
		if (!TakeLine(_text).empty())
			return false;

		columnWidths = std::move(savedColumns);
		savedOrder.clear();
		savedOrderFrame = frameCount;
		for (const SavedWindow& window : saved)
		{
			SetWindowRect(window.id, window.rect);
			savedOrder.push_back(window.id);
		}
		SetDockLayout(std::move(dockLayout));
		return true;
	}

	void Context::ApplySavedOrder()
	{
		if (savedOrder.empty() || frameCount == savedOrderFrame || windowOrder.empty())
			return;

		// 붙은 창은 언제나 떠 있는 창의 뒤다. 저장한 뒤에 새로 생긴 창은 맨 앞에 둔다
		std::ranges::stable_sort(windowOrder, {}, [this](WidgetId _id)
		{
			return std::pair(!windows.at(_id).docked, std::ranges::find(savedOrder, _id) - savedOrder.begin());
		});
		savedOrder.clear();
		if (const auto active = windows.find(activeWindow); active != windows.end() && !active->second.docked)
			activeWindow = windowOrder.back();
	}
}
