@echo off
rem Builds and runs the MDR_TEST regression suite (requires GCC/MinGW-w64 on the PATH).
rem Usage: build-test.bat [probe]
setlocal
cd /d "%~dp0"
if not exist build mkdir build
set "TEST_EXE=build\MarkdownReaderTest.exe"
set "PROBE_DEF="
if /I "%~1"=="probe" set "TEST_EXE=build\MarkdownReaderTestProbe.exe"
if /I "%~1"=="probe" set "PROBE_DEF=-DMDR_TEST_FAIL_PROBE"
windres --include-dir=res res\app.rc -O coff -o build\app.res || goto :error
echo.> build\empty.c
gcc -c build\empty.c -o build\default-manifest.o || goto :error
gcc -Bbuild\ -O2 -municode -mwindows -static -Wall -Wextra -Wno-cast-function-type -DMDR_TEST %PROBE_DEF% -o "%TEST_EXE%" src\main.c build\app.res -lcomdlg32 -lcomctl32 -lshell32 -lgdi32 -luser32 -ladvapi32 || goto :error
start "" /wait "%TEST_EXE%" "example\example.md"
set "RC=%ERRORLEVEL%"
if exist build\mdr_test.log type build\mdr_test.log
echo.
if /I "%~1"=="probe" echo PROBE: expected non-zero regression exit code (%RC%).
if not "%RC%"=="0" goto :testfail
echo OK: regression suite passed (exit 0).
exit /b 0
:testfail
echo TEST FAILED: regression suite exit code %RC%.
exit /b %RC%
:error
echo.
echo Test build FAILED.
exit /b 1
