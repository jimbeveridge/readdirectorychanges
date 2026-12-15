//	Tests for CThreadSafeQueue.

#include <windows.h>

#include <atomic>
#include <string>
#include <thread>

#include "TestHarness.h"
#include "ThreadSafeQueue.h"

TEST(QueuePopsItemsInPushOrder)
{
    CThreadSafeQueue<int> q(10);
    q.push(1);
    q.push(2);

    int value = 0;
    REQUIRE(q.pop(value));
    CHECK_EQ(1, value);
    REQUIRE(q.pop(value));
    CHECK_EQ(2, value);
    CHECK(!q.pop(value));
}

// The handle is a level, not a count: waiting on it doesn't consume anything,
// and it stays signaled until the last item is popped.
TEST(QueueWaitHandleStaysSignaledUntilQueueIsEmpty)
{
    CThreadSafeQueue<int> q(10);
    CHECK_EQ(static_cast<DWORD>(WAIT_TIMEOUT), ::WaitForSingleObject(q.GetWaitHandle(), 0));
    q.push(1);
    q.push(2);
    for (int i = 0; i < 3; i++)
        CHECK_EQ(static_cast<DWORD>(WAIT_OBJECT_0), ::WaitForSingleObject(q.GetWaitHandle(), 0));

    int value = 0;
    REQUIRE(q.pop(value));
    CHECK_EQ(static_cast<DWORD>(WAIT_OBJECT_0), ::WaitForSingleObject(q.GetWaitHandle(), 0));
    REQUIRE(q.pop(value));
    CHECK_EQ(static_cast<DWORD>(WAIT_TIMEOUT), ::WaitForSingleObject(q.GetWaitHandle(), 0));
}

// An overflow can be signaled between a consumer's overflow() check and its
// pop(). The empty pop() must not reset the handle, or the overflow would sit
// unreported until something else signaled the queue.
TEST(QueueEmptyPopKeepsPendingOverflowSignaled)
{
    CThreadSafeQueue<int> q(10);
    q.signal_overflow();

    int value = 0;
    CHECK(!q.pop(value));

    CHECK(q.overflow());
    CHECK_EQ(static_cast<DWORD>(WAIT_OBJECT_0), ::WaitForSingleObject(q.GetWaitHandle(), 0));
}

TEST(QueueReportsOverflowWhenFullAndDropsTheNewItem)
{
    CThreadSafeQueue<int> q(2);
    q.push(1);
    q.push(2);
    CHECK(!q.overflow());
    q.push(3);
    CHECK(q.overflow());

    int value = 0;
    REQUIRE(q.pop(value));
    CHECK_EQ(1, value);
    REQUIRE(q.pop(value));
    CHECK_EQ(2, value);
    CHECK(!q.pop(value));
}

TEST(QueueClearEmptiesTheQueueAndResetsOverflow)
{
    CThreadSafeQueue<int> q(2);
    q.push(1);
    q.push(2);
    q.push(3);
    q.clear();

    CHECK(!q.overflow());
    int value = 0;
    CHECK(!q.pop(value));
    CHECK_EQ(static_cast<DWORD>(WAIT_TIMEOUT), ::WaitForSingleObject(q.GetWaitHandle(), 0));
}

// signal_overflow() signals the handle without adding an item; clear() must
// still leave it unsignaled.
TEST(QueueClearAfterSignalOverflowLeavesHandleUnsignaled)
{
    CThreadSafeQueue<int> q(10);
    q.push(1);
    q.signal_overflow();
    CHECK(q.overflow());
    CHECK_EQ(static_cast<DWORD>(WAIT_OBJECT_0), ::WaitForSingleObject(q.GetWaitHandle(), 0));

    q.clear();

    CHECK(!q.overflow());
    CHECK_EQ(static_cast<DWORD>(WAIT_TIMEOUT), ::WaitForSingleObject(q.GetWaitHandle(), 0));
    int value = 0;
    CHECK(!q.pop(value));
}

// A consumer may call pop() without waiting on the handle. When the queue was
// backed by a semaphore, push() unlocked between push_back and ReleaseSemaphore
// and re-locked before taking the item back on overflow, so the consumer could
// pop the new item in that window and push() then ran pop_back() on an empty
// list. That bug killed the process: a CRT assertion and fast fail in Debug,
// heap corruption in Release. Keep this as a stress test of push and pop.
TEST_WITH_TIMEOUT(QueuePushIsAtomicWithConcurrentPop, 15000)
{
    CThreadSafeQueue<int> q(1);
    std::atomic<bool> done{false};
    std::atomic<bool> outOfOrder{false};

    std::thread consumer([&] {
        int last = -1;
        int value = 0;
        while (!done)
        {
            if (q.pop(value))
            {
                if (value <= last)
                    outOfOrder = true;
                last = value;
            }
        }
    });

    const ULONGLONG start = ::GetTickCount64();
    for (int i = 0; ::GetTickCount64() - start < 2000; i++)
        q.push(i);

    done = true;
    consumer.join();
    CHECK(!outOfOrder);
}
