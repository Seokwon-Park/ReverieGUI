#include "ReverieGUI/DebugWindow.h"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "FontAtlas.h"
#include "Inspector.h"
#include "ReverieGUI/Context.h"
#include "ReverieGUI/ListRows.h"
#include "ReverieGUI/Popup.h"
#include "ReverieGUI/Tree.h"
#include "ReverieGUI/Window.h"
#include "WidgetStyle.h"

namespace Reverie
{
	namespace
	{
		constexpr KeyModifiers PickModifiers = { .ctrl = true, .shift = true };
		constexpr Key          PickKey = Key::C;

		template<typename... Args>
		std::string Format(const char* _format, Args... _args)
		{
			char buffer[160];
			std::snprintf(buffer, sizeof(buffer), _format, _args...);
			return buffer;
		}

		std::string FormatSize(const Size& _size)
		{
			if (_size.kind == Size::Kind::Fixed)
				return Format("Fixed %g", static_cast<double>(_size.value));
			std::string text = _size.kind == Size::Kind::Fit ? "Fit" : Format("Grow %g", static_cast<double>(_size.value));
			if (_size.min > 0.0f)
				text += Format(", min %g", static_cast<double>(_size.min));
			if (_size.max < Size::Unlimited)
				text += Format(", max %g", static_cast<double>(_size.max));
			return text;
		}

		std::string FormatLength(Vec2 _size) { return Format("%g x %g", static_cast<double>(_size.x), static_cast<double>(_size.y)); }

		// [이름 | 값]
		void AddField(Context& _context, std::string_view _name, std::string_view _value)
		{
			constexpr float NameWidth = 72.0f;

			const Theme& theme = _context.GetTheme();
			const BoxScope row(_context, { .width = Size::Grow(), .gap = theme.gap });
			{
				const BoxScope name(_context, { .width = Size::Fixed(NameWidth) });
				Text(_context, _name, theme.textDim);
			}
			TextWrapped(_context, _value);
		}

		void AddDetails(Context& _context, const Inspector& _inspector, const InspectedBox& _box)
		{
			if (_box.id != InvalidWidgetId)
			{
				AddField(_context, "Path", _inspector.GetPath(_box.id));
				AddField(_context, "ID", Format("0x%08X", static_cast<unsigned>(_box.id)));
			}
			else
			{
				AddField(_context, _box.isText ? "Text" : "Box", _box.isText ? std::string_view(_box.text) : std::string_view("No ID"));
			}

			const Rect& rect = _box.place.rect;
			const Rect& visible = _box.place.visible;
			AddField(_context, "Position", Format("%g, %g", static_cast<double>(rect.x), static_cast<double>(rect.y)));
			std::string size = FormatLength({ rect.w, rect.h });
			if (visible.IsEmpty())
				size += " (not visible)";
			else if (visible != rect)
				size += " (visible " + FormatLength({ visible.w, visible.h }) + ")";
			AddField(_context, "Size", size);

			if (!_box.isText)
			{
				const BoxDesc& desc = _box.desc;
				if (_box.place.content.x > rect.w || _box.place.content.y > rect.h)
					AddField(_context, "Content", FormatLength(_box.place.content));
				AddField(_context, "Width", FormatSize(desc.width));
				AddField(_context, "Height", FormatSize(desc.height));
				AddField(_context, "Children", Format("%d, %s, gap %g", _box.childCount, desc.direction == Direction::Row ? "row" : "column", static_cast<double>(desc.gap)));
				if (const Padding& padding = desc.padding; padding.left != 0.0f || padding.top != 0.0f || padding.right != 0.0f || padding.bottom != 0.0f)
				{
					AddField(_context, "Padding", Format("left %g, top %g, right %g, bottom %g", static_cast<double>(padding.left), static_cast<double>(padding.top),
						static_cast<double>(padding.right), static_cast<double>(padding.bottom)));
				}
			}

			std::string state = _box.isDisabled ? "disabled" : _box.isWidget ? "widget" : "";
			const auto addState = [&](bool _on, std::string_view _name)
			{
				if (_on && _box.id != InvalidWidgetId)
					state += (state.empty() ? "" : ", ") + std::string(_name);
			};
			addState(_context.GetHoveredId() == _box.id, "hovered");
			addState(_context.GetActiveId() == _box.id, "pressed");
			addState(_context.GetFocusId() == _box.id, "focused");
			if (!state.empty())
				AddField(_context, "State", state);
		}
	}

	// ---------------------------------------------------------------- Context가 하는 일

	void Context::RecordLabel(std::string_view _label, WidgetId _id) const
	{
		inspector->AddLabel(_label, _id, idStack.back());
	}

