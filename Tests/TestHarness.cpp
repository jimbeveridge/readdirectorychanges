//	Test runner for TestHarness.h. See that file for an overview.

#include <windows.h>

#include <crtdbg.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <mutex>
#include <string>
#include <vector>

#include "TestHarness.h"

namespace TestHarness
{
    namespace
    {
        struct TestCase
        {
            const char* name;
            TestFunction fn;
            unsigned timeoutMs;
        };

        // The state of one test run. It is heap-allocated and deliberately
        // leaked if the test times out, because the hung thread still uses it.
        struct TestContext
        {
            TestFunction fn{};
            std::mutex lock;
            std::vector<std::string> failures;
        };

        std::vector<TestCase>& Tests()
        {
            static std::vector<TestCase> tests;
            return tests;
        }

        thread_local TestContext* t_pContext = nullptr;

        // The test that is running now, for reports from other threads
        // (CRT asserts on a worker thread, std::terminate).
        std::atomic<TestContext*> g_pCurrent{nullptr};
        std::atomic<const char*> g_pCurrentName{nullptr};

        void Record(TestContext* pContext, const std::string& message)
        {
            if (!pContext)
            {
                fprintf(stderr, "  (outside a test) %s\n", message.c_str());
                return;
            }
            std::lock_guard<std::mutex> guard(pContext->lock);
            pContext->failures.push_back(message);
        }

        TestContext* CurrentContext()
        {
            return t_pContext ? t_pContext : g_pCurrent.load();
        }

        // CRT debug reports (_ASSERTE, _CrtDbgReport) become test failures
        // instead of modal dialogs.
        int __cdecl CrtReportHook(int reportType, char* message, int* returnValue)
        {
            if (reportType == _CRT_WARN)
                return FALSE;
            std::string text = message ? message : "";
            while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
                text.pop_back();
            text = (reportType == _CRT_ASSERT ? "CRT assertion: " : "CRT error: ") + text;
            // Failed STL checks (_STL_VERIFY) fast-fail the process right
            // after this report, so the recorded failure is never printed.
            // Print it now too, so the run shows why it died.
            const char* name = g_pCurrentName.load();
            fprintf(stderr, "  %s (while running %s)\n", text.c_str(), name ? name : "(no test)");
            fflush(stderr);
            Record(CurrentContext(), text);
            *returnValue = 0; // Don't break into the debugger.
            return TRUE;      // Handled; no dialog.
        }

        void OnTerminate()
        {
            const char* name = g_pCurrentName.load();
            fprintf(stderr, "FATAL: std::terminate called while running %s\n", name ? name : "(no test)");
            fflush(stderr);
            _exit(3);
        }

        void RunBody(TestContext* pContext)
        {
            try
            {
                pContext->fn();
            }
            catch (const AbortTest&)
            {
            }
            catch (const std::exception& e)
            {
                Record(pContext, std::string("unhandled C++ exception: ") + e.what());
            }
            catch (...)
            {
                Record(pContext, "unhandled C++ exception");
            }
        }

        DWORD SehFilter(DWORD code, TestContext* pContext)
        {
            char buf[64];
            sprintf_s(buf, "crashed with SEH exception 0x%08lX", code);
            Record(pContext, buf);
            return EXCEPTION_EXECUTE_HANDLER;
        }

        // No C++ objects in this function, so __try can be used with /EHsc.
        DWORD WINAPI TestThreadProc(LPVOID arg)
        {
            TestContext* pContext = static_cast<TestContext*>(arg);
            t_pContext = pContext;
            __try
            {
                RunBody(pContext);
            }
            __except (SehFilter(GetExceptionCode(), pContext))
            {
            }
            return 0;
        }

        // Returns true if the test passed.
        bool RunTest(const TestCase& test)
        {
            printf("[ RUN  ] %s\n", test.name);
            fflush(stdout);

            TestContext* pContext = new TestContext;
            pContext->fn = test.fn;
            g_pCurrent = pContext;
            g_pCurrentName = test.name;

            HANDLE hThread = ::CreateThread(nullptr, 0, TestThreadProc, pContext, 0, nullptr);
            if (!hThread)
            {
                Record(pContext, "CreateThread failed");
            }
            else if (::WaitForSingleObject(hThread, test.timeoutMs) == WAIT_TIMEOUT)
            {
                Record(pContext, "timed out after " + std::to_string(test.timeoutMs) + " ms (hang?)");
                // Leave the thread running and leak the context. Process exit cleans up.
                ::CloseHandle(hThread);
                hThread = nullptr;
            }

            g_pCurrent = nullptr;
            g_pCurrentName = nullptr;

            bool passed;
            {
                std::lock_guard<std::mutex> guard(pContext->lock);
                for (const std::string& failure : pContext->failures)
                    printf("    %s\n", failure.c_str());
                passed = pContext->failures.empty();
            }
            printf("[ %s ] %s\n", passed ? " OK " : "FAIL", test.name);
            fflush(stdout);

            if (hThread)
            {
                ::CloseHandle(hThread);
                delete pContext;
            }
            return passed;
        }
    }

    Registrar::Registrar(const char* name, TestFunction fn, unsigned timeoutMs)
    {
        Tests().push_back({name, fn, timeoutMs});
    }

    void Fail(const char* file, int line, const std::string& message)
    {
        Record(CurrentContext(), std::string(file) + "(" + std::to_string(line) + "): " + message);
    }

    std::string Describe(const std::wstring& value)
    {
        std::string s = "\"";
        for (wchar_t c : value)
        {
            if (c >= 0x20 && c < 0x7F)
                s += static_cast<char>(c);
            else
            {
                char buf[16];
                sprintf_s(buf, "\\x%04X", static_cast<unsigned>(c));
                s += buf;
            }
        }
        return s + "\"";
    }

    std::string Describe(const wchar_t* value)
    {
        return value ? Describe(std::wstring(value)) : "nullptr";
    }
}

int wmain(int argc, wchar_t* argv[])
{
    using namespace TestHarness;

    // Never show a dialog: tests must run unattended.
    ::SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _CrtSetReportHook2(_CRT_RPTHOOK_INSTALL, CrtReportHook);
    std::set_terminate(OnTerminate);

    const std::wstring filter = argc > 1 ? argv[1] : L"";

    int run = 0;
    std::vector<const char*> failed;
    for (const TestCase& test : Tests())
    {
        const std::string name = test.name;
        if (!filter.empty() && std::wstring(name.begin(), name.end()).find(filter) == std::wstring::npos)
            continue;
        ++run;
        if (!RunTest(test))
            failed.push_back(test.name);
    }

    printf("\n%d test(s) run, %d failed.\n", run, static_cast<int>(failed.size()));
    for (const char* name : failed)
        printf("  FAILED: %s\n", name);
    fflush(stdout);

    // A hung test leaves threads behind; don't wait for them.
    ::ExitProcess(failed.empty() && run > 0 ? 0 : 1);
}
