#pragma once
#include "ReverieGUI/Context.h"

namespace Reverie::Test
{
	// 테스트는 위젯이 놓인 좌표를 숫자로 적는다. 기본 테마의 여백을 다듬어도 깨지지 않도록 크기를 여기서 고정한다.
	struct TestContext : Context
	{
		TestContext()
		{
			Theme& sizes = GetTheme();
			sizes.rounding = 6.0f;
			sizes.rowRounding = 4.0f;
			sizes.borderThickness = 1.0f;
			sizes.paddingX = 8.0f;
			sizes.paddingY = 6.0f;
			sizes.gap = 8.0f;
			sizes.labelWidth = 100.0f;
			sizes.indent = 16.0f;
			sizes.sliderTrackHeight = 4.0f;
			sizes.sliderHandleWidth = 6.0f;
			sizes.sliderHandleHeight = 16.0f;
			sizes.scrollbarWidth = 10.0f;
			sizes.splitterSize = 4.0f;
			sizes.splitterGrabSize = 4.0f;
			sizes.modalPadding = 12.0f;
			sizes.modalGap = 12.0f;
			sizes.modalButtonWidth = 80.0f;
			sizes.tooltipDelay = 0.5f;
			sizes.submenuDelay = 0.2f;
		}
	};
}
