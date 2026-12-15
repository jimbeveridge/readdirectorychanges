//	Tests for CThreadSafeQueue.

#include <windows.h>

#include <string>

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

TEST(QueueWaitHandleIsSignaledOncePerItem)
{
    CThreadSafeQueue<int> q(10);
    CHECK_EQ(static_cast<DWORD>(WAIT_TIMEOUT), ::WaitForSingleObject(q.GetWaitHandle(), 0));
    q.push(1);
    q.push(2);
    CHECK_EQ(static_cast<DWORD>(WAIT_OBJECT_0), ::WaitForSingleObject(q.GetWaitHandle(), 0));
    CHECK_EQ(static_cast<DWORD>(WAIT_OBJECT_0), ::WaitForSingleObject(q.GetWaitHandle(), 0));
    CHECK_EQ(static_cast<DWORD>(WAIT_TIMEOUT), ::WaitForSingleObject(q.GetWaitHandle(), 0));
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
