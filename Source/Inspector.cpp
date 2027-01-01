#include "Inspector.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <utility>

#include "LayoutTree.h"

namespace Reverie
{
	namespace
	{
		BoxDesc FromPixels(const BoxDesc& _desc, float _scale)
		{
			BoxDesc desc = _desc;
			for (Size* size : { &desc.width, &desc.height })
			{
				if (size->kind == Size::Kind::Fixed)
					size->value /= _scale;
				size->min /= _scale;
				if (size->max < Size::Unlimited)
					size->max /= _scale;
			}
			for (float* length : { &desc.padding.left, &desc.padding.top, &desc.padding.right, &desc.padding.bottom, &desc.gap })
				*length /= _scale;
			return desc;
		}

		std::string ToHex(WidgetId _id)
		{
			char buffer[16];
			std::snprintf(buffer, sizeof(buffer), "0x%08X", static_cast<unsigned>(_id));
			return buffer;
		}
	}

	// ---------------------------------------------------------------- 적기

	void Inspector::AddLabel(std::string_view _label, WidgetId _id, WidgetId _parent)
	{
		Label& label = labels[_id];
		if (label.text == _label && label.parent == _parent)
			return;    // 거의 언제나 지난 프레임과 같다
		label.text = _label;
		label.parent = _parent;
	}

	// 위젯이 자기에게 딸린 것의 ID를 바로 만든 것은 이름이 적히지 않는다
	void Inspector::GuessLabel(WidgetId _id)
	{
		constexpr std::array<std::string_view, 5> Parts = { "##Title", "##Close", "##Scrollbar", "##Popup", "##Border" };

		if (labels.contains(_id))
			return;
		Label guessed;    // 찾지 못해도 적어 둬서 매 프레임 다시 찾지 않는다
		for (const auto& [parent, label] : labels)
		{
			for (const std::string_view part : Parts)
			{
				if (!label.text.empty() && HashId(part, parent) == _id)
					guessed = { std::string(part), parent };
			}
		}
		labels.emplace(_id, std::move(guessed));
	}

	void Inspector::AddLayout(WidgetId _window, const LayoutTree& _tree, float _scale)
	{
		const std::vector<LayoutTree::Node>& nodes = _tree.GetNodes();
		InspectedLayout& layout = nextLayouts.emplace_back();
		layout.window = _window;
		layout.boxes.reserve(nodes.size());
		for (const LayoutTree::Node& node : nodes)
		{
			InspectedBox box;
			box.id = box.key = node.id;
			box.parent = node.parent;
			if (node.parent >= 0)
			{
				InspectedBox& parent = layout.boxes[static_cast<std::size_t>(node.parent)];
				if (box.id == InvalidWidgetId)
					box.key = HashId(static_cast<std::uint64_t>(parent.childCount), HashId("##InspectedChild", parent.key));
				++parent.childCount;
			}
			box.desc = FromPixels(node.desc, _scale);
			box.place = node.result;
			box.isText = node.font != nullptr;
			if (box.isText)
				box.text = _tree.GetText(node);
			if (const auto widget = widgets.find(node.id); node.id != InvalidWidgetId && widget != widgets.end())
			{
				box.isWidget = true;
				box.isDisabled = widget->second;
			}
			if (node.id != InvalidWidgetId)
				GuessLabel(node.id);
			layout.boxes.push_back(std::move(box));
		}
	}

	void Inspector::EndFrame()
	{
		layouts.swap(nextLayouts);
		nextLayouts.clear();
		widgets.clear();
	}

	// ---------------------------------------------------------------- 읽기

	InspectedPlace Inspector::Find(const std::vector<InspectedLayout>& _layouts, WidgetId _key)
	{
		if (_key == InvalidWidgetId)
			return {};
		for (const InspectedLayout& layout : _layouts)
			for (const InspectedBox& box : layout.boxes)
				if (box.key == _key)
					return { &layout, &box };
		return {};
	}

	InspectedPlace Inspector::FindAt(WidgetId _window, Vec2 _position) const
	{
		// 나중에 선언한 것이 위에 그려진다
		for (auto layout = layouts.rbegin(); layout != layouts.rend(); ++layout)
		{
			if (layout->window != _window)
				continue;
			for (auto box = layout->boxes.rbegin(); box != layout->boxes.rend(); ++box)
			{
				if (!box->place.visible.Contains(_position))
					continue;
				for (const InspectedBox* outer = &*box; ; outer = &layout->boxes[static_cast<std::size_t>(outer->parent)])
				{
					if (outer->isWidget)
						return { &*layout, outer };
					if (outer->parent < 0)
						return { &*layout, &*box };
				}
			}
		}
		return {};
	}

	std::string_view Inspector::GetLabel(WidgetId _id) const
	{
		const auto found = labels.find(_id);
		return found != labels.end() ? std::string_view(found->second.text) : std::string_view();
	}

	std::string Inspector::GetPath(WidgetId _id) const
	{
		constexpr int MaxDepth = 64;    // 해시가 겹쳐 돌고 돌아도 끝난다

		std::string path;
		for (int depth = 0; _id != InvalidWidgetId && depth < MaxDepth; ++depth)
		{
			const auto found = labels.find(_id);
			const bool known = found != labels.end() && !found->second.text.empty();
			path.insert(0, (known ? found->second.text : ToHex(_id)) + (path.empty() ? "" : " / "));
			_id = known ? found->second.parent : InvalidWidgetId;
		}
		return path;
	}

	std::string Inspector::GetName(const InspectedBox& _box) const
	{
		if (_box.id == InvalidWidgetId)
		{
			if (!_box.isText)
				return _box.desc.direction == Direction::Row ? "[row]" : "[column]";
			const std::string_view text = _box.text;
			return '"' + std::string(GetVisiblePart(text.substr(0, text.find('\n')))) + '"';
		}

		const std::string_view label = GetLabel(_box.id);
		if (label.empty())
			return ToHex(_box.id);

		// "Save##Menu"는 "Save (Menu)", "##Body"는 "(Body)"
		const std::string_view visible = GetVisiblePart(label);
		std::string_view hidden = label.substr(visible.size());
		hidden.remove_prefix(std::min(hidden.find_first_not_of('#'), hidden.size()));
		std::string name(visible);
		if (!hidden.empty())
			name += (name.empty() ? "(" : " (") + std::string(GetVisiblePart(hidden)) + ")";
		return name;
	}
}
