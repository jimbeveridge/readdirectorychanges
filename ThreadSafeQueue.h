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
#include <list>
#include <mutex>

template <typename C>
class CThreadSafeQueue : protected std::list<C>
{
public:
    CThreadSafeQueue(int nMaxCount)
    {
        m_hSemaphore = ::CreateSemaphore(
            nullptr,		// no security attributes
            0,			// initial count
            nMaxCount,	// max count
            nullptr);		// anonymous
    }

    ~CThreadSafeQueue()
    {
        ::CloseHandle(m_hSemaphore);
        m_hSemaphore = nullptr;
    }

    void push(const C& c)
    {
        // Hold the lock throughout: pop() may run without waiting on the
        // semaphore, so it could otherwise take the new entry before we
        // take it back below.
        std::lock_guard<std::mutex> lock(m_Crit);
        this->push_back(c);

        if (!::ReleaseSemaphore(m_hSemaphore, 1, nullptr))
        {
            const DWORD dwError = ::GetLastError();
            // If the semaphore is full, then take back the entry.
            this->pop_back();
            if (dwError == ERROR_TOO_MANY_POSTS)
            {
                m_bOverflow = true;
            }
        }
    }

    // Report an overflow that happened outside the queue, such as a full
    // notification buffer. Signals the wait handle once so that a waiting
    // caller wakes up and checks overflow(); clear() resets the count.
    void signal_overflow()
    {
        std::lock_guard<std::mutex> lock(m_Crit);
        m_bOverflow = true;
        // If the semaphore is already at its maximum, the handle is signaled
        // anyway, so a failure here can be ignored.
        ::ReleaseSemaphore(m_hSemaphore, 1, nullptr);
    }

    bool pop(C& c)
    {
        std::lock_guard<std::mutex> lock(m_Crit);

        // If the user calls pop() more than once after the
        // semaphore is signaled, then the semaphore count will
        // get out of sync.  We fix that when the queue empties.
        if (this->empty())
        {
            while (::WaitForSingleObject(m_hSemaphore, 0) != WAIT_TIMEOUT)
            {
            }
            return false;
        }

        c = this->front();
        this->pop_front();

        return true;
    }

    // If overflow, use this to clear the queue.
    void clear()
    {
        std::lock_guard<std::mutex> lock(m_Crit);

        // Drain the semaphore rather than taking one count per item:
        // signal_overflow() adds a count without an item.
        while (::WaitForSingleObject(m_hSemaphore, 0) == WAIT_OBJECT_0)
        {
        }

        std::list<C>::clear();

        m_bOverflow = false;
    }

    bool overflow()
    {
        return m_bOverflow;
    }

    HANDLE GetWaitHandle() { return m_hSemaphore; }

protected:
    HANDLE m_hSemaphore;

    std::mutex m_Crit;

    std::atomic<bool> m_bOverflow{false};
};
