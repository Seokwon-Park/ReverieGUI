#include "DockTree.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

#include "ReverieGUI/Core.h"

namespace Reverie
{
	namespace
	{
		float GetStart(const Rect& _rect, bool _isRow) { return _isRow ? _rect.x : _rect.y; }
		float GetLength(const Rect& _rect, bool _isRow) { return _isRow ? _rect.w : _rect.h; }
		float GetLength(Vec2 _size, bool _isRow) { return _isRow ? _size.x : _size.y; }

		struct Share
		{
			float weight = 0.0f;
			float min = 0.0f;
			float size = 0.0f;
			bool  fixed = false;
		};

		// 비율대로 나누되 최소보다 작아지는 칸은 최소로 고정하고 나머지끼리 다시 나눈다
		void ShareSpace(std::vector<Share>& _shares, float _space)
		{
			float totalMin = 0.0f;
			for (const Share& share : _shares)
				totalMin += share.min;
			if (totalMin >= _space)
			{
				// 모두 최소로도 들어가지 않는다. 밖으로 넘치지 않게 함께 줄인다.
				for (Share& share : _shares)
					share.size = totalMin > 0.0f ? share.min * _space / totalMin : 0.0f;
				return;
			}

			for (bool again = true; again;)
			{
				again = false;
				float space = _space;
				float totalWeight = 0.0f;
				for (const Share& share : _shares)
				{
					space -= share.fixed ? share.min : 0.0f;
					totalWeight += share.fixed ? 0.0f : share.weight;
				}
				for (Share& share : _shares)
				{
					share.size = share.fixed ? share.min : space * (share.weight / totalWeight);
					if (!share.fixed && share.size < share.min)
						share.fixed = again = true;
				}
			}
		}
	}

	// ---------------------------------------------------------------- 배치

	void DockTree::Set(const DockNode& _layout)
	{
		std::vector<WidgetId> used;
		root = Build(_layout, used);
		splitters.clear();
		neighbors.clear();
	}

	DockTree::Node DockTree::Build(const DockNode& _source, std::vector<WidgetId>& _used)
	{
		// 저장한 파일에서 온 값일 수 있다
		constexpr float MaxWeight = 1.0e6f;
		const float weight = _source.weight > 0.0f ? std::min(_source.weight, MaxWeight) : 1.0f;    // NaN도 거른다

		Node node;
		node.weight = weight;
		if (!_source.windows.empty())
		{
			for (const WidgetId window : _source.windows)
			{
				if (window == InvalidWidgetId || std::ranges::find(_used, window) != _used.end())
					continue;
				_used.push_back(window);
				node.windows.push_back(window);
			}
			if (!node.windows.empty())
				node.selected = std::ranges::find(node.windows, _source.selected) != node.windows.end() ? _source.selected : node.windows.front();
			return node;
		}

		node.direction = _source.direction;
		for (const DockNode& source : _source.children)
		{
			Node child = Build(source, _used);
			if (child.windows.empty() && child.children.empty())
				continue;
			if (!child.windows.empty() || child.direction != node.direction)
			{
				node.children.push_back(std::move(child));
				continue;
			}

			// 가로 안의 가로는 한 줄로 편다. 차지하던 크기는 그대로다.
			float total = 0.0f;
			for (const Node& grandchild : child.children)
				total += grandchild.weight;
			for (Node& grandchild : child.children)
			{
				grandchild.weight *= child.weight / total;
				node.children.push_back(std::move(grandchild));
			}
		}

		if (node.children.size() == 1)
		{
			Node only = std::move(node.children.front());
			only.weight = weight;
			return only;
		}
		return node;
	}

	DockNode DockTree::Get() const { return Export(root); }

	DockNode DockTree::Export(const Node& _node)
	{
		DockNode result;
		result.windows = _node.windows;
		result.selected = _node.selected;
		result.direction = _node.direction;
		result.weight = _node.weight;
		for (const Node& child : _node.children)
			result.children.push_back(Export(child));
		return result;
	}

	const DockTree::Node* DockTree::FindNode(const Node& _node, WidgetId _window)
	{
		if (_window == InvalidWidgetId)
			return nullptr;
		if (std::ranges::find(_node.windows, _window) != _node.windows.end())
			return &_node;
		for (const Node& child : _node.children)
			if (const Node* found = FindNode(child, _window))
				return found;
		return nullptr;
	}

	std::optional<Rect> DockTree::FindRect(WidgetId _window) const
	{
		const Node* node = FindNode(root, _window);
		return node != nullptr && std::ranges::find(node->tabs, _window) != node->tabs.end() ? std::optional(node->rect) : std::nullopt;
	}

