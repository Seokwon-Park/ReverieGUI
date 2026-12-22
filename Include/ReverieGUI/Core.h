#pragma once
#include <cassert>

// 다른 assert를 쓰려면 ReverieGUI 헤더보다 먼저 RV_ASSERT를 정의한다
#ifndef RV_ASSERT
	#define RV_ASSERT(expr) assert(expr)
#endif
