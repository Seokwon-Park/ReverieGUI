#pragma once
#include <cstdint>
#include <string_view>

namespace Reverie
{
	// 위젯을 프레임이 바뀌어도 알아보기 위한 번호. 라벨과 바깥 ID를 섞은 해시다.
	using WidgetId = std::uint32_t;

	inline constexpr WidgetId InvalidWidgetId = 0;

	// FNV-1a. 0은 "없음"으로 쓰므로 나오지 않게 한다.
	[[nodiscard]] constexpr WidgetId HashId(std::string_view _text, WidgetId _seed)
	{
		WidgetId hash = 2166136261u ^ _seed;
		for (char c : _text)
		{
			hash ^= static_cast<unsigned char>(c);
			hash *= 16777619u;
		}
		return hash != InvalidWidgetId ? hash : 1u;
	}

	[[nodiscard]] constexpr WidgetId HashId(std::uint64_t _value, WidgetId _seed)
	{
		WidgetId hash = 2166136261u ^ _seed;
		for (int shift = 0; shift < 64; shift += 8)
		{
			hash ^= static_cast<unsigned char>(_value >> shift);
			hash *= 16777619u;
		}
		return hash != InvalidWidgetId ? hash : 1u;
	}

	// 라벨에서 ID로 쓰는 부분.
	//   "Save"          전체
	//   "Save##Menu"    전체. ## 뒤는 화면에 보이지 않아 같은 글자를 구별할 때 쓴다
	//   "Count 3###Hit" "###Hit"만. 글자가 바뀌어도 같은 위젯이다
	[[nodiscard]] constexpr std::string_view GetIdPart(std::string_view _label)
	{
		const std::size_t marker = _label.find("###");
		return marker == std::string_view::npos ? _label : _label.substr(marker);
	}

	// 라벨에서 화면에 보이는 부분. 처음 나오는 ## 앞까지다.
	[[nodiscard]] constexpr std::string_view GetVisiblePart(std::string_view _label)
	{
		return _label.substr(0, _label.find("##"));
	}
}