	WidgetId DockTree::GetFrontTab(WidgetId _window) const
	{
		const Node* node = FindNode(root, _window);
		return node != nullptr ? node->front : InvalidWidgetId;
	}

	std::span<const WidgetId> DockTree::GetTabs(WidgetId _window) const
	{
		const Node* node = FindNode(root, _window);
		return node != nullptr ? std::span<const WidgetId>(node->tabs) : std::span<const WidgetId>();
	}

	bool DockTree::IsSelected(WidgetId _window) const
	{
		const Node* node = FindNode(root, _window);
		return node != nullptr && node->selected == _window;
	}

	const DockTree::Node* DockTree::FindNodeAt(const Node& _node, Vec2 _point)
	{
		if (!_node.visible || !_node.rect.Contains(_point))
			return nullptr;
		if (!_node.windows.empty())
			return &_node;
		for (const Node& child : _node.children)
			if (const Node* found = FindNodeAt(child, _point))
				return found;
		return nullptr;    // 칸 사이다
	}

	std::optional<DockTree::Cell> DockTree::FindCell(Vec2 _point) const
	{
		const Node* node = FindNodeAt(root, _point);
		return node != nullptr ? std::optional(Cell{ node->front, node->rect }) : std::nullopt;
	}

	void DockTree::Select(WidgetId _window)
	{
		if (Node* node = FindNode(_window))
			node->selected = _window;
	}

	void DockTree::MoveTab(WidgetId _window, WidgetId _to)
	{
		Node* node = FindNode(_window);
		RV_ASSERT(node != nullptr && node == FindNode(_to));
		const auto from = std::ranges::find(node->windows, _window);
		const auto to = std::ranges::find(node->windows, _to);
		if (from < to)
			std::rotate(from, from + 1, to + 1);
		else
			std::rotate(to, from, from + 1);
	}

	void DockTree::Remove(WidgetId _window)
	{
		Node* node = FindNode(_window);
		if (node == nullptr)
			return;
		const auto next = node->windows.erase(std::ranges::find(node->windows, _window));
		if (node->selected == _window && !node->windows.empty())
			node->selected = next != node->windows.end() ? *next : node->windows.back();
		Set(Get());    // 빈 칸을 버린다
	}

	void DockTree::Insert(WidgetId _window, WidgetId _target, DockSide _side)
	{
		RV_ASSERT(_window != InvalidWidgetId && _window != _target);
		Remove(_window);

		Node* target = _target != InvalidWidgetId ? FindNode(_target) : &root;
		RV_ASSERT(target != nullptr && "배치에 없는 창의 옆에 붙이려고 했다");
		if (target == nullptr)
			return;

		if (_side == DockSide::Center)
		{
			RV_ASSERT(!target->windows.empty() && "창이 있는 칸에만 탭으로 겹칠 수 있다");
			target->windows.push_back(_window);
			target->selected = _window;
			return;
		}

		const float share = _target != InvalidWidgetId ? 0.5f : 0.25f;
		Node added;
		added.windows = { _window };
		added.weight = share;

		// 두 칸으로 나눈 것을 그 자리에 넣는다. 부모와 방향이 같거나 target이 비어 있으면 Set이 정리한다.
		Node split;
		split.direction = _side == DockSide::Left || _side == DockSide::Right ? Direction::Row : Direction::Column;
		split.weight = target->weight;
		target->weight = 1.0f - share;
		const bool isFirst = _side == DockSide::Left || _side == DockSide::Top;
		split.children.push_back(isFirst ? std::move(added) : std::move(*target));
		split.children.push_back(isFirst ? std::move(*target) : std::move(added));
		*target = std::move(split);
		Set(Get());
	}

	// ---------------------------------------------------------------- 놓기

	void DockTree::ClearRects()
	{
		Measure(root, 0.0f, [](WidgetId) { return std::nullopt; });
		splitters.clear();
		neighbors.clear();
	}

	void DockTree::Arrange(const Rect& _rect, float _gap, const MeasureWindow& _measure, const PixelGrid& _pixels)
	{
		pixels = _pixels;
		splitters.clear();
		neighbors.clear();
		space = _rect;
		Measure(root, _gap, _measure);
		if (root.visible)
			Place(root, _rect, _gap, InvalidWidgetId);
	}

