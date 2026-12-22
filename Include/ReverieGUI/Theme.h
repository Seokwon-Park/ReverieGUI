#pragma once
#include "ReverieGUI/Types.h"

namespace Reverie
{
	// 모든 위젯이 함께 쓰는 색과 크기. 바꾸면 그 뒤에 부르는 위젯부터 적용된다.
	//   context.GetTheme() = Theme::Light();
	//   context.GetTheme().accent = Color::FromBytes(90, 200, 130);
	struct Theme
	{
		// 앱이 만드는 상자용
		Color background = Color::FromBytes(23, 26, 33);
		Color panel = Color::FromBytes(38, 41, 52);
		Color border = Color::FromBytes(70, 76, 96);

		Color textDim = Color::FromBytes(160, 167, 184);         // 빈 칸의 안내 글자
		Color text = Color::FromBytes(235, 238, 245);
		Color accent = Color::FromBytes(112, 130, 240);           // 켜짐, 채워진 부분, 손잡이, 포커스
		Color selection = Color::FromBytes(62, 78, 160);          // 고른 글자의 배경

		// 누르는 위젯
		Color control = Color::FromBytes(70, 76, 96);
		Color controlHovered = Color::FromBytes(92, 100, 128);
		Color controlHeld = Color::FromBytes(112, 130, 240);

		// 값을 담는 칸
		Color field = Color::FromBytes(26, 28, 36);
		Color fieldHovered = Color::FromBytes(50, 54, 69);
		Color fieldHeld = Color::FromBytes(62, 68, 92);

		// 창의 제목 줄
		Color titleBar = Color::FromBytes(46, 50, 64);
		Color titleBarActive = Color::FromBytes(58, 66, 104);     // 마지막으로 누른 창

		float rounding = 6.0f;
		float paddingX = 8.0f;       // 위젯 테두리와 글자 사이
		float paddingY = 6.0f;
		float gap = 8.0f;            // 위젯 안의 라벨과 칸 사이
		float labelWidth = 100.0f;   // [라벨 | 칸]으로 그리는 위젯의 라벨 폭. 같아서 칸이 세로로 맞는다

		float scrollbarWidth = 10.0f;

		[[nodiscard]] static constexpr Theme Dark() { return {}; }
		[[nodiscard]] static constexpr Theme Light()
		{
			Theme theme;
			theme.background = Color::FromBytes(226, 229, 236);
			theme.panel = Color::FromBytes(247, 248, 251);
			theme.border = Color::FromBytes(184, 190, 204);
			theme.textDim = Color::FromBytes(96, 103, 120);
			theme.text = Color::FromBytes(30, 34, 44);
			theme.accent = Color::FromBytes(72, 92, 214);
			theme.selection = Color::FromBytes(176, 192, 248);
			theme.control = Color::FromBytes(214, 219, 230);
			theme.controlHovered = Color::FromBytes(198, 205, 222);
			theme.controlHeld = Color::FromBytes(164, 177, 240);
			theme.field = Color::FromBytes(226, 229, 236);
			theme.fieldHovered = Color::FromBytes(212, 217, 228);
			theme.fieldHeld = Color::FromBytes(196, 204, 230);
			theme.titleBar = Color::FromBytes(232, 235, 242);
			theme.titleBarActive = Color::FromBytes(200, 209, 244);
			return theme;
		}
	};
}
