//	Helpers shared by the tests.

#pragma once

#include <windows.h>

#include <string>

#include "ReadDirectoryChanges.h"

namespace TestUtil
{
    // A uniquely named directory under %TEMP%, removed (best effort) on destruction.
    class TempDir
    {
    public:
        TempDir();
        ~TempDir();
        TempDir(const TempDir&) = delete;
        TempDir& operator=(const TempDir&) = delete;

        // Full path, without a trailing backslash, in long-name form.
        const std::wstring& Path() const { return m_path; }

        // Path() + L"\\" + name.
        std::wstring Child(const std::wstring& name) const { return m_path + L"\\" + name; }

    private:
        std::wstring m_path;
    };

    // Creates (or truncates) a file. Returns false on failure.
    bool CreateFileAt(const std::wstring& path);

    // The result of waiting for the next notification.
    struct Notification
    {
        enum class Kind
        {
            TimedOut,
            Change,   // action and filename are set.
            Overflow, // CheckOverflow() returned true.
        };
        Kind kind = Kind::TimedOut;
        DWORD action = 0;
        std::wstring filename;
    };

    // Waits up to timeoutMs for the queue to be signaled, then reports what
    // arrived: an overflow or a change.
    Notification WaitForNotification(CReadDirectoryChanges& changes, DWORD timeoutMs);

    // AddDirectory() returns before the worker thread has issued the read,
    // so a change made right after it may be missed. This creates a new
    // file in `dir` every 100 ms until something arrives, up to timeoutMs.
    Notification PokeUntilNotified(CReadDirectoryChanges& changes, const TempDir& dir, DWORD timeoutMs = 5000);
}
