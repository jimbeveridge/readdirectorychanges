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


#include "stdafx.h"
#include "DemoHelpers.h"


bool CConsoleInput::Peek(INPUT_RECORD& rec)
{
    DWORD dwNumberOfEventsRead = 0;
    return !!::PeekConsoleInput(m_hStdIn, &rec, 1, &dwNumberOfEventsRead);
}

bool CConsoleInput::ReadLine(wchar_t* buf, size_t count)
{
    return _getws_s(buf, count) != nullptr;
}

void CConsoleInput::Flush()
{
    ::FlushConsoleInputBuffer(m_hStdIn);
}

LPCWSTR ExplainAction(DWORD dwAction)
{
    switch (dwAction)
    {
    case FILE_ACTION_ADDED:
        return L"Added";
    case FILE_ACTION_REMOVED:
        return L"Deleted";
    case FILE_ACTION_MODIFIED:
        return L"Modified";
    case FILE_ACTION_RENAMED_OLD_NAME:
        return L"Renamed From";
    case FILE_ACTION_RENAMED_NEW_NAME:
        return L"Renamed To";
    default:
        return L"BAD DATA";
    }
}

bool TryGetKeyboardInput(IConsoleInput& input, bool& bTerminate, std::wstring& buf)
{
    INPUT_RECORD rec{};

    if (!input.Peek(rec))
        return false;

    if (rec.EventType == KEY_EVENT)
    {
        if (rec.Event.KeyEvent.wVirtualKeyCode == VK_ESCAPE)
            bTerminate = true;
        else if (rec.Event.KeyEvent.wVirtualKeyCode > VK_HELP)
        {
            WCHAR line[MAX_PATH];
            if (!input.ReadLine(line, _countof(line)))	// End of file, usually Ctrl-Z
                bTerminate = true;
            else if (line[0] != L'\0')
            {
                buf = line;
                return true;
            }
        }
    }

    input.Flush();

    return false;
}

std::wstring GetEnv(const wchar_t* var)
{
    wchar_t* buffer{};
    size_t bufferSize{};
    errno_t ec = _wdupenv_s(&buffer, &bufferSize, var);
    // bufferSize counts the terminator, so build the string from the C string instead.
    std::wstring result;
    if (ec == 0 && buffer != nullptr)
        result = buffer;
    free(buffer);
    return result;
}

std::vector<HANDLE> GetWaitHandles(HANDLE hStdIn, HANDLE hChanges)
{
    // Only a console handle can be flushed by CConsoleInput. A pipe or file handle
    // stays signaled forever, which would make the main loop spin.
    DWORD mode{};
    if (::GetConsoleMode(hStdIn, &mode))
        return { hChanges, hStdIn };
    return { hChanges };
}
