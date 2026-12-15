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

#pragma once

#include <windows.h>

#include <string>
#include <vector>

// Helpers used by the demo (Main.cpp), split out so they can be tested.

// Console input operations needed by TryGetKeyboardInput, so tests can fake them.
class IConsoleInput
{
public:
    virtual ~IConsoleInput() = default;
    virtual bool Peek(INPUT_RECORD& rec) = 0;                   // PeekConsoleInput, one record
    virtual bool ReadLine(wchar_t* buf, size_t count) = 0;      // _getws_s semantics: false at EOF
    virtual void Flush() = 0;                                   // FlushConsoleInputBuffer
};

// The real console: wraps a console input handle and _getws_s.
class CConsoleInput : public IConsoleInput
{
public:
    explicit CConsoleInput(HANDLE hStdIn) : m_hStdIn(hStdIn) {}

    bool Peek(INPUT_RECORD& rec) override;
    bool ReadLine(wchar_t* buf, size_t count) override;
    void Flush() override;

private:
    HANDLE m_hStdIn;
};

LPCWSTR ExplainAction(DWORD dwAction);
bool TryGetKeyboardInput(IConsoleInput& input, bool& bTerminate, std::wstring& buf);
std::wstring GetEnv(const wchar_t* var);

// Returns the handles the demo waits on: the change notification handle first, then stdin.
std::vector<HANDLE> GetWaitHandles(HANDLE hStdIn, HANDLE hChanges);
