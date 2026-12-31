#include "LayoutTree.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "ReverieGUI/Core.h"
#include "ReverieGUI/DrawList.h"
#include "ReverieGUI/Font.h"
#include "ReverieGUI/Utf8.h"

namespace Reverie
{
	namespace
	{
		constexpr int X = 0;
		constexpr int Y = 1;

		int         MainAxis(const BoxDesc& _desc) { return _desc.direction == Direction::Row ? X : Y; }
		const Size& SizeOf(const BoxDesc& _desc, int _axis) { return _axis == X ? _desc.width : _desc.height; }
		Align       AlignOf(const BoxDesc& _desc, int _axis) { return _axis == X ? _desc.alignX : _desc.alignY; }
		float       PaddingStart(const BoxDesc& _desc, int _axis) { return _axis == X ? _desc.padding.left : _desc.padding.top; }

		float PaddingSum(const BoxDesc& _desc, int _axis)
		{
			return _axis == X ? _desc.padding.left + _desc.padding.right : _desc.padding.top + _desc.padding.bottom;
		}

		// 자리가 모자라면 항상 앞쪽에 붙인다. 가운데 정렬한 긴 글자도 첫 글자부터 보인다.
		float AlignOffset(Align _align, float _freeSpace)
		{
			if (_freeSpace <= 0.0f || _align == Align::Start)
				return 0.0f;
			return _align == Align::Center ? _freeSpace * 0.5f : _freeSpace;
		}

		// 크기가 아니라 양쪽 경계를 반올림한다. 맞닿은 상자 사이에 틈이나 겹침이 생기지 않는다.
		float SnapToPixel(float _value) { return std::floor(_value + 0.5f); }

		Rect Union(const Rect& _a, const Rect& _b)
		{
			const float left = std::min(_a.x, _b.x);
			const float top = std::min(_a.y, _b.y);
			return { left, top, std::max(_a.Right(), _b.Right()) - left, std::max(_a.Bottom(), _b.Bottom()) - top };
		}

		bool Covers(const Rect& _outer, const Rect& _inner)
		{
			return _inner.x >= _outer.x && _inner.y >= _outer.y && _inner.Right() <= _outer.Right() && _inner.Bottom() <= _outer.Bottom();
		}

		// _width를 넘는 줄에 '\n'을 넣는다. 공백에서 끊고, 한 단어가 한 줄보다 길면 글자 사이에서 끊는다.
		void WrapText(Font& _font, std::string_view _text, float _width, std::string& _result)
		{
			_result.clear();
			float       lineWidth = 0.0f;
			std::size_t breakIndex = std::string::npos;   // 이 줄의 마지막 공백
			float       widthPastBreak = 0.0f;            // 그 공백까지의 폭

			for (std::size_t offset = 0; offset < _text.size();)
			{
				const std::size_t begin = offset;
				const char32_t codepoint = DecodeUtf8(_text, offset);
				const std::string_view bytes = _text.substr(begin, offset - begin);

				if (codepoint == U'\n')
				{
					_result += '\n';
					lineWidth = 0.0f;
					breakIndex = std::string::npos;
					continue;
				}

				const float advance = _font.GetGlyph(codepoint).advance;
				if (codepoint == U' ')
				{
					// 줄 끝의 공백은 넘쳐도 보이지 않으므로 다음 줄로 보내지 않는다
					breakIndex = _result.size();
					_result += ' ';
					lineWidth += advance;
					widthPastBreak = lineWidth;
					continue;
				}

				if (lineWidth + advance > _width && breakIndex != std::string::npos)
				{
					_result[breakIndex] = '\n';
					lineWidth -= widthPastBreak;
					breakIndex = std::string::npos;
				}
				if (lineWidth + advance > _width && lineWidth > 0.0f)
				{
					_result += '\n';
					lineWidth = 0.0f;
				}
				_result += bytes;
				lineWidth += advance;
			}
		}
	}

	// ---------------------------------------------------------------- 선언

	BoxDesc LayoutTree::ToPixels(const BoxDesc& _desc) const
	{
		if (pixels.scale == 1.0f)
			return _desc;

		const auto toSize = [this](Size _size)
		{
			if (_size.kind == Size::Kind::Fixed)
				return Size::Fixed(pixels.ToPixelLength(_size.value));
			_size.min = pixels.ToPixelLength(_size.min);
			if (_size.max < Size::Unlimited)
				_size.max = std::max(_size.min, std::floor(pixels.ToPixel(_size.max)));    // 올리면 화면 끝에 맞춘 팝업이 넘친다
			return _size;
		};
		BoxDesc desc = _desc;
		desc.width = toSize(_desc.width);
		desc.height = toSize(_desc.height);
		for (float* length : { &desc.padding.left, &desc.padding.top, &desc.padding.right, &desc.padding.bottom, &desc.gap })
			*length = pixels.ToPixelLength(*length);
		return desc;
	}

