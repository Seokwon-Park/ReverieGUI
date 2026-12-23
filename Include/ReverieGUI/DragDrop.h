#pragma once
#include <any>
#include <functional>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

#include "ReverieGUI/Context.h"

namespace Reverie
{
	// 끌어서 놓기. 끌 수 있는 위젯과 받는 위젯의 바로 뒤에 부른다. 무엇을 끄는지는 값의 타입으로 구별한다.
	//
	//   struct EntityDrag { int index; };
	//
	//   const TreeScope node(context, entity.name);
	//   DragSource(context, EntityDrag{ index }, entity.name);
	//   if (const auto dropped = DropTarget<EntityDrag>(context))
	//       moves.push_back({ dropped->index, index });      // 목록을 도는 중이므로 다 그린 뒤에 옮긴다
	//
	// 창이 달라도 되고, 3픽셀 넘게 움직여야 시작되므로 누르기와 함께 쓸 수 있다. 끌고 나서 떼면 클릭이 아니다.
	// Esc를 누르거나, 끄는 위젯이 사라지거나, 받는 곳이 아닌 데서 떼면 아무 일도 없다.
	// BeginLayout이나 창, 팝업 안에 놓인 위젯에만 쓸 수 있다.

	// 바로 앞의 위젯을 끌 수 있게 한다. _label은 끄는 동안 마우스 옆에 보인다.
	// 끌어서 값을 바꾸는 Slider나 DragFloat에는 쓰지 않는다.
	template<typename T>
	void DragSource(Context& _context, T _value, std::string_view _label)
	{
		static_assert(!std::is_same_v<T, std::string_view> && !std::is_same_v<T, const char*>, "놓을 때까지 글자가 남아 있어야 한다. std::string으로 준다");
		const WidgetId id = _context.GetLastWidgetId();
		if (id != InvalidWidgetId && id == _context.GetActiveId())
			_context.SetDragSource(std::any(std::move(_value)), _label);
	}

	// 끌고 있는 T. 없거나 다른 타입이면 nullptr. 놓을 수 있는 곳을 미리 표시할 때 쓴다.
	template<typename T>
	[[nodiscard]] const T* GetDragged(const Context& _context)
	{
		return _context.IsDragging() ? std::any_cast<T>(&_context.GetDragValue()) : nullptr;
	}

	// _id인 상자나 위젯 위에 T를 놓은 프레임에만 그 값을 돌려준다. 그 전까지는 놓을 수 있다는 표시를 한다.
	// _accepts가 false면 받지 않는다. 자기 자신에게는 언제나 놓을 수 없다.
	// 겹쳐 있으면 나중에 부른 것이 받는다. 그것이 거절해도 뒤에 있는 것이 대신 받지는 않는다.
	// 앞의 것이 다른 타입만 받으면 지나쳐서 뒤의 것이 받는다.
	// 그래서 목록 전체가 받게 하려면 목록의 줄보다 먼저 부른다.
	template<typename T>
	[[nodiscard]] std::optional<T> DropTarget(Context& _context, WidgetId _id, const std::function<bool(const T&)>& _accepts = {})
	{
		if (!_context.IsDropHovered(_id, typeid(T)))
			return std::nullopt;
		const T* value = GetDragged<T>(_context);
		if (value == nullptr || (_accepts && !_accepts(*value)) || !_context.AcceptDrop(_id))
			return std::nullopt;
		return *value;
	}

	// 바로 앞의 위젯이 받는다
	template<typename T>
	[[nodiscard]] std::optional<T> DropTarget(Context& _context, const std::function<bool(const T&)>& _accepts = {})
	{
		return DropTarget<T>(_context, _context.GetLastWidgetId(), _accepts);
	}
}
