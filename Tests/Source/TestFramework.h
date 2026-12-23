// Tests/Source/TestFramework.h
// 아주 작은 테스트 프레임워크. DreamSTL/Tests의 것을 복사하고 SKIP을 더했다 (레포를 단독으로 빌드하려고 복사해 둔다).
//
//   TEST(Rect, ContainsTopLeft)
//   {
//       const Reverie::Rect rect = { 0, 0, 10, 10 };
//       REQUIRE(!rect.IsEmpty());           // 실패하면 이 테스트만 즉시 종료
//       CHECK(rect.Contains({ 0, 0 }));     // 실패해도 계속 진행
//   }
//
// TEST로 만든 함수는 프로그램 시작 시 자동으로 목록에 등록되고,
// main에서 RunAllTests()를 부르면 전부 실행된다.
#pragma once
#include <cstdio>
#include <cstring>
#include <vector>

namespace Reverie::Test
{
	using TestFunc = void (*)();

	struct TestCase
	{
		const char* suite;
		const char* name;
		TestFunc func;
	};

	// 함수 안 static: 다른 .cpp의 전역 초기화 순서와 상관없이 안전하게 쓸 수 있다.
	inline std::vector<TestCase>& Registry()
	{
		static std::vector<TestCase> tests;
		return tests;
	}

	// 지금 실행 중인 테스트에서 실패한 CHECK 개수
	inline int& CurrentFailures()
	{
		static int failures = 0;
		return failures;
	}

	// SKIP을 부른 이유. 부르지 않았으면 nullptr
	inline const char*& SkipReason()
	{
		static const char* reason = nullptr;
		return reason;
	}

	struct Registrar
	{
		Registrar(const char* _suite, const char* _name, TestFunc _func)
		{
			Registry().push_back({ _suite, _name, _func });
		}
	};

	inline void ReportFailure(const char* _expr, const char* _file, int _line)
	{
		std::printf("    FAILED: %s\n      at %s:%d\n", _expr, _file, _line);
		++CurrentFailures();
	}

	// _filter가 있으면 "Suite.Name"에 그 문자열이 들어간 테스트만 실행
	inline int RunAllTests(const char* _filter = nullptr)
	{
		int passed = 0;
		int failed = 0;
		int skipped = 0;
		char fullName[256];

		for (const TestCase& test : Registry())
		{
			std::snprintf(fullName, sizeof(fullName), "%s.%s", test.suite, test.name);
			if (_filter != nullptr && std::strstr(fullName, _filter) == nullptr)
				continue;

			CurrentFailures() = 0;
			SkipReason() = nullptr;
			test.func();

			if (CurrentFailures() == 0 && SkipReason() != nullptr)
			{
				std::printf("[ SKIP ] %s (%s)\n", fullName, SkipReason());
				++skipped;
			}
			else if (CurrentFailures() == 0)
			{
				std::printf("[ PASS ] %s\n", fullName);
				++passed;
			}
			else
			{
				std::printf("[ FAIL ] %s\n", fullName);
				++failed;
			}
		}

		std::printf("\n%d passed, %d failed, %d skipped\n", passed, failed, skipped);
		return failed == 0 ? 0 : 1;
	}
}

#define RV_TEST_CONCAT_INNER(a, b) a##b
#define RV_TEST_CONCAT(a, b) RV_TEST_CONCAT_INNER(a, b)

// TEST(Suite, Name) { ... }
// 1) 테스트 함수를 선언하고  2) 등록용 전역 객체를 만들고  3) 함수 본문을 뒤에 붙인다.
#define TEST(_suite, _name)                                                              \
	static void RV_TEST_CONCAT(Test_##_suite##_, _name)();                               \
	static ::Reverie::Test::Registrar RV_TEST_CONCAT(Registrar_##_suite##_, _name)(     \
		#_suite, #_name, &RV_TEST_CONCAT(Test_##_suite##_, _name));                      \
	static void RV_TEST_CONCAT(Test_##_suite##_, _name)()

// 실패해도 테스트를 계속 진행
#define CHECK(_expr)                                                         \
	do                                                                       \
	{                                                                        \
		if (!(_expr))                                                        \
			::Reverie::Test::ReportFailure(#_expr, __FILE__, __LINE__);     \
	} while (0)

// 실패하면 이 테스트 함수에서 바로 return (뒤 코드가 의미 없을 때)
#define REQUIRE(_expr)                                                       \
	do                                                                       \
	{                                                                        \
		if (!(_expr))                                                        \
		{                                                                    \
			::Reverie::Test::ReportFailure(#_expr, __FILE__, __LINE__);     \
			return;                                                          \
		}                                                                    \
	} while (0)

// 이 PC에서는 할 수 없는 테스트를 건너뛴다. 통과로 세지 않는다.
#define SKIP(_reason)                                                        \
	do                                                                       \
	{                                                                        \
		::Reverie::Test::SkipReason() = _reason;                             \
		return;                                                              \
	} while (0)
