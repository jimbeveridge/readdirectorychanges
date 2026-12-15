//
//	The MIT License
//
//	Copyright (c) 2010 James E Beveridge
//
//	Permission is hereby granted, free of charge, to any person obtaining a copy
//	of this software and associated documentation files (the "Software"), to deal
//	in the Software without restriction, including without limitation the rights
//	to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
//	copies of the Software, and to permit persons to whom the Software is
//	furnished to do so, subject to the following conditions:
//
//	The above copyright notice and this permission notice shall be included in
//	all copies or substantial portions of the Software.
//
//	THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
//	IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
//	FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
//	AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
//	LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
//	OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
//	THE SOFTWARE.


//	This sample code is for my blog entry titled, "Understanding ReadDirectoryChangesW"
//	http://qualapps.blogspot.com/2010/05/understanding-readdirectorychangesw.html
//	See README.md for overview information.


#pragma once

#include <windows.h>

#include <memory>
#include <string>
#include <thread>
#include <utility>
#include "ThreadSafeQueue.h"

using TDirectoryChangeNotification = std::pair<DWORD, std::wstring>;

namespace ReadDirectoryChangesPrivate
{
    class CReadChangesServer;
}

///////////////////////////////////////////////////////////////////////////


/// <summary>
/// Track changes to filesystem directories and report them
/// to the caller via a thread-safe queue.
/// </summary>
/// <remarks>
/// <para>
/// This sample code is based on my blog entry titled, "Understanding ReadDirectoryChangesW"
///	http://qualapps.blogspot.com/2010/05/understanding-readdirectorychangesw.html
/// </para><para>
/// All functions in CReadDirectoryChanges run in
/// the context of the calling thread.
/// </para>
/// <example><code>
/// 	CReadDirectoryChanges changes;
/// 	changes.AddDirectory(_T("C:\\"), false, dwNotificationFlags);
///
///		const HANDLE handles[] = { hStopEvent, changes.GetWaitHandle() };
///
///		while (!bTerminate)
///		{
///			const DWORD rc = ::MsgWaitForMultipleObjectsEx(
///				_countof(handles),
///				handles,
///				INFINITE,
///				QS_ALLINPUT,
///				MWMO_INPUTAVAILABLE | MWMO_ALERTABLE);
///			switch (rc)
///			{
///			case WAIT_OBJECT_0 + 0:
///				bTerminate = true;
///				break;
///			case WAIT_OBJECT_0 + 1:
///				// We've received a notification in the queue.
///				{
///					DWORD dwAction;
///					std::wstring wstrFilename;
///					if (changes.CheckOverflow())
///						wprintf(L"Changes were lost. Rescan the directory.\n");
///					else if (changes.Pop(dwAction, wstrFilename))
///						wprintf(L"%s %s\n", ExplainAction(dwAction), wstrFilename.c_str());
///				}
///				break;
///			case WAIT_OBJECT_0 + _countof(handles):
///				// Get and dispatch message
///				break;
///			case WAIT_IO_COMPLETION:
///				// APC complete.No action needed.
///				break;
///			}
///		}
/// </code></example>
/// </remarks>
class CReadDirectoryChanges
{
public:
    CReadDirectoryChanges(int nMaxChanges = 1000);

    // This is a multithreaded object, so don't allow copies.
    CReadDirectoryChanges(const CReadDirectoryChanges&) = delete;
    CReadDirectoryChanges& operator=(const CReadDirectoryChanges&) = delete;

    ~CReadDirectoryChanges();

    void Init();
    void Terminate();

    /// <summary>
    /// Add a new directory to be monitored.
    /// </summary>
    /// <param name="wszDirectory">Directory to monitor.</param>
    /// <param name="bWatchSubtree">True to also monitor subdirectories.</param>
    /// <param name="dwNotifyFilter">The types of file system events to monitor, such as FILE_NOTIFY_CHANGE_ATTRIBUTES.</param>
    /// <param name="dwBufferSize">The size of the buffer used for overlapped I/O.</param>
    /// <remarks>
    /// <para>
    /// This function will make an APC call to the worker thread to issue a new
    /// ReadDirectoryChangesW call for the given directory with the given flags.
    /// </para><para>
    /// Failures are not reported. If the directory can't be opened, or later
    /// can't be watched (for example, because it was deleted), it is silently
    /// dropped and no more notifications arrive for it.
    /// </para><para>
    /// dwBufferSize is how many bytes of changes the system can hold between
    /// reads. Each change takes 12 bytes plus the file name in UTF-16, rounded
    /// up to a multiple of 4, so the default of 16 KB holds a few hundred
    /// changes. If a burst of changes doesn't fit, they are lost and
    /// CheckOverflow() reports it. A larger buffer makes that less likely, but
    /// each watched directory uses two buffers of this size, and the system
    /// keeps its own copy. On a network share, buffers larger than 64 KB fail.
    /// </para>
    /// </remarks>
    void AddDirectory(LPCTSTR wszDirectory, bool bWatchSubtree, DWORD dwNotifyFilter, DWORD dwBufferSize = 16384);

    /// <summary>
    /// Stop monitoring a directory that was added with AddDirectory().
    /// </summary>
    /// <param name="wszDirectory">The directory, spelled as it was passed to AddDirectory().</param>
    /// <remarks>
    /// <para>
    /// This function makes an APC call to the worker thread, which cancels the
    /// watch on every directory added under that name. The name is compared
    /// without regard to case, but isn't otherwise normalized, so "C:\Temp"
    /// and "C:\Temp\" are different names. Removing a directory that isn't
    /// watched does nothing.
    /// </para><para>
    /// The function returns before the watch has stopped, and notifications
    /// that were already queued are kept, so a few more notifications for the
    /// directory may still arrive.
    /// </para><para>
    /// RemoveDirectory is a Win32 macro, so with UNICODE defined this member
    /// is really named RemoveDirectoryW. Calls compile either way as long as
    /// &lt;windows.h&gt; is included first, which this header does.
    /// </para>
    /// </remarks>
    void RemoveDirectory(LPCTSTR wszDirectory);

    /// <summary>
    /// Return a handle for the Win32 Wait... functions that will be
    /// signaled when there is a queue entry.
    /// </summary>
    /// <remarks>
    /// The handle stays signaled until the queue is empty and any overflow
    /// has been cleared by CheckOverflow(), so a waiter can handle one entry
    /// per wakeup or call Pop() until it returns false.
    /// </remarks>
    HANDLE GetWaitHandle() { return m_Notifications.GetWaitHandle(); }

    bool Pop(DWORD& dwAction, std::wstring& wstrFilename);

    // "Push" is for usage by ReadChangesRequest.  Not intended for external usage.
    void Push(DWORD dwAction, const std::wstring& wstrFilename);

    // "SignalOverflow" is for usage by ReadChangesRequest.  Not intended for external usage.
    // Reports that changes were lost because the notification buffer overflowed.
    void SignalOverflow();

    // Check if notifications were lost, either because the queue was full or because
    // the directory changed faster than the changes could be reported (a notification
    // buffer overflow). If so, clear the queue and return true. The caller should then
    // rescan the watched directories, since some changes were not reported.
    bool CheckOverflow();

protected:
    std::unique_ptr<ReadDirectoryChangesPrivate::CReadChangesServer> m_pServer;

    std::thread m_Thread;

    CThreadSafeQueue<TDirectoryChangeNotification> m_Notifications;

    HANDLE GetThreadHandle();
};
