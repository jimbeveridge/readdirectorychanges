# ReadDirectoryChanges

[![Build and test](https://github.com/jimbeveridge/readdirectorychanges/actions/workflows/build-and-test.yml/badge.svg?branch=master)](https://github.com/jimbeveridge/readdirectorychanges/actions/workflows/build-and-test.yml)
[![License](https://img.shields.io/github/license/jimbeveridge/readdirectorychanges)](LICENSE)
![Platform: Windows](https://img.shields.io/badge/platform-Windows-blue)

Status:		Release candidate. This code has been tested, but not exhaustively.

December 2026: fixed the problems reported in issue #8, including a hang at
shutdown after a buffer overflow and a demo that ignored the typed directory
name. Added many unit tests, which cover the queue, overflow handling,
shutdown and restart, and the demo helpers, and run in Debug and Release for
both Win32 and x64. Also added x64 builds and a simpler notification queue
that signals a manual-reset event instead of a semaphore.

This sample code goes with my blog entry titled, [Understanding ReadDirectoryChangesW](
http://qualapps.blogspot.com/2010/05/understanding-readdirectorychangesw.html)

Please create a new issue or pull request for issues with this code.

This project builds with Visual Studio 2022 or later (toolset v143) for Win32
and x64. ATL and MFC are not needed. It builds with /W4, warnings as errors,
and conformance mode (/permissive-). Debug builds also run MSVC Code Analysis
and, if the "C++ Clang tools for Windows" component is installed, clang-tidy.

## Usage

When the application starts, it immediately starts monitoring your home
directory, including children, as well as C:\, not including children.
The application exits when you hit Esc.

You can add a directory to the monitoring list by typing the directory
name and hitting Enter. Notifications will pause while you type.

If stdin isn't a console (for example, a pipe or a file), keyboard input is
ignored and the application exits only when you hit Ctrl+C.

## Code overview

The library is the four classes below. A `main()` function drives them.
The demo's helpers, such as the keyboard handling in `TryGetKeyboardInput`,
`ExplainAction`, `GetEnv` and `GetWaitHandles`, are in DemoHelpers.cpp and
DemoHelpers.h.

CReadDirectoryChanges

This is the public interface.  It starts the worker thread and shuts it down,
provides a waitable queue, and allows you to add and remove directories.

CReadChangesServer

This is the server class that runs in the worker thread.  One instance of this
object is allocated for each instance of CReadDirectoryChanges.  This class is
responsible for thread startup, orderly thread shutdown, and shimming the
various C-style callback functions to C++ member functions.

CReadChangesRequest

One instance of CReadChangesRequest is created for each monitored directory.
It contains the OVERLAPPED structure, the data buffer, the completion
notification function, and code to unpack the notification buffer.  When
a notification arrives, the data is unpacked and each change is sent to
the queue in CReadDirectoryChanges. All instances of this class run in
the worker thread

CThreadSafeQueue

Generic template class that provides a thread-safe, bounded queue that
can be waited on using any of the Win32 WaitXxx functions.


## Tests

The solution also contains Tests\ReadDirectoryChangesTests.vcxproj, a test
program with its own small harness and no external dependencies. Build the
solution, then run
`Tests\bin\<Platform>\<Configuration>\ReadDirectoryChangesTests.exe [filter]`.
The optional filter limits the run to matching tests.

To build and test all four configurations (Debug and Release, Win32 and x64),
run `all.cmd [filter]` from a command prompt, or `./all.sh [filter]` from Git
Bash. Both exit with a non-zero code if anything fails.

The GitHub Actions workflow .github/workflows/build-and-test.yml builds and
tests the same four configurations on every push and pull request, and can
also be run manually. It runs its own msbuild steps rather than all.cmd.

## Implementation notes

This is a Unicode project. I haven't tried to build it single-byte, but
it should work fine.

RemoveDirectory stops watching a directory. Like AddDirectory, it queues an
APC to the worker thread, which finds every request for that directory in
`m_pBlocks`, calls `RequestTermination()` on it, and drops it from the vector.
Each request deletes itself when its cancelled read completes, just as at
shutdown. The directory is matched by the name passed to AddDirectory,
ignoring case. Notifications that were already queued are kept, so a few may
still arrive after the call returns. Since RemoveDirectory is also a Win32
macro, the member is really named RemoveDirectoryW in a Unicode build.