	void LayoutTree::Begin(WidgetId _id, const Rect& _rect, const BoxDesc& _desc, const PixelGrid& _pixels)
	{
		pixels = _pixels;
		nodes.clear();
		openStack.clear();
		drawings.clear();
		textBuffer.clear();
		place = nullptr;

		Open(_id, _desc, 1.0f);
		const Rect rect = pixels.ToPixels(_rect);
		nodes[0].desc.width = Size::Fixed(rect.w);
		nodes[0].desc.height = Size::Fixed(rect.h);
		nodes[0].position[X] = rect.x;
		nodes[0].position[Y] = rect.y;
	}

	void LayoutTree::BeginFloating(WidgetId _id, const BoxDesc& _desc, PlaceFunction _place, const PixelGrid& _pixels)
	{
		Begin(_id, {}, {}, _pixels);
		nodes[0].desc = ToPixels(_desc);
		place = std::move(_place);
	}

	int LayoutTree::Append(Node&& _node)
	{
		const int index = static_cast<int>(nodes.size());
		if (!openStack.empty())
		{
			_node.parent = openStack.back();
			Node& parent = nodes[_node.parent];
			if (parent.lastChild >= 0)
				nodes[parent.lastChild].next = index;
			else
				parent.firstChild = index;
			parent.lastChild = index;
			++parent.childCount;
		}
		nodes.push_back(std::move(_node));
		return index;
	}

	void LayoutTree::Open(WidgetId _id, const BoxDesc& _desc, float _opacity)
	{
		RV_ASSERT(_desc.width.min <= _desc.width.max && _desc.height.min <= _desc.height.max);
		RV_ASSERT((_desc.width.kind != Size::Kind::Grow || _desc.width.value > 0.0f) && "Grow의 비율은 0보다 커야 한다");
		RV_ASSERT((_desc.height.kind != Size::Kind::Grow || _desc.height.value > 0.0f) && "Grow의 비율은 0보다 커야 한다");

		Node node;
		node.id = _id;
		node.desc = ToPixels(_desc);
		node.opacity = _opacity;
		const int index = Append(std::move(node));
		openStack.push_back(index);
	}

	void LayoutTree::Close()
	{
		RV_ASSERT(openStack.size() > 1 && "OpenBox보다 CloseBox를 많이 불렀다");
		if (openStack.size() > 1)
			openStack.pop_back();
	}

	void LayoutTree::AddText(Font& _font, std::string_view _text, Color _color, bool _wrap, float _opacity)
	{
		Node node;
		node.font = &_font;
		node.textBegin = textBuffer.size();
		node.textLength = _text.size();
		node.textColor = _color;
		node.wrap = _wrap;
		node.opacity = _opacity;
		if (_wrap)
			node.desc.width = Size::Grow();
		textBuffer += _text;
		Append(std::move(node));
	}

	void LayoutTree::SetDrawing(DrawFunction _draw)
	{
		Node& node = nodes[openStack.back()];
		RV_ASSERT(node.drawing < 0 && "상자마다 그리기 함수는 하나만 쓸 수 있다");
		node.drawing = static_cast<int>(drawings.size());
		drawings.push_back(std::move(_draw));
	}

	void LayoutTree::SetScroll(float _offset)
	{
		Node& node = nodes[openStack.back()];
		node.scrolls = true;
		node.scroll = _offset;
	}

	// ---------------------------------------------------------------- 계산

	// 글자가 몇 줄이 되는지는 폭이 정해져야 알 수 있어서 가로를 끝낸 뒤 세로를 계산한다
	void LayoutTree::Compute()
	{
		MeasurePass(X);
		GrowPass(X);
		WrapPass();
		MeasurePass(Y);
		GrowPass(Y);
		if (place)
		{
			const Vec2 position = place({ nodes[0].size[X] / pixels.scale, nodes[0].size[Y] / pixels.scale });
			nodes[0].position[X] = pixels.ToPixel(position.x);
			nodes[0].position[Y] = pixels.ToPixel(position.y);
		}
		PositionPass();
	}

