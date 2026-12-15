//	Characterization tests for the demo helpers in DemoHelpers.cpp.

#include "TestHarness.h"

#include <windows.h>

#include <cwchar>
#include <string>
#include <string.h>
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

TEST(GetWaitHandlesReturnsChangesHandleFirst)
{
    HANDLE hStdIn = reinterpret_cast<HANDLE>(1);
    HANDLE hChanges = reinterpret_cast<HANDLE>(2);

    std::vector<HANDLE> handles = GetWaitHandles(hStdIn, hChanges);

    REQUIRE(handles.size() == 2);
    CHECK(handles[0] == hChanges);
    CHECK(handles[1] == hStdIn);
}
