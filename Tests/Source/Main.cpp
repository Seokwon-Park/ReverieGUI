// 사용법
//   ReverieGUI.Tests.exe            모든 테스트 실행
//   ReverieGUI.Tests.exe Rect.      이름에 "Rect."가 들어간 테스트만 실행
#include "TestFramework.h"

int main(int _argc, char** _argv)
{
	const char* filter = (_argc > 1) ? _argv[1] : nullptr;
	return Reverie::Test::RunAllTests(filter);
}
