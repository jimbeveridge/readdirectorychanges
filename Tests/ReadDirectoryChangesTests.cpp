//	Tests for CReadDirectoryChanges, using real directories under %TEMP%.

#include "TestHarness.h"
#include "TestUtil.h"

#include <filesystem>
#include <system_error>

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

TEST_WITH_TIMEOUT(DestructorReturnsWhenReadCannotStart, 5000)
{
    // CreateFile with FILE_FLAG_BACKUP_SEMANTICS opens a regular file too,
    // but ReadDirectoryChangesW then fails, so no read is ever pending.
    TempDir dir;
    const std::wstring file = dir.Child(L"not-a-directory.txt");
    REQUIRE(CreateFileAt(file));
    {
        CReadDirectoryChanges changes;
        changes.AddDirectory(file.c_str(), false, kFilter);
        // Give the worker time to try the read before the destructor runs.
        CHECK(WaitForNotification(changes, 500).kind == Notification::Kind::TimedOut);
    }
    // Reaching here (within the timeout) is the test.
}

TEST_WITH_TIMEOUT(DestructorReturnsAfterWatchedDirectoryIsDeleted, 5000)
{
    TempDir dir;
    {
        CReadDirectoryChanges changes;
        changes.AddDirectory(dir.Path().c_str(), false, kFilter);
        REQUIRE(PokeUntilNotified(changes, dir).kind == Notification::Kind::Change);

        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(dir.Path(), ec))
            std::filesystem::remove(entry.path(), ec);
        CHECK(::RemoveDirectoryW(dir.Path().c_str()));

        // The watch handle allows delete sharing, so the directory is only
        // marked for deletion until the handle closes. The pending read then
        // completes with ERROR_ACCESS_DENIED (STATUS_DELETE_PENDING). Drain
        // the notifications until that error has had time to arrive.
        while (WaitForNotification(changes, 500).kind != Notification::Kind::TimedOut)
        {
        }
    }
    // Reaching here (within the timeout) is the test. The directory is only
    // marked for deletion until the watch handle closes, so once the object is
    // gone this also proves the deletion, and so the error path, happened.
    CHECK(::GetFileAttributesW(dir.Path().c_str()) == INVALID_FILE_ATTRIBUTES);
}

TEST_WITH_TIMEOUT(AddingAMissingDirectoryDoesNotAssert, 5000)
{
    // Destroying the object runs Terminate's APC after AddDirectory's, so the
    // worker has processed the failed open by then. The request's destructor
    // asserts that its handle is null, which is a CRT assertion (and so a test
    // failure) in Debug builds only. In Release this passes trivially.
    TempDir dir;
    {
        CReadDirectoryChanges changes;
        changes.AddDirectory(dir.Child(L"does-not-exist").c_str(), false, kFilter);
    }
    // Reaching here without a CRT assertion is the test.
}

TEST_WITH_TIMEOUT(AddDirectoryAfterTerminateStillWatches, 10000)
{
    TempDir dir;
    CReadDirectoryChanges changes;
    changes.AddDirectory(dir.Path().c_str(), false, kFilter);
    REQUIRE(PokeUntilNotified(changes, dir).kind == Notification::Kind::Change);

    changes.Terminate();

    // Discard what arrived before Terminate(), so that only notifications from
    // the restarted worker can satisfy the check below.
    DWORD action = 0;
    std::wstring name;
    while (changes.Pop(action, name))
    {
    }
    changes.CheckOverflow();

    // Adding a directory restarts the worker thread.
    changes.AddDirectory(dir.Path().c_str(), false, kFilter);
    CHECK(PokeUntilNotified(changes, dir).kind == Notification::Kind::Change);
}

TEST_WITH_TIMEOUT(CallingInitTwiceIsHarmless, 10000)
{
    TempDir dir;
    CReadDirectoryChanges changes;
    changes.Init();
    changes.Init();
    changes.AddDirectory(dir.Path().c_str(), false, kFilter);
    CHECK(PokeUntilNotified(changes, dir).kind == Notification::Kind::Change);
}

namespace
{
    // Discards notifications until none arrives for quietMs. RemoveWatchedDirectory()
    // returns before the worker has stopped the watch, so this also gives the
    // worker time to do that.
    void DrainUntilQuiet(CReadDirectoryChanges& changes, DWORD quietMs = 500)
    {
        while (WaitForNotification(changes, quietMs).kind != Notification::Kind::TimedOut)
        {
        }
    }
}

