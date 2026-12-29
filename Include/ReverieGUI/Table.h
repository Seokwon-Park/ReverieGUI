#pragma once
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "ReverieGUI/Layout.h"
#include "ReverieGUI/WidgetId.h"
#include "ReverieGUI/Widgets.h"

namespace Reverie
{
	class Context;

	struct TableColumn
	{
		std::string_view name;                      // 제목이자 ID. 한 표 안에서 겹치지 않아야 한다
		Size             width = Size::Grow();      // Fixed나 Grow. 내용에 맞추면(Fit) 줄마다 폭이 달라지므로 쓸 수 없다
		Align            align = Align::Start;
		bool             sortable = true;           // TableDesc::sort를 줬을 때만 쓴다
		bool             descendingFirst = false;   // 날짜나 크기처럼 큰 것부터 보려고 누르는 열
	};

	struct TableSort
	{
		int  column = 0;    // 음수면 정렬하지 않았다
		bool descending = false;

		[[nodiscard]] bool operator==(const TableSort&) const = default;
	};

	struct TableDesc
	{
		Size             width = Size::Grow();
		Size             height = Size::Grow();
		BoxStyle         style;
		TableSort*       sort = nullptr;    // 주면 제목을 눌러 바꿀 수 있다. 줄을 정렬하는 것은 앱이 한다
		std::string_view page;              // 지금 보이는 내용의 이름. 폴더처럼 내용이 통째로 바뀌는 표에서 저마다 스크롤한 곳을 기억한다. 열의 폭은 함께 쓴다
	};

	// 열을 맞춰 늘어놓은 목록. 제목 줄은 스크롤해도 위에 남고, 제목 사이의 경계를 끌면 양쪽 열의 폭이 바뀐다. 두 번 누르면 처음 폭으로 돌아간다.
	//   static constexpr TableColumn Columns[] = { { "이름" }, { "크기", Size::Fixed(70), Align::End } };
	//   const TableScope table(context, "Files", Columns, { .sort = &sort });
	//   if (table.IsSortChanged())
	//       SortFiles(files, sort);
	//   for (const int i : ListRows(context, static_cast<int>(files.size()), { .selected = selected }))
	//   {
	//       TableRowScope row(table, files[i].name, { .selected = i == selected });
	//       if (row.IsClicked())
	//           selected = i;
	//       row.NextColumn();
	//       Text(context, files[i].name);
	//       row.NextColumn();
	//       Text(context, files[i].size);
	//   }
	// 바꾼 폭은 표가 사라졌다 돌아와도 남아 있다. 앱을 껐다 켜도 남기려면 Context::SaveWindows를 쓴다.
	class TableScope
	{
	public:
		TableScope(Context& _context, std::string_view _name, std::span<const TableColumn> _columns, const TableDesc& _desc = {});
		~TableScope();
		TableScope(const TableScope&) = delete;
		TableScope& operator=(const TableScope&) = delete;

		[[nodiscard]] bool     IsSortChanged() const { return sortChanged; }
		[[nodiscard]] WidgetId GetId() const { return id; }

	private:
		friend class TableRowScope;

		struct Column
		{
			Size  width;
			Align align;
		};

		void AddHeader(std::span<const TableColumn> _columns, TableSort* _sort);
		void ResizeColumns(std::span<const TableColumn> _columns);
		void UpdateSizes(std::span<const TableColumn> _columns);    // 사용자가 바꾼 폭을 적용한다
		void OpenCell(std::size_t _column, Color _background, WidgetId _id = InvalidWidgetId) const;

		Context&                   context;
		WidgetId                   id;
		std::vector<Column>        columns;
		bool                       sortChanged = false;
		std::optional<ScrollScope> scroll;
	};

	struct TableRowDesc
	{
		bool  selected = false;
		float height = 0.0f;    // 0이면 ListRows의 기본 높이와 같다. ListRowsDesc::rowHeight를 줬으면 같은 값을 준다
	};

	// 표의 한 줄. 칸은 NextColumn을 부를 때마다 왼쪽부터 하나씩 열리고, 그 뒤의 위젯이 그 칸에 놓인다.
	// _name은 보이지 않고 ID 범위로만 쓴다. 방향키로 옮겨 간 줄도 IsClicked로 알린다.
	class TableRowScope
	{
	public:
		TableRowScope(const TableScope& _table, std::string_view _name, const TableRowDesc& _desc = {});
		~TableRowScope();
		TableRowScope(const TableRowScope&) = delete;
		TableRowScope& operator=(const TableRowScope&) = delete;

		void NextColumn();

		[[nodiscard]] bool     IsClicked() const { return clicked; }
		[[nodiscard]] bool     IsActivated() const { return activated; }    // 두 번 눌렀거나 Enter나 Space를 눌렀다
		[[nodiscard]] WidgetId GetId() const { return id; }                 // IsRightClicked에 쓴다

	private:
		const TableScope& table;
		Context&          context;
		WidgetId          id;
		std::size_t       columnCount = 0;    // 지금까지 연 칸
		bool              clicked = false;
		bool              activated = false;
	};
}