	// 자식부터: 내용의 크기를 부모로 더해 올라간다
	void LayoutTree::MeasurePass(int _axis)
	{
		for (std::size_t i = nodes.size(); i-- > 0;)
		{
			Node& node = nodes[i];
			float content = 0.0f;
			float contentMin = 0.0f;

			if (node.font != nullptr)
			{
				const Vec2 text = node.font->MeasureText(GetText(node));
				content = pixels.ToPixel(_axis == X ? text.x : text.y);
				contentMin = _axis == X && node.wrap ? 0.0f : content;
			}
			else
			{
				const bool isMain = MainAxis(node.desc) == _axis;
				for (int child = node.firstChild; child >= 0; child = nodes[child].next)
				{
					content = isMain ? content + nodes[child].size[_axis] : std::max(content, nodes[child].size[_axis]);
					contentMin = isMain ? contentMin + nodes[child].minSize[_axis] : std::max(contentMin, nodes[child].minSize[_axis]);
				}

				const float gaps = isMain && node.childCount > 1 ? node.desc.gap * static_cast<float>(node.childCount - 1) : 0.0f;
				content += gaps + PaddingSum(node.desc, _axis);
				contentMin = PaddingSum(node.desc, _axis) + (node.desc.style.clip ? 0.0f : contentMin + gaps);
			}

			const Size& rule = SizeOf(node.desc, _axis);
			switch (rule.kind)
			{
			case Size::Kind::Fixed:
				node.size[_axis] = node.minSize[_axis] = std::max(0.0f, rule.value);
				break;
			case Size::Kind::Fit:
				node.size[_axis] = node.minSize[_axis] = std::clamp(content, rule.min, rule.max);
				break;
			case Size::Kind::Grow:
				// 실제 크기는 GrowPass가 정한다. 여기의 size는 부모가 Fit일 때 부모의 크기를 정하는 데 쓰인다.
				node.minSize[_axis] = std::clamp(contentMin, rule.min, rule.max);
				node.size[_axis] = std::clamp(content, rule.min, rule.max);
				break;
			}
		}
	}

	// 부모부터: 정해진 부모의 크기를 Grow 자식에게 나눠 준다
	void LayoutTree::GrowPass(int _axis)
	{
		for (const Node& node : nodes)
		{
			if (node.childCount == 0)
				continue;

			if (MainAxis(node.desc) == _axis)
			{
				ShareSpace(node, _axis);
				continue;
			}

			const float inner = node.size[_axis] - PaddingSum(node.desc, _axis);
			for (int child = node.firstChild; child >= 0; child = nodes[child].next)
			{
				const Size& rule = SizeOf(nodes[child].desc, _axis);
				if (rule.kind == Size::Kind::Grow)
					nodes[child].size[_axis] = std::clamp(inner, nodes[child].minSize[_axis], rule.max);
			}
		}
	}

	// 비율대로 나누고, 최소나 최대에 걸린 자식은 고정한 뒤 나머지끼리 다시 나눈다.
	// 최소와 최대에 걸린 자식이 섞여 있을 때 둘 다 고정하면 공간이 남거나 넘친다.
	// 그래서 CSS flexbox처럼 전체를 더 많이 벗어나게 만든 쪽만 고정한다.
	void LayoutTree::ShareSpace(const Node& _parent, int _axis)
	{
		float space = _parent.size[_axis] - PaddingSum(_parent.desc, _axis) - _parent.desc.gap * static_cast<float>(_parent.childCount - 1);
		growers.clear();
		for (int child = _parent.firstChild; child >= 0; child = nodes[child].next)
		{
			if (SizeOf(nodes[child].desc, _axis).kind == Size::Kind::Grow)
				growers.push_back(child);
			else
				space -= nodes[child].size[_axis];
		}

		while (!growers.empty())
		{
			float totalWeight = 0.0f;
			for (int child : growers)
				totalWeight += SizeOf(nodes[child].desc, _axis).value;

			const auto shareOf = [&](int _child) { return space * (SizeOf(nodes[_child].desc, _axis).value / totalWeight); };
			float excess = 0.0f;
			for (int child : growers)
			{
				Node& node = nodes[child];
				node.size[_axis] = std::clamp(shareOf(child), node.minSize[_axis], SizeOf(node.desc, _axis).max);
				excess += node.size[_axis] - shareOf(child);
			}
			if (excess == 0.0f)
				return;

			const auto isFixed = [&](int _child)
			{
				const float difference = nodes[_child].size[_axis] - shareOf(_child);
				return excess > 0.0f ? difference > 0.0f : difference < 0.0f;
			};
			float used = 0.0f;
			for (int child : growers)
				used += isFixed(child) ? nodes[child].size[_axis] : 0.0f;
			if (std::erase_if(growers, isFixed) == 0)   // 크기에 NaN이 섞이면 아무도 고정되지 않는다
				return;
			space -= used;
		}
	}

