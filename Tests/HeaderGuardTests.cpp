//	Tests that the library headers can be included more than once.

// ReadDirectoryChangesPrivate.h doesn't include <windows.h> itself, so include it
// first, as the library's .cpp files do through stdafx.h. It includes <string>
// and <vector> itself.
#include <windows.h>

#include "TestHarness.h"
#include "ReadDirectoryChangesPrivate.h"
#include "ReadDirectoryChangesPrivate.h"
#include "ThreadSafeQueue.h"
#include "ThreadSafeQueue.h"

TEST(HeadersCanBeIncludedTwice)
{
    CThreadSafeQueue<int> q(1);
    int value = 0;
    CHECK(!q.pop(value));
}