	// 자식부터: 보이는 창과 최소 크기를 모은다
	void DockTree::Measure(Node& _node, float _gap, const MeasureWindow& _measure)
	{
		_node.minSize = {};
		if (!_node.windows.empty())
		{
			// 고른 탭이 닫혀 있으면 가장 가까운 오른쪽, 없으면 왼쪽의 탭이 보인다
			_node.tabs.clear();
			_node.front = InvalidWidgetId;
			bool passed = false;
			bool decided = false;
			for (const WidgetId window : _node.windows)
			{
				const std::optional<Vec2> size = _measure(window);
				passed |= window == _node.selected;
				if (!size)
					continue;
				_node.tabs.push_back(window);
				_node.minSize = { std::max(_node.minSize.x, size->x), std::max(_node.minSize.y, size->y) };    // 탭을 바꿔도 크기가 그대로다
				if (!decided)
					_node.front = window;
				decided = passed;
			}
			_node.visible = !_node.tabs.empty();
			return;
		}

		_node.visible = false;
		const bool isRow = _node.direction == Direction::Row;
		float main = 0.0f;
		float cross = 0.0f;
		for (Node& child : _node.children)
		{
			Measure(child, _gap, _measure);
			if (!child.visible)
				continue;
			main += GetLength(child.minSize, isRow) + (_node.visible ? _gap : 0.0f);
			cross = std::max(cross, GetLength(child.minSize, !isRow));
			_node.visible = true;
		}
		_node.minSize = isRow ? Vec2{ main, cross } : Vec2{ cross, main };
	}

	// 부모부터: 보이는 자식끼리 자리를 나눈다
	void DockTree::Place(Node& _node, const Rect& _rect, float _gap, WidgetId _id)
	{
		_node.rect = _rect;
		if (!_node.windows.empty())
			return;

		const bool isRow = _node.direction == Direction::Row;
		std::vector<std::size_t> shown;
		std::vector<Share> shares;
		for (std::size_t i = 0; i < _node.children.size(); ++i)
		{
			const Node& child = _node.children[i];
			if (!child.visible)
				continue;
			shown.push_back(i);
			shares.push_back({ .weight = child.weight, .min = GetLength(child.minSize, isRow) });
		}
		const float gaps = _gap * static_cast<float>(shown.size() - 1);
		ShareSpace(shares, std::max(0.0f, GetLength(_rect, isRow) - gaps));

		// 양 끝을 반올림해야 오차가 쌓이지 않는다
		float cursor = GetStart(_rect, isRow);
		float previousEnd = 0.0f;
		for (std::size_t i = 0; i < shown.size(); ++i)
		{
			const float begin = pixels.Snap(cursor);
			const float end = pixels.Snap(cursor + shares[i].size);
			const auto slice = [&](float _begin, float _end) { return isRow ? Rect{ _begin, _rect.y, _end - _begin, _rect.h } : Rect{ _rect.x, _begin, _rect.w, _end - _begin }; };

			const WidgetId childId = HashId(static_cast<std::uint64_t>(shown[i]), _id);
			if (i > 0)
			{
				splitters.push_back({ .id = HashId("##Splitter", childId), .direction = _node.direction, .rect = slice(previousEnd, begin) });
				neighbors.push_back({ .parent = &_node, .before = shown[i - 1], .after = shown[i] });
			}
			Place(_node.children[shown[i]], slice(begin, end), _gap, childId);
			previousEnd = end;
			cursor += shares[i].size + _gap;
		}
	}

	void DockTree::MoveSplitter(std::size_t _index, float _position)
	{
		RV_ASSERT(_index < splitters.size());
		const bool isRow = splitters[_index].direction == Direction::Row;
		Node& parent = *neighbors[_index].parent;
		Node& before = parent.children[neighbors[_index].before];
		Node& after = parent.children[neighbors[_index].after];

		const float oldSize = GetLength(before.rect, isRow);
		const float total = oldSize + GetLength(after.rect, isRow);
		const float min = GetLength(before.minSize, isRow);
		const float max = total - GetLength(after.minSize, isRow);
		if (min > max)
			return;
		const float size = std::clamp(pixels.Snap(_position - GetStart(before.rect, isRow)), min, max);
		if (size == oldSize)
			return;

		// 최소에 걸린 칸은 비율과 크기가 다르다. 보이는 칸의 비율을 지금 크기에 맞춰야 두 칸만 바뀐다.
		// 합은 그대로 두어서 닫혀 있는 칸이 돌아올 때의 크기에 영향을 주지 않는다.
		float totalWeight = 0.0f;
		float totalSize = 0.0f;
		for (const Node& child : parent.children)
		{
			totalWeight += child.visible ? child.weight : 0.0f;
			totalSize += child.visible ? GetLength(child.rect, isRow) : 0.0f;
		}
		for (Node& child : parent.children)
		{
			if (!child.visible)
				continue;
			const float length = &child == &before ? size : &child == &after ? total - size : GetLength(child.rect, isRow);
			child.weight = std::max(length, 1.0f) * totalWeight / totalSize;    // 0이 되면 다시 커질 수 없다
		}
	}
}
