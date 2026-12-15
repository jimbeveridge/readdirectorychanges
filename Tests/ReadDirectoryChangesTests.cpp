//	Tests for CReadDirectoryChanges, using real directories under %TEMP%.

#include "TestHarness.h"
#include "TestUtil.h"

using namespace TestUtil;

namespace
{
    constexpr DWORD kFilter = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_CREATION;

    // A FILE_NOTIFY_INFORMATION for "pokeN.txt" needs 12 + 2 * 9 = 30 bytes, so a
    // 16-byte buffer can't hold even one entry: the buffer overflows on the
    // first change. On Windows 11 (NTFS, %TEMP%) the read then completes with
    // ERROR_SUCCESS and 0 bytes, the documented overflow signal.
    constexpr DWORD kTinyBufferSize = 16;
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

TEST(BufferOverflowIsReportedToTheCaller)
{
    TempDir dir;
    CReadDirectoryChanges changes;
    changes.AddDirectory(dir.Path().c_str(), false, kFilter, kTinyBufferSize);

    Notification n = PokeUntilNotified(changes, dir);

    CHECK(n.kind == Notification::Kind::Overflow);
}

TEST(MonitoringContinuesAfterBufferOverflow)
{
    TempDir dir;
    CReadDirectoryChanges changes;
    changes.AddDirectory(dir.Path().c_str(), false, kFilter, kTinyBufferSize);
    REQUIRE(PokeUntilNotified(changes, dir).kind == Notification::Kind::Overflow);

    Notification n = PokeUntilNotified(changes, dir);

    CHECK(n.kind == Notification::Kind::Overflow);
}

TEST_WITH_TIMEOUT(DestructorReturnsAfterBufferOverflow, 5000)
{
    TempDir dir;
    {
        CReadDirectoryChanges changes;
        changes.AddDirectory(dir.Path().c_str(), false, kFilter, kTinyBufferSize);
        // CHECK, not REQUIRE: without an overflow report, still destroy the
        // object, so that a hang shows as a timeout.
        CHECK(PokeUntilNotified(changes, dir, 2000).kind == Notification::Kind::Overflow);
    }
    // Reaching here (within the timeout) is the test.
}
