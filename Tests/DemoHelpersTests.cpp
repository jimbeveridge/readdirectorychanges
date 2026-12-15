//	Characterization tests for the demo helpers in DemoHelpers.cpp.

#include "TestHarness.h"

#include <windows.h>

#include <cwchar>
#include <string>
#include <vector>

#include "DemoHelpers.h"

namespace
{
    // A scripted console: Peek returns one canned record, ReadLine returns a canned result.
    class CFakeConsoleInput : public IConsoleInput
    {
    public:
        bool Peek(INPUT_RECORD& rec) override
        {
            if (!peekResult)
                return false;
            rec = record;
            return true;
        }

        bool ReadLine(wchar_t* buf, size_t count) override
        {
            ++readLineCalls;
            if (!readLineResult)
                return false;
            wcscpy_s(buf, count, line.c_str());
            return true;
        }

        void Flush() override { ++flushCalls; }

        void SetKey(WORD vk)
        {
            record = {};
            record.EventType = KEY_EVENT;
            record.Event.KeyEvent.wVirtualKeyCode = vk;
        }

        bool peekResult = true;
        bool readLineResult = true;
        std::wstring line = L"line";
        INPUT_RECORD record{};
        int readLineCalls = 0;
        int flushCalls = 0;
    };
}

TEST(EscapeKeySetsTerminate)
{
    CFakeConsoleInput input;
    input.SetKey(VK_ESCAPE);
    bool bTerminate = false;
    std::wstring buf;

    bool result = TryGetKeyboardInput(input, bTerminate, buf);

    CHECK(!result);
    CHECK(bTerminate);
    CHECK_EQ(1, input.flushCalls);
}

TEST(TypedLineIsReturnedInBuffer)
{
    CFakeConsoleInput input;
    input.SetKey('C');
    input.line = L"C:\\foo";
    bool bTerminate = false;
    std::wstring buf;

    bool result = TryGetKeyboardInput(input, bTerminate, buf);

    CHECK(result);
    CHECK(!bTerminate);
    CHECK(buf == L"C:\\foo");
}

TEST(EmptyLineIsNotReturned)
{
    CFakeConsoleInput input;
    input.SetKey('C');
    input.line = L"";
    bool bTerminate = false;
    std::wstring buf;

    bool result = TryGetKeyboardInput(input, bTerminate, buf);

    CHECK(!result);
    CHECK(!bTerminate);
}

TEST(ExplainActionNamesTheAddedAction)
{
    CHECK(std::wstring(ExplainAction(FILE_ACTION_ADDED)) == L"Added");
}

TEST(GetWaitHandlesOmitsStdInWhenNotAConsole)
{
    wchar_t dir[MAX_PATH];
    wchar_t path[MAX_PATH];
    REQUIRE(::GetTempPathW(MAX_PATH, dir) != 0);
    REQUIRE(::GetTempFileNameW(dir, L"rdc", 0, path) != 0);
    HANDLE hFile = ::CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    REQUIRE(hFile != INVALID_HANDLE_VALUE);
    HANDLE hChanges = reinterpret_cast<HANDLE>(2);

    std::vector<HANDLE> handles = GetWaitHandles(hFile, hChanges);
    ::CloseHandle(hFile);

    REQUIRE(handles.size() == 1);
    CHECK(handles[0] == hChanges);
}

TEST(GetWaitHandlesReturnsChangesHandleFirst)
{
    // Needs a real console handle; the test runner may not have one (for example on CI).
    HANDLE hConsole = ::CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, 0, nullptr);
    if (hConsole == INVALID_HANDLE_VALUE)
    {
        printf("    skipped: no console\n");
        return;
    }
    HANDLE hChanges = reinterpret_cast<HANDLE>(2);

    std::vector<HANDLE> handles = GetWaitHandles(hConsole, hChanges);
    ::CloseHandle(hConsole);

    REQUIRE(handles.size() == 2);
    CHECK(handles[0] == hChanges);
    CHECK(handles[1] == hConsole);
}

TEST(GetEnvReturnsValueWithoutTrailingNul)
{
    const int rc = _wputenv_s(L"RDC_TEST_GETENV", L"abc");
    const std::wstring value = rc == 0 ? GetEnv(L"RDC_TEST_GETENV") : std::wstring();
    // Clear the variable before any check can stop the test.
    _wputenv_s(L"RDC_TEST_GETENV", L"");

    REQUIRE(rc == 0);
    CHECK_EQ(std::wstring(L"abc"), value);
}

TEST(GetEnvReturnsEmptyForUnsetVariable)
{
    REQUIRE(_wputenv_s(L"RDC_TEST_GETENV_UNSET", L"") == 0);

    CHECK_EQ(std::wstring(), GetEnv(L"RDC_TEST_GETENV_UNSET"));
}