	void LayoutTree::WrapPass()
	{
		for (Node& node : nodes)
		{
			if (node.font == nullptr || !node.wrap)
				continue;

			WrapText(*node.font, GetText(node), node.size[X], wrapped);
			node.textBegin = textBuffer.size();
			node.textLength = wrapped.size();
			textBuffer += wrapped;
		}
	}

	void LayoutTree::PositionPass()
	{
		for (Node& node : nodes)
		{
			const float left = SnapToPixel(node.position[X]);
			const float top = SnapToPixel(node.position[Y]);
			node.rect = { left, top, SnapToPixel(node.position[X] + node.size[X]) - left, SnapToPixel(node.position[Y] + node.size[Y]) - top };
			node.bounds = node.rect;
			node.result.rect = pixels.FromPixels(node.rect);

			const int main = MainAxis(node.desc);
			const int cross = 1 - main;
			const float innerMain = node.size[main] - PaddingSum(node.desc, main);
			const float innerCross = node.size[cross] - PaddingSum(node.desc, cross);

			float used = node.desc.gap * static_cast<float>(std::max(0, node.childCount - 1));
			float widest = 0.0f;
			for (int child = node.firstChild; child >= 0; child = nodes[child].next)
			{
				used += nodes[child].size[main];
				widest = std::max(widest, nodes[child].size[cross]);
			}
			const float contentMain = used + PaddingSum(node.desc, main);
			const float contentCross = widest + PaddingSum(node.desc, cross);
			const Vec2 content = main == X ? Vec2{ contentMain, contentCross } : Vec2{ contentCross, contentMain };
			node.result.content = { content.x / pixels.scale, content.y / pixels.scale };

			// 내용이 줄어든 바로 그 프레임에 자른다. 정수로 밀어야 글자가 번지지 않는다.
			node.scroll = std::clamp(node.scroll, 0.0f, std::max(0.0f, content.y - node.rect.h) / pixels.scale);
			const float scroll[2] = { 0.0f, SnapToPixel(node.scroll * pixels.scale) };

			float cursor = node.position[main] + PaddingStart(node.desc, main) + AlignOffset(AlignOf(node.desc, main), innerMain - used) - scroll[main];
			for (int child = node.firstChild; child >= 0; child = nodes[child].next)
			{
				nodes[child].position[main] = cursor;
				nodes[child].position[cross] = node.position[cross] + PaddingStart(node.desc, cross)
					+ AlignOffset(AlignOf(node.desc, cross), innerCross - nodes[child].size[cross]) - scroll[cross];
				cursor += nodes[child].size[main] + node.desc.gap;
			}
		}

		for (std::size_t i = nodes.size(); i-- > 1;)
		{
			Node& parent = nodes[nodes[i].parent];
			parent.bounds = Union(parent.bounds, nodes[i].desc.style.clip ? nodes[i].rect : nodes[i].bounds);
		}
	}

	// ---------------------------------------------------------------- 그리기

	void LayoutTree::Draw(DrawList& _drawList)
	{
		const float opacity = _drawList.GetOpacity();
		if (!nodes.empty())
			DrawNode(0, _drawList);
		_drawList.SetOpacity(opacity);
		drawings.clear();   // 캡처한 것을 다음 프레임까지 붙잡지 않는다
	}

	void LayoutTree::DrawNode(int _index, DrawList& _drawList)
	{
		// 스크롤로 밀려난 것은 자식까지 통째로 건너뛴다. 처음 보이는 글자도 그때 굽는다.
		Node& node = nodes[_index];
		if (node.bounds.Intersect(pixels.ToPixels(_drawList.GetClipRect())).IsEmpty())
			return;

		const Rect& rect = node.result.rect;
		const BoxStyle& style = node.desc.style;
		node.result.visible = rect.Intersect(_drawList.GetClipRect());
		_drawList.SetOpacity(node.opacity);

		if (node.font != nullptr)
		{
			_drawList.AddText(*node.font, { rect.x, rect.y }, node.textColor, GetText(node));
			return;
		}

		_drawList.AddRectFilled(rect, style.background, style.rounding);
		_drawList.AddRect(rect, style.border, style.rounding, style.borderThickness);

		// 클립을 걸면 드로우 콜이 나뉘므로 실제로 넘칠 때만 건다
		const bool clips = style.clip && !Covers(node.rect, node.bounds);
		if (clips)
			_drawList.PushClipRect(rect);
		if (node.drawing >= 0)
			drawings[node.drawing](_drawList, rect);
		for (int child = node.firstChild; child >= 0; child = nodes[child].next)
			DrawNode(child, _drawList);
		if (clips)
			_drawList.PopClipRect();
	}
}