TEST_WITH_TIMEOUT(RemoveWatchedDirectoryStopsNotifications, 10000)
{
    TempDir dir;
    CReadDirectoryChanges changes;
    changes.AddDirectory(dir.Path().c_str(), false, kFilter);
    REQUIRE(PokeUntilNotified(changes, dir).kind == Notification::Kind::Change);

    changes.RemoveWatchedDirectory(dir.Path().c_str());
    DrainUntilQuiet(changes);

    REQUIRE(CreateFileAt(dir.Child(L"after-remove.txt")));
    CHECK(WaitForNotification(changes, 500).kind == Notification::Kind::TimedOut);
}

TEST_WITH_TIMEOUT(RemoveWatchedDirectoryKeepsOtherDirectoriesWatched, 10000)
{
    TempDir removed;
    TempDir kept;
    CReadDirectoryChanges changes;
    changes.AddDirectory(removed.Path().c_str(), false, kFilter);
    changes.AddDirectory(kept.Path().c_str(), false, kFilter);
    REQUIRE(PokeUntilNotified(changes, kept).kind == Notification::Kind::Change);

    changes.RemoveWatchedDirectory(removed.Path().c_str());
    DrainUntilQuiet(changes);

    REQUIRE(CreateFileAt(removed.Child(L"ignored.txt")));
    REQUIRE(CreateFileAt(kept.Child(L"seen.txt")));
    Notification n = WaitForNotification(changes, 2000);
    REQUIRE(n.kind == Notification::Kind::Change);
    CHECK_EQ(kept.Child(L"seen.txt"), n.filename);
    CHECK(WaitForNotification(changes, 500).kind == Notification::Kind::TimedOut);
}

TEST_WITH_TIMEOUT(RemoveWatchedDirectoryIgnoresCase, 10000)
{
    TempDir dir;
    CReadDirectoryChanges changes;
    changes.AddDirectory(dir.Path().c_str(), false, kFilter);
    REQUIRE(PokeUntilNotified(changes, dir).kind == Notification::Kind::Change);

    std::wstring upper = dir.Path();
    ::CharUpperBuffW(upper.data(), static_cast<DWORD>(upper.size()));
    changes.RemoveWatchedDirectory(upper.c_str());
    DrainUntilQuiet(changes);

    REQUIRE(CreateFileAt(dir.Child(L"after-remove.txt")));
    CHECK(WaitForNotification(changes, 500).kind == Notification::Kind::TimedOut);
}

TEST_WITH_TIMEOUT(RemoveWatchedDirectoryThenAddAgainWatches, 10000)
{
    TempDir dir;
    CReadDirectoryChanges changes;
    changes.AddDirectory(dir.Path().c_str(), false, kFilter);
    REQUIRE(PokeUntilNotified(changes, dir).kind == Notification::Kind::Change);

    changes.RemoveWatchedDirectory(dir.Path().c_str());
    changes.AddDirectory(dir.Path().c_str(), false, kFilter);
    DrainUntilQuiet(changes);

    CHECK(PokeUntilNotified(changes, dir).kind == Notification::Kind::Change);
}

TEST_WITH_TIMEOUT(RemoveWatchedDirectoryRightAfterAddDoesNotHang, 5000)
{
    // The APCs run in order, so the remove finds the request that the add
    // just started. Destroying the object then must not wait for its read.
    TempDir dir;
    {
        CReadDirectoryChanges changes;
        changes.AddDirectory(dir.Path().c_str(), false, kFilter);
        changes.RemoveWatchedDirectory(dir.Path().c_str());
    }
    // Reaching here (within the timeout) is the test.
}

TEST_WITH_TIMEOUT(RemovingAnUnwatchedDirectoryIsHarmless, 5000)
{
    TempDir dir;
    TempDir other;
    CReadDirectoryChanges changes;
    // Before the worker thread has started.
    changes.RemoveWatchedDirectory(dir.Path().c_str());

    changes.AddDirectory(dir.Path().c_str(), false, kFilter);
    changes.RemoveWatchedDirectory(other.Path().c_str());

    CHECK(PokeUntilNotified(changes, dir).kind == Notification::Kind::Change);
}
