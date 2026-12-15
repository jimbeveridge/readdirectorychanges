//	Tests for CReadDirectoryChanges, using real directories under %TEMP%.

#include "TestHarness.h"
#include "TestUtil.h"

using namespace TestUtil;

namespace
{
    constexpr DWORD kFilter = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_CREATION;
}

TEST(CreatingAFileReportsAddedWithFullPath)
{
    TempDir dir;
    CReadDirectoryChanges changes;
    changes.AddDirectory(dir.Path().c_str(), false, kFilter);

    Notification n = PokeUntilNotified(changes, dir);

    REQUIRE(n.kind == Notification::Kind::Change);
    CHECK_EQ(static_cast<DWORD>(FILE_ACTION_ADDED), n.action);
    // The first poke the worker sees may not be poke0, so compare the directory part.
    CHECK_EQ(dir.Path() + L"\\", n.filename.substr(0, dir.Path().size() + 1));
    CHECK(n.filename.find(L"poke") != std::wstring::npos);
}

TEST(DestructorReturnsWhileWatching)
{
    TempDir dir;
    {
        CReadDirectoryChanges changes;
        changes.AddDirectory(dir.Path().c_str(), false, kFilter);
        REQUIRE(PokeUntilNotified(changes, dir).kind == Notification::Kind::Change);
    }
    // Reaching here (within the timeout) is the test.
}
