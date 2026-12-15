//	Tests for ReadDirectoryChangesPrivate::ExpandShortFileName.

#include "TestHarness.h"
#include "TestUtil.h"

#include <windows.h>

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "ReadDirectoryChangesPrivate.h"

using namespace TestUtil;

namespace
{
    // Removes a tree through its \\?\ path, which works beyond MAX_PATH.
    struct RemoveTreeOnExit
    {
        std::wstring root;
        ~RemoveTreeOnExit()
        {
            std::error_code ec;
            std::filesystem::remove_all(root, ec);
        }
    };
}

TEST(ExpandShortFileNameHandlesPathsLongerThanMaxPath)
{
    TempDir dir;

    // Build a directory whose full path is longer than MAX_PATH. That needs
    // the \\?\ prefix, and each directory must be created one level at a time.
    const std::wstring root = L"\\\\?\\" + dir.Path();
    RemoveTreeOnExit cleanup{root};

    std::wstring path = root;
    const std::wstring component(50, L'd');
    while (path.size() <= MAX_PATH + 50)
    {
        path += L"\\" + component;
        REQUIRE(::CreateDirectoryW(path.c_str(), nullptr) != 0);
    }

    // A literal tilde name makes ExpandShortFileName treat it as a possible short name.
    const std::wstring file = path + L"\\LONGFI~1.TXT";
    REQUIRE(CreateFileAt(file));

    // Already in long form, so it must come back unchanged.
    CHECK_EQ(file, ReadDirectoryChangesPrivate::ExpandShortFileName(file));
}
