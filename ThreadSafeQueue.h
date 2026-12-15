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

#include <atomic>
#include <deque>
#include <mutex>

// A queue whose wait handle is a manual-reset event. The event is signaled
// exactly while the queue holds an item or an overflow is pending, so a
// consumer can wait on it alongside other handles (WaitForMultipleObjects,
// MsgWaitForMultipleObjects) and then pop until pop() returns false.
//
// Waiting doesn't consume anything. If several threads wait on the handle,
// they all wake, and the ones that find the queue empty get false from pop().
template <typename C>
class CThreadSafeQueue
{
public:
    CThreadSafeQueue(int nMaxCount)
        : m_nMaxCount(nMaxCount > 0 ? static_cast<size_t>(nMaxCount) : 0)
    {
        m_hEvent = ::CreateEventW(
            nullptr,	// no security attributes
            TRUE,		// manual reset
            FALSE,		// initially unsignaled
            nullptr);	// anonymous
    }

    // The queue owns its event handle, so it can't be copied.
    CThreadSafeQueue(const CThreadSafeQueue&) = delete;
    CThreadSafeQueue& operator=(const CThreadSafeQueue&) = delete;

    ~CThreadSafeQueue()
    {
        ::CloseHandle(m_hEvent);
        m_hEvent = nullptr;
    }

    // If the queue is full, the item is dropped and overflow() returns true.
    void push(const C& c)
    {
        std::lock_guard<std::mutex> lock(m_Crit);
        if (m_Items.size() < m_nMaxCount)
            m_Items.push_back(c);
        else
            m_bOverflow = true;
        ::SetEvent(m_hEvent);
    }

    // Report an overflow that happened outside the queue, such as a full
    // notification buffer. The handle stays signaled until clear().
    void signal_overflow()
    {
        std::lock_guard<std::mutex> lock(m_Crit);
        m_bOverflow = true;
        ::SetEvent(m_hEvent);
    }

    bool pop(C& c)
    {
        std::lock_guard<std::mutex> lock(m_Crit);
        if (m_Items.empty())
            return false;

        c = m_Items.front();
        m_Items.pop_front();

        // A pending overflow keeps the handle signaled until clear().
        if (m_Items.empty() && !m_bOverflow)
            ::ResetEvent(m_hEvent);
        return true;
    }

    // If overflow, use this to clear the queue.
    void clear()
    {
        std::lock_guard<std::mutex> lock(m_Crit);
        m_Items.clear();
        m_bOverflow = false;
        ::ResetEvent(m_hEvent);
    }

    bool overflow()
    {
        return m_bOverflow;
    }

    HANDLE GetWaitHandle() { return m_hEvent; }

private:
    const size_t m_nMaxCount;
    HANDLE m_hEvent;
    std::deque<C> m_Items;
    std::mutex m_Crit;
    std::atomic<bool> m_bOverflow{false};
};
