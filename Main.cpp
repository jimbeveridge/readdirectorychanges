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


#include "stdafx.h"
#include "ReadDirectoryChanges.h"
#include "DemoHelpers.h"


//
// When the application starts, it immediately starts monitoring your home
// directory, including children, as well as C:\, not including children.
// The application exits when you hit Esc.
// You can add a directory to the monitoring list by typing the directory
// name and hitting Enter. Notifications will pause while you type.
// If stdin isn't a console (a pipe or a file), keyboard input is ignored and
// the application exits only when you hit Ctrl+C.
//

int _tmain()
{
    constexpr DWORD dwNotificationFlags =
        FILE_NOTIFY_CHANGE_LAST_WRITE
        | FILE_NOTIFY_CHANGE_CREATION
        | FILE_NOTIFY_CHANGE_FILE_NAME;

    // Create the monitor and add two directories.
    CReadDirectoryChanges changes;
    changes.AddDirectory(GetEnv(_T("USERPROFILE")).c_str(), true, dwNotificationFlags);
    changes.AddDirectory(_T("C:\\"), false, dwNotificationFlags);

    const HANDLE hStdIn = ::GetStdHandle(STD_INPUT_HANDLE);
    const std::vector<HANDLE> handles = GetWaitHandles(hStdIn, changes.GetWaitHandle());
    CConsoleInput consoleInput(hStdIn);

    std::wstring buf;
    bool bTerminate = false;

    while (!bTerminate)
    {
        DWORD rc = ::WaitForMultipleObjectsEx(static_cast<DWORD>(handles.size()), handles.data(), false, INFINITE, true);
        switch (rc)
        {
        case WAIT_OBJECT_0 + 0:
            // We've received a notification in the queue.
        {
            std::wstring wstrFilename;
            if (changes.CheckOverflow())
            {
                wprintf(L"Queue overflowed.\n");
            }
            else
            {
                DWORD dwAction;
                if (changes.Pop(dwAction, wstrFilename))
                    wprintf(L"%s %s\n", ExplainAction(dwAction), wstrFilename.c_str());
            }
        }
        break;
        case WAIT_OBJECT_0 + 1:
            // hStdIn was signaled (it's only in the wait list if it's a console).
            // This can happen due to mouse input, focus change, Shift keys, and
            // more.  Delegate to TryGetKeyboardInput().
            // TryGetKeyboardInput sets bTerminate to true if the user hits Esc.
            if (TryGetKeyboardInput(consoleInput, bTerminate, buf))
                changes.AddDirectory(buf.c_str(), false, dwNotificationFlags);
            break;
        case WAIT_IO_COMPLETION:
        default:
            // Nothing to do.
            break;
        }
    }

    // The destructor for `changes` will call Terminate() automatically.

    return EXIT_SUCCESS;
}
