#!/usr/bin/env bash
# Build and test every configuration: Debug and Release, Win32 and x64.
# For Git Bash on Windows. Usage: ./all.sh [test-name-filter]
# Exits with 0 only if every build succeeds and every test run passes.

set -u
cd "$(dirname "$0")"

vswhere="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
if [ ! -x "$vswhere" ]; then
    echo "vswhere.exe not found. Install Visual Studio 2022 or later with the C++ workload." >&2
    exit 1
fi

msbuild=$("$vswhere" -latest -prerelease -products '*' -requires Microsoft.Component.MSBuild \
    -find 'MSBuild\**\Bin\MSBuild.exe' | head -n 1 | tr -d '\r')
if [ -z "$msbuild" ]; then
    echo "MSBuild.exe not found." >&2
    exit 1
fi

failed=()
for configuration in Debug Release; do
    for platform in Win32 x64; do
        echo
        echo "===== $configuration | $platform ====="
        if ! "$msbuild" ReadDirectoryChanges.sln -p:Configuration=$configuration -p:Platform=$platform \
                -m -nologo -v:minimal; then
            failed+=("build:$configuration|$platform")
            continue
        fi
        if ! "Tests/bin/$platform/$configuration/ReadDirectoryChangesTests.exe" "$@"; then
            failed+=("tests:$configuration|$platform")
        fi
    done
done

echo
if [ ${#failed[@]} -ne 0 ]; then
    echo "FAILED: ${failed[*]}"
    exit 1
fi
echo "All configurations built and passed."