	bool Context::IsPicking() const { return inspector != nullptr && inspector->picking; }
	std::string Context::GetIdPath(WidgetId _id) const { return inspector != nullptr ? inspector->GetPath(_id) : std::string(); }

	WidgetId Context::GetInspectedId() const
	{
		const InspectedBox* box = inspector != nullptr ? inspector->Find(inspector->selected).box : nullptr;
		return box != nullptr ? box->id : InvalidWidgetId;
	}

	bool Context::UpdatePicking()
	{
		if (inspector == nullptr)
			return false;
		if (inspector->calledFrame + 1 < frameCount)
		{
			inspector.reset();    // 디버그 창이 닫혔다
			return false;
		}

		inspector->marked = InvalidWidgetId;
		std::erase_if(input.keyboard, [this](const KeyboardEvent& _event)
		{
			const auto* key = std::get_if<KeyEvent>(&_event);
			const bool starts = key != nullptr && key->key == PickKey && key->modifiers == PickModifiers;
			const bool stops = key != nullptr && key->key == Key::Escape && inspector->picking;
			if (stops || (starts && !key->repeated))
				inspector->picking = starts && !inspector->picking;
			return starts || stops;
		});
		if (!inspector->picking)
			return false;

		const std::uint64_t lastFrame = frameCount - 1;
		if (input.mouseInside)
		{
			// 모달 창의 뒤에 있는 것도 고를 수 있다
			const auto isUnderMouse = [&](const PopupState& _popup)
			{
				const auto window = windows.find(_popup.id);
				return window != windows.end() && window->second.lastFrame == lastFrame && window->second.hitRect.Contains(input.mousePosition);
			};
			const auto popup = std::find_if(popups.rbegin(), popups.rend(), isUnderMouse);
			const WidgetId target = popup != popups.rend() ? popup->id : FindWindowAt(input.mousePosition, lastFrame);
			if (const InspectedBox* box = target != inspector->window ? inspector->FindAt(target, input.mousePosition).box : nullptr)
				inspector->marked = box->key;
		}
		if (input.IsPressed(MouseButton::Left))
		{
			inspector->picking = false;
			if (inspector->marked != InvalidWidgetId)
			{
				inspector->selected = inspector->marked;
				inspector->revealing = true;
				if (windows.at(inspector->window).behindTab)
					RaiseWindow(inspector->window);
			}
		}
		return true;
	}

	// 고르는 동안에는 이름과 크기도 함께 적는다
	void Context::DrawInspectedMark()
	{
		constexpr float Thickness = 2.0f;

		inspector->markList.Reset(atlas->GetWhitePixel(), GetDisplayRect(), pixels);
		const auto [place, box] = inspector->FindInCurrent(inspector->marked);
		if (box == nullptr || box->place.visible.IsEmpty())
			return;

		// 앱의 창 밖으로 나간 것은 그 OS 창에 그려야 보인다
		WindowState* window = place->window != InvalidWidgetId ? &windows.at(place->window) : nullptr;
		const bool detached = window != nullptr && window->detached;
		DrawList& list = detached ? window->drawList : inspector->markList;
		const Rect area = detached ? window->shown : GetDisplayRect();
		const Rect& rect = box->place.visible;
		list.AddRectFilled(rect, Color::FromBytes(theme.accent.R(), theme.accent.G(), theme.accent.B(), 40));
		list.AddRect(rect, theme.accent, 0.0f, Thickness);
		if (!inspector->picking || defaultFont == nullptr)
			return;

		const std::string text = inspector->GetName(*box) + "  " + FormatLength({ box->place.rect.w, box->place.rect.h });
		const Vec2 size = defaultFont->MeasureText(text);
		const float width = size.x + theme.paddingX * 2.0f;
		const float height = size.y + theme.paddingY;
		const float below = rect.Bottom() + Thickness;
		const float x = std::max(area.x, std::min(rect.x, area.Right() - width));
		const float y = below + height <= area.Bottom() ? below : std::max(area.y, rect.y - Thickness - height);
		const Rect tag = { pixels.Snap(x), pixels.Snap(y), width, height };
		list.AddRectFilled(tag, theme.panel);
		list.AddRect(tag, theme.accent);
		list.AddText(*defaultFont, { tag.x + theme.paddingX, tag.y + theme.paddingY * 0.5f }, theme.text, text);
	}

	// ---------------------------------------------------------------- 창

