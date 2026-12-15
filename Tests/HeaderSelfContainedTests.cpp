//	Tests that the public headers compile on their own.

// This must stay the first include: ReadDirectoryChanges.h has to pull in everything
// it needs (such as <windows.h>) without help from earlier includes.
#include "ReadDirectoryChanges.h"

#include "TestHarness.h"

TEST(PublicHeaderCompilesOnItsOwn)
{
    CReadDirectoryChanges changes;
    CHECK(changes.GetWaitHandle() != nullptr);
}
