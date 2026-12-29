#include "ReverieGUI/Table.h"

#include <algorithm>
#include <limits>

#include "ReverieGUI/Context.h"
#include "ReverieGUI/Core.h"
#include "WidgetStyle.h"

namespace Reverie
{
	namespace
	{
		constexpr float MinColumnWidth = 24.0f;    // 다시 넓힐 수 있게 경계를 잡을 자리를 남긴다

		float GetMinWidth(const Size& _width) { return _width.kind == Size::Kind::Grow ? std::max(_width.min, MinColumnWidth) : MinColumnWidth; }
		float GetMaxWidth(const Size& _width) { return _width.kind == Size::Kind::Grow ? _width.max : Size::Unlimited; }
		WidgetId GetBorderId(WidgetId _column) { return HashId("##Border", _column); }    // 그 열의 오른쪽 경계
	}

	// ---------------------------------------------------------------- 표

	TableScope::TableScope(Context& _context, std::string_view _name, std::span<const TableColumn> _columns, const TableDesc& _desc)
		: context(_context)
		, id(_context.GetId(_name))
	{
		context.PushId(_name);
		columns.reserve(_columns.size());
		UpdateSizes(_columns);
		scroll.emplace(context, _desc.page.empty() ? "##Page" : _desc.page, ScrollDesc
		{
			.width = _desc.width,
			.height = _desc.height,
			.style = _desc.style,
			.header = { .height = Reverie::GetRowHeight(context), .background = context.GetTheme().header, .build = [&] { AddHeader(_columns, _desc.sort); } },
		});
	}

	TableScope::~TableScope()
	{
		scroll.reset();
		context.PopId();
	}

	void TableScope::UpdateSizes(std::span<const TableColumn> _columns)
	{
		const auto found = context.columnWidths.find(id);
		const bool isResized = found != context.columnWidths.end() && found->second.size() == _columns.size();    // 앱이 열을 더하거나 뺐으면 버린다
		columns.clear();
		for (std::size_t i = 0; i < _columns.size(); ++i)
		{
			Size width = _columns[i].width;
			RV_ASSERT(width.kind != Size::Kind::Fit && "표의 열은 Fixed나 Grow여야 한다");
			if (width.kind == Size::Kind::Grow)
				width = Size::Grow(isResized ? found->second[i] : width.value, GetMinWidth(width), GetMaxWidth(width));
			else if (isResized)
				width = Size::Fixed(found->second[i]);
			columns.push_back({ width, _columns[i].align });
		}
	}

	void TableScope::OpenCell(std::size_t _column, Color _background, WidgetId _id) const
	{
		const Theme& theme = context.GetTheme();
		context.OpenBox(
		{
			.width = columns[_column].width,
			.height = Size::Grow(),
			.padding = Padding::Symmetric(theme.paddingX, 0.0f),
			.gap = theme.gap,
			.alignX = columns[_column].align,
			.alignY = Align::Center,
			.style = { .background = _background, .clip = true },
		}, _id);
	}

	// ScrollScope가 이름으로 ID 범위를 열기 전에 부른다. 그래서 page가 바뀌어도 제목의 ID는 그대로다
	void TableScope::AddHeader(std::span<const TableColumn> _columns, TableSort* _sort)
	{
		const Theme& theme = context.GetTheme();
		std::vector<ButtonState> states(_columns.size());
		for (std::size_t i = 0; i < _columns.size(); ++i)
		{
			if (_sort == nullptr || !_columns[i].sortable)
				continue;
			const int column = static_cast<int>(i);
			states[i] = context.ControlBehavior(context.GetId(_columns[i].name));
			if (states[i].clicked)
			{
				*_sort = { column, _sort->column == column ? !_sort->descending : _columns[i].descendingFirst };
				sortChanged = true;
			}
		}
		ResizeColumns(_columns);    // 제목 위에 겹치므로 나중에 부른다

		for (std::size_t i = 0; i < _columns.size(); ++i)
		{
			const WidgetId columnId = context.GetId(_columns[i].name);
			OpenCell(i, states[i].hovered || states[i].held ? theme.rowHovered : Transparent, columnId);
			if (i + 1 < _columns.size())
			{
				const Color color = context.GetActiveId() == GetBorderId(columnId) ? theme.accent : theme.border;
				const float thickness = context.GetPixelGrid().SnapLength(1.0f);
				context.SetBoxDrawing([color, thickness](DrawList& _draw, const Rect& _rect) { _draw.AddRectFilled({ _rect.Right() - thickness, _rect.y, thickness, _rect.h }, color); });
			}
			Text(context, GetVisiblePart(_columns[i].name));
			if (_sort != nullptr && _sort->column == static_cast<int>(i))
			{
				const BoxScope arrow(context, { .width = Size::Fixed(10.0f), .height = Size::Grow() });
				context.SetBoxDrawing([color = theme.textDim, up = !_sort->descending](DrawList& _draw, const Rect& _rect) { DrawArrow(_draw, _rect, Direction::Column, color, up); });
			}
			context.CloseBox();
		}
	}