	void DebugWindow(Context& _context, const DebugWindowDesc& _desc)
	{
		if (_context.inspector == nullptr)
			_context.inspector = std::make_unique<Inspector>();
		Inspector& inspector = *_context.inspector;
		inspector.calledFrame = _context.GetFrameCount();
		inspector.window = _context.GetId(_desc.title);

		const WindowScope window(_context, _desc.title, { .rect = _desc.rect, .minSize = { 300, 320 }, .open = _desc.open });
		if (!window)
			return;

		const Theme& theme = _context.GetTheme();
		const std::vector<InspectedLayout>& layouts = inspector.GetLayouts();
		std::size_t boxCount = 0;
		for (const InspectedLayout& layout : layouts)
			boxCount += layout.boxes.size();

		// 지난 프레임의 모든 것을 합친 값이라 이 창도 들어 있다. 상자의 수에는 이 창이 없다
		const double milliseconds = static_cast<double>(inspector.frameTime) * 1000.0;
		Text(_context, Format("%.2f ms (%.0f FPS)   scale %.0f%%", milliseconds, milliseconds > 0.0 ? 1000.0 / milliseconds : 0.0, static_cast<double>(_context.GetScale()) * 100.0));
		Text(_context, Format("%u draw calls   %u vertices   %zu boxes", inspector.drawCalls, inspector.vertices, boxCount));

		if (Button(_context, inspector.picking ? "Click a widget, or press Esc###Pick" : "Pick a widget###Pick", Size::Grow()))
			inspector.picking = true;
		Tooltip(_context, "Click anything on the screen to find it here. To pick inside a menu, open it first and press Ctrl+Shift+C.");

		// 트리의 줄은 모두 같은 ID 범위에 있다. 이름이 바뀌어도 같은 줄이게 key로 구별한다
		constexpr std::string_view ListName = "Boxes";
		const WidgetId listId = _context.GetId(ListName);
		const auto getMarker = [](const InspectedBox& _box) { return Format("###%08X", static_cast<unsigned>(_box.key)); };
		const auto getRowId = [&](const InspectedBox& _box) { return HashId(getMarker(_box), listId); };

		const InspectedPlace selected = inspector.Find(inspector.selected);
		if (inspector.revealing && selected.box != nullptr)
		{
			for (int i = selected.box->parent; i >= 0; i = selected.layout->boxes[static_cast<std::size_t>(i)].parent)
				_context.SetExpanded(getRowId(selected.layout->boxes[static_cast<std::size_t>(i)]), true);
		}

		struct Row
		{
			const InspectedBox* box = nullptr;
			int                 depth = 0;
			int                 parentRow = -1;
		};
		std::vector<Row> rows;
		std::vector<int> openRows;    // 상자마다 펼쳐져 있으면 그 줄의 번호, 아니면 -1
		int selectedRow = -1;
		for (const InspectedLayout& layout : layouts)
		{
			openRows.assign(layout.boxes.size(), -1);
			for (std::size_t i = 0; i < layout.boxes.size(); ++i)
			{
				const InspectedBox& box = layout.boxes[i];
				const int parentRow = box.parent >= 0 ? openRows[static_cast<std::size_t>(box.parent)] : -1;
				if (box.parent >= 0 && parentRow < 0)
					continue;
				const int row = static_cast<int>(rows.size());
				if (box.key == inspector.selected)
					selectedRow = row;
				rows.push_back({ &box, parentRow >= 0 ? rows[static_cast<std::size_t>(parentRow)].depth + 1 : 0, parentRow });
				if (box.childCount > 0 && _context.IsExpanded(getRowId(box)))
					openRows[i] = row;
			}
		}

		if (inspector.revealing && selectedRow >= 0)
		{
			const float height = _context.GetPixelGrid().SnapLength(GetRowHeight(_context));
			const float viewHeight = _context.GetLayoutRect(listId).value_or(LayoutRect{}).rect.h;
			_context.SetScroll(listId, std::max(0.0f, (static_cast<float>(selectedRow) + 0.5f) * height - viewHeight * 0.5f));
		}
		inspector.revealing = false;

		{
			const ScrollScope list(_context, ListName, { .style = { .background = theme.field, .border = theme.border, .rounding = theme.rounding } });
			for (const int i : ListRows(_context, static_cast<int>(rows.size()), { .selected = selectedRow }))
			{
				const Row& row = rows[static_cast<std::size_t>(i)];
				const TreeScope node(_context, inspector.GetName(*row.box) + getMarker(*row.box),
				{
					.selected = i == selectedRow,
					.leaf = row.box->childCount == 0,
					.depth = row.depth,
					.parentRow = row.parentRow,
				});
				if (node.IsClicked())
					inspector.selected = row.box->key;
				if (!inspector.picking && _context.GetHoveredId() == node.GetId())
					inspector.marked = row.box->key;
			}
		}

		const BoxScope details(_context, { .width = Size::Grow(), .direction = Direction::Column, .gap = 2.0f });
		if (selected.box != nullptr)
			AddDetails(_context, inspector, *selected.box);
		else
			Text(_context, inspector.selected == InvalidWidgetId ? "Nothing selected" : "The selected box is no longer drawn", theme.textDim);
	}
}
