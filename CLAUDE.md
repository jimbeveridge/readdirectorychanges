# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Sample code for the blog post "Understanding ReadDirectoryChangesW". Windows-only C++ (Win32), Visual Studio project.

## Build

Toolset v143. Platforms: Win32 and x64, and both must build and pass tests. On this machine only VS 18 Community is installed; it includes v143. From Git Bash:

```
"/c/Program Files/Microsoft Visual Studio/18/Community/MSBuild/Current/Bin/MSBuild.exe" ReadDirectoryChanges.sln -p:Configuration=Debug -p:Platform=Win32 -v:minimal -nologo
```

Repeat with `-p:Platform=x64`. Output goes to `Debug/` and `Release/` for Win32, and `x64/Debug/` and `x64/Release/` for x64. The demo is interactive: it waits on console input and exits on Esc, so don't run it unattended.

- Warnings are `/W4`. Debug builds also run MSVC Code Analysis (`/analyze`) and clang-tidy (`.clang-tidy`). Don't add new warnings. clang-tidy compiles with clang, which is stricter than MSVC: code that relies on MSVC extensions, such as binding a temporary to a non-const reference, fails the Debug build only.
- `PreferredToolArchitecture=x64` is required: without it, the v143 clang-tidy targets look for `VC\Tools\Llvm\bin`, which doesn't exist in VS 18.
- Watch 64-bit truncation: `size_t` → `DWORD` and pointer ↔ `ULONG_PTR` casts (the APC args) only warn in x64 builds.

- Every `.cpp` must `#include "stdafx.h"` first (precompiled header, `/Yu`). `stdafx.cpp` is the `/Yc` file.
- New source files must be added to both `ReadDirectoryChanges.vcxproj` and `.vcxproj.filters`.

## Tests

`Tests/ReadDirectoryChangesTests.vcxproj` (in the same .sln) compiles the library `.cpp` files directly, with no precompiled header, alongside the tests. It uses a small dependency-free harness (`Tests/TestHarness.h`): each test runs on its own thread with a timeout, and hangs, crashes and CRT `_ASSERTE` failures count as test failures instead of blocking the run. Run all the tests, or the tests whose names contain a filter string:

```
Tests/bin/<Win32|x64>/<Debug|Release>/ReadDirectoryChangesTests.exe [filter]
```

Run all four configurations (Debug and Release, Win32 and x64): debug asserts only fire in Debug, and truncation bugs only show in x64. `./all.sh [filter]` (Git Bash) or `all.cmd [filter]` (cmd) builds and tests all four and exits non-zero on any failure. From Git Bash, run the .cmd as `cmd.exe //c ".\\all.cmd"`. Bug fixes are test-first: add a failing test, watch it fail, then fix.

## Architecture constraints

- Threading model: `CReadDirectoryChanges` methods run on the caller's thread. Everything in `CReadChangesServer` / `CReadChangesRequest` (namespace `ReadDirectoryChangesPrivate`) runs on the single worker thread and is reached only through `QueueUserAPC` and I/O completion routines. The worker sleeps alertably in `Run()`. Don't call worker-side code directly from the caller's thread.
- Shutdown depends on every outstanding `ReadDirectoryChangesW` producing a completion (normally `ERROR_OPERATION_ABORTED` after `CancelIo`). `m_nOutstandingRequests` must stay in sync with pending reads, or `Terminate()` hangs in `join()`.
- `CThreadSafeQueue` is a deque paired with a manual-reset event. The event must be signaled exactly while the queue is non-empty or an overflow is pending; change both under the queue's lock.

## Conventions

- Keep the public API of `CReadDirectoryChanges` (`ReadDirectoryChanges.h`) stable. Don't change public signatures unless asked.
- Formatting: match the existing style (Visual Studio's default clang-format, 4-space indent, Allman braces). There's no `.clang-format` file; don't reformat lines you aren't changing.
- Keep the MIT license header at the top of each source file.