	void TableScope::ResizeColumns(std::span<const TableColumn> _columns)
	{
		constexpr double Ignored = std::numeric_limits<double>::infinity();    // 두 번 눌러 되돌린 뒤에는 뗄 때까지 움직이지 않는다

		const InputState& input = context.GetInput();
		for (std::size_t i = 0; i + 1 < _columns.size(); ++i)
		{
			const WidgetId borderId = GetBorderId(context.GetId(_columns[i].name));
			const std::optional<LayoutRect> left = context.GetLayoutRect(context.GetId(_columns[i].name));
			const std::optional<LayoutRect> right = context.GetLayoutRect(context.GetId(_columns[i + 1].name));
			if (!left || !right)
				continue;

			const float border = right->rect.x;
			const float grab = std::max(context.GetTheme().splitterGrabSize, 1.0f);
			const float visibleLeft = left->visible.x;
			const float visibleRight = std::max(left->visible.Right(), right->visible.Right());
			const Rect area = { visibleLeft, left->visible.y, visibleRight - visibleLeft, left->visible.h };
			const ButtonState state = context.ButtonBehavior(borderId, Rect{ border - grab * 0.5f, left->rect.y, grab, left->rect.h }.Intersect(area));
			if (state.hovered || state.held)
				context.SetMouseCursor(MouseCursor::ResizeHorizontal);
			if (context.GetActiveId() != borderId)
				continue;

			double& grabbed = context.GetActiveValue();
			if (input.IsPressed(MouseButton::Left))
			{
				grabbed = static_cast<double>(input.mousePosition.x - border);    // 잡은 곳이 마우스를 따라온다
				if (input.mouseClickCount == 2)
				{
					grabbed = Ignored;
					context.columnWidths.erase(id);
				}
				continue;
			}
			if (grabbed == Ignored)
				continue;

			// 두 열의 폭을 더한 값은 그대로라서 나머지 열은 움직이지 않는다
			const Size& leftSize = _columns[i].width;
			const Size& rightSize = _columns[i + 1].width;
			const float lowest = std::max(left->rect.x + GetMinWidth(leftSize), right->rect.Right() - GetMaxWidth(rightSize));
			const float highest = std::min(right->rect.Right() - GetMinWidth(rightSize), left->rect.x + GetMaxWidth(leftSize));
			const float target = std::max(lowest, std::min(highest, input.mousePosition.x - static_cast<float>(grabbed)));
			if (lowest > highest || target == border)
				continue;

			// Grow인 열은 지금 폭을 비율로 삼는다. 그러면 지금은 이 폭 그대로이고, 표가 커지거나 작아지면 전처럼 나눠 가진다
			std::vector<float> widths;
			for (const TableColumn& column : _columns)
				widths.push_back(context.GetLayoutRect(context.GetId(column.name)).value_or(LayoutRect{}).rect.w);
			widths[i] = target - left->rect.x;
			widths[i + 1] = right->rect.Right() - target;
			context.columnWidths[id] = std::move(widths);
		}
		UpdateSizes(_columns);
	}

	// ---------------------------------------------------------------- 줄

	TableRowScope::TableRowScope(const TableScope& _table, std::string_view _name, const TableRowDesc& _desc)
		: table(_table)
		, context(_table.context)
		, id(_table.context.GetId(_name))
	{
		const Theme& theme = context.GetTheme();
		const ButtonState state = context.ControlBehavior(id, { .row = true, .selected = _desc.selected });
		clicked = state.clicked || context.HasFocusArrived(id);    // 방향키로 옮기면 고른 것도 따라간다
		activated = state.activated || (state.clicked && context.GetInput().mouseClickCount == 2);

		context.OpenBox(
		{
			.width = Size::Grow(),
			.height = Size::Fixed(_desc.height > 0.0f ? context.GetPixelGrid().SnapLength(_desc.height) : GetRowHeight(context)),
			.style = { .background = _desc.selected ? theme.selection : state.hovered || state.held ? theme.rowHovered : Transparent, .rounding = theme.rowRounding, .clip = true },
		}, id);
		context.PushId(_name);
	}

	TableRowScope::~TableRowScope()
	{
		if (columnCount > 0)
			context.CloseBox();
		context.PopId();
		context.CloseBox();
	}

	void TableRowScope::NextColumn()
	{
		RV_ASSERT(columnCount < table.columns.size() && "표의 열보다 칸이 많다");
		if (columnCount == table.columns.size())
			return;
		if (columnCount > 0)
			context.CloseBox();
		table.OpenCell(columnCount++, Transparent);
	}
}
