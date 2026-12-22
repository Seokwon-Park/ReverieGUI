// 사용법
//   ReverieGUI.Tests.exe            모든 테스트 실행
//   ReverieGUI.Tests.exe Rect.      이름에 "Rect."가 들어간 테스트만 실행
#include <cstdlib>

#include "TestFramework.h"

int main(int _argc, char** _argv)
{
#if defined(_MSC_VER)
	// assert가 걸리면 대화상자를 띄우고 기다리지 말고 바로 실패로 끝낸다
	_set_error_mode(_OUT_TO_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif

	const char* filter = (_argc > 1) ? _argv[1] : nullptr;
	return Reverie::Test::RunAllTests(filter);
}
