#include "TestUtil.h"

#include <atomic>
#include <filesystem>
#include <system_error>

namespace TestUtil
{
    TempDir::TempDir()
    {
        static std::atomic<int> s_counter{0};

        wchar_t temp[MAX_PATH + 1];
        ::GetTempPathW(_countof(temp), temp);
        // %TEMP% may be in 8.3 form; notifications report long names.
        wchar_t longTemp[MAX_PATH + 1];
        if (::GetLongPathNameW(temp, longTemp, _countof(longTemp)) - 1 < _countof(longTemp) - 1)
            wcscpy_s(temp, longTemp);

        m_path = temp;
        if (!m_path.empty() && m_path.back() == L'\\')
            m_path.pop_back();
        m_path += L"\\rdc-test-" + std::to_wstring(::GetCurrentProcessId()) + L"-" + std::to_wstring(++s_counter);
        ::CreateDirectoryW(m_path.c_str(), nullptr);
    }

    TempDir::~TempDir()
    {
        std::error_code ec;
        std::filesystem::remove_all(m_path, ec);
    }

    bool CreateFileAt(const std::wstring& path)
    {
        HANDLE h = ::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return false;
        ::CloseHandle(h);
        return true;
    }

    Notification WaitForNotification(CReadDirectoryChanges& changes, DWORD timeoutMs)
    {
        Notification n;
        if (::WaitForSingleObject(changes.GetWaitHandle(), timeoutMs) != WAIT_OBJECT_0)
            return n;
        if (changes.CheckOverflow())
        {
            n.kind = Notification::Kind::Overflow;
            return n;
        }
        if (changes.Pop(n.action, n.filename))
            n.kind = Notification::Kind::Change;
        return n;
    }

    Notification PokeUntilNotified(CReadDirectoryChanges& changes, const TempDir& dir, DWORD timeoutMs)
    {
        const ULONGLONG deadline = ::GetTickCount64() + timeoutMs;
        for (int i = 0; ::GetTickCount64() < deadline; ++i)
        {
            CreateFileAt(dir.Child(L"poke" + std::to_wstring(i) + L".txt"));
            Notification n = WaitForNotification(changes, 100);
            if (n.kind != Notification::Kind::TimedOut)
                return n;
        }
        return Notification();
    }
}
