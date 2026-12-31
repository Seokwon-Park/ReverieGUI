#pragma once
#include "ReverieGUI/Types.h"

namespace Reverie
{
	// 모든 위젯이 함께 쓰는 색과 크기. 바꾸면 그 뒤에 부르는 위젯부터 적용된다.
	//   context.GetTheme() = Theme::Light();
	//   context.GetTheme().accent = Color::FromBytes(90, 200, 130);
	// 일부 위젯에만 적용하려면 ThemeScope를 쓴다.
	struct Theme
	{
		// 회색에는 색을 섞지 않고, 강조색은 고른 것과 입력 중인 것에만 쓴다. 작업하는 내용보다 UI가 튀지 않게 하려는 것이다.

		// 앱이 만드는 상자용
		Color background = Color::FromBytes(28, 28, 28);
		Color panel = Color::FromBytes(54, 54, 54);
		Color border = Color::FromBytes(31, 31, 31);              // 면보다 어두워서 칸이 파인 것처럼 보인다

		Color textDim = Color::FromBytes(158, 158, 158);         // 빈 칸의 안내 글자, 누르지 않은 창의 제목
		Color text = Color::FromBytes(214, 214, 214);
		Color accent = Color::FromBytes(94, 142, 196);            // 채워진 부분, 포커스
		Color selection = Color::FromBytes(56, 92, 134);          // 고른 줄과 고른 글자의 배경
		Color rowHovered = Color::FromBytes(72, 72, 72);          // 목록에서 마우스 아래의 줄

		// 누르는 위젯
		Color control = Color::FromBytes(82, 82, 82);
		Color controlHovered = Color::FromBytes(98, 98, 98);
		Color controlHeld = Color::FromBytes(66, 66, 66);

		// 값을 담는 칸
		Color field = Color::FromBytes(40, 40, 40);
		Color fieldHovered = Color::FromBytes(46, 46, 46);
		Color fieldHeld = Color::FromBytes(34, 34, 34);

		// 창의 제목 줄과 접는 구역의 제목
		Color titleBar = Color::FromBytes(42, 42, 42);            // 탭이 놓이는 띠도 이 색이다
		Color titleBarActive = Color::FromBytes(68, 68, 68);      // 마지막으로 누른 창
		Color header = Color::FromBytes(66, 66, 66);

		Color modalDim = Color::FromBytes(0, 0, 0, 110);          // 모달 창의 뒤쪽을 덮는다

		float rounding = 2.0f;           // 상자보다 크면 반원까지만 둥글어진다
		float rowRounding = 2.0f;        // 트리, 목록, 메뉴의 줄
		float borderThickness = 1.0f;    // 0이면 테두리가 없다
		float paddingX = 6.0f;           // 위젯 테두리와 글자 사이
		float paddingY = 3.0f;
		float gap = 6.0f;                // 위젯 안의 라벨과 칸 사이
		float labelWidth = 100.0f;       // [라벨 | 칸]으로 그리는 위젯의 라벨 폭. 같아서 칸이 세로로 맞는다
		float indent = 16.0f;            // 트리의 한 단계. 화살표의 폭이기도 해서 자식의 화살표가 부모의 글자 아래에 온다

		float sliderTrackHeight = 4.0f;
		float sliderHandleWidth = 6.0f;
		float sliderHandleHeight = 16.0f;
		float scrollbarWidth = 10.0f;
		float splitterSize = 1.0f;       // 붙은 창 사이의 간격
		float splitterGrabSize = 7.0f;   // 그 간격을 마우스로 잡을 수 있는 폭. 간격보다 넓으면 양쪽 창의 가장자리에서도 잡힌다

		float modalPadding = 12.0f;      // 모달 창의 테두리와 내용 사이
		float modalGap = 12.0f;          // 모달 창에 세로로 놓은 것 사이
		float modalButtonWidth = 80.0f;  // ModalButton의 최소 폭. 글자가 길면 넓어진다

		float disabledOpacity = 0.5f;    // DisabledScope 안의 것을 그릴 때 곱하는 불투명도
		float tooltipDelay = 0.5f;       // 마우스를 올리고 툴팁이 뜰 때까지의 초
		float submenuDelay = 0.2f;       // 마우스를 올리고 하위 메뉴가 열리거나 닫힐 때까지의 초

		[[nodiscard]] constexpr bool operator==(const Theme&) const = default;

		[[nodiscard]] static constexpr Theme Dark() { return {}; }
		[[nodiscard]] static constexpr Theme Light()
		{
			Theme theme;
			theme.background = Color::FromBytes(176, 176, 176);
			theme.panel = Color::FromBytes(204, 204, 204);
			theme.border = Color::FromBytes(146, 146, 146);
			theme.textDim = Color::FromBytes(76, 76, 76);
			theme.text = Color::FromBytes(24, 24, 24);
			theme.accent = Color::FromBytes(52, 112, 176);
			theme.selection = Color::FromBytes(150, 186, 224);
			theme.rowHovered = Color::FromBytes(220, 220, 220);
			theme.control = Color::FromBytes(226, 226, 226);
			theme.controlHovered = Color::FromBytes(240, 240, 240);
			theme.controlHeld = Color::FromBytes(182, 182, 182);
			theme.field = Color::FromBytes(238, 238, 238);
			theme.fieldHovered = Color::FromBytes(246, 246, 246);
			theme.fieldHeld = Color::FromBytes(230, 230, 230);
			theme.titleBar = Color::FromBytes(188, 188, 188);
			theme.titleBarActive = Color::FromBytes(218, 218, 218);
			theme.header = Color::FromBytes(216, 216, 216);
			return theme;
		}
	};
}
