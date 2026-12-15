//	A minimal test harness with no external dependencies.
//
//	Each test runs on its own thread with a timeout, so a test that hangs
//	(for example, a destructor that never returns) is reported as a failure
//	instead of hanging the whole run. Crashes (SEH exceptions), C++
//	exceptions and CRT debug assertions (_ASSERTE) are also reported as
//	failures of the test that caused them.
//
//	Usage:
//		TEST(QueueReturnsItemsInOrder) { CHECK_EQ(1, 1); }
//
//	Run all tests:              ReadDirectoryChangesTests.exe
//	Run tests matching a name:  ReadDirectoryChangesTests.exe Queue

#pragma once

#include <functional>
#include <sstream>
#include <string>

namespace TestHarness
{
    using TestFunction = void (*)();

    struct Registrar
    {
        Registrar(const char* name, TestFunction fn, unsigned timeoutMs);
    };

    // Records a failure in the currently running test.
    void Fail(const char* file, int line, const std::string& message);

    // Thrown by REQUIRE to stop the current test.
    struct AbortTest
    {
    };

    template <typename T>
    std::string Describe(const T& value)
    {
        std::ostringstream s;
        s << value;
        return s.str();
    }

    std::string Describe(const std::wstring& value);
    std::string Describe(const wchar_t* value);
}

#define TEST_TIMEOUT_MS 10000

#define TEST_WITH_TIMEOUT(name, timeoutMs)                                                    \
    static void name();                                                                       \
    static TestHarness::Registrar name##_registrar(#name, &name, timeoutMs);                  \
    static void name()

#define TEST(name) TEST_WITH_TIMEOUT(name, TEST_TIMEOUT_MS)

#define CHECK(cond)                                                                           \
    do                                                                                        \
    {                                                                                         \
        if (!(cond))                                                                          \
            TestHarness::Fail(__FILE__, __LINE__, "CHECK(" #cond ") failed");                 \
    } while (0)

#define CHECK_EQ(expected, actual)                                                            \
    do                                                                                        \
    {                                                                                         \
        const auto& e_ = (expected);                                                          \
        const auto& a_ = (actual);                                                            \
        if (!(e_ == a_))                                                                      \
            TestHarness::Fail(__FILE__, __LINE__,                                             \
                "CHECK_EQ(" #expected ", " #actual ") failed: expected "                      \
                    + TestHarness::Describe(e_) + ", got " + TestHarness::Describe(a_));      \
    } while (0)

#define REQUIRE(cond)                                                                         \
    do                                                                                        \
    {                                                                                         \
        if (!(cond))                                                                          \
        {                                                                                     \
            TestHarness::Fail(__FILE__, __LINE__, "REQUIRE(" #cond ") failed");               \
            throw TestHarness::AbortTest();                                                   \
        }                                                                                     \
    } while (0)
