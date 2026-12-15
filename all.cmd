@echo off
rem Build and test every configuration: Debug and Release, Win32 and x64.
rem Usage: all.cmd [test-name-filter]
rem Exits with 0 only if every build succeeds and every test run passes.

setlocal EnableDelayedExpansion

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo vswhere.exe not found. Install Visual Studio 2022 or later with the C++ workload.
    exit /b 1
)

set "MSBUILD="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -prerelease -products * -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe`) do (
    if not defined MSBUILD set "MSBUILD=%%i"
)
if not defined MSBUILD (
    echo MSBuild.exe not found.
    exit /b 1
)

cd /d "%~dp0"

set "FAILED="
for %%c in (Debug Release) do (
    for %%p in (Win32 x64) do (
        echo.
        echo ===== %%c ^| %%p =====
        "!MSBUILD!" ReadDirectoryChanges.sln -p:Configuration=%%c -p:Platform=%%p -m -nologo -v:minimal
        if errorlevel 1 (
            set "FAILED=!FAILED! build:%%c^|%%p"
        ) else (
            "Tests\bin\%%p\%%c\ReadDirectoryChangesTests.exe" %1
            if errorlevel 1 set "FAILED=!FAILED! tests:%%c^|%%p"
        )
    )
)

echo.
if defined FAILED (
    echo FAILED:!FAILED!
    exit /b 1
)
echo All configurations built and passed.
exit /b 0
