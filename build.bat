@echo off
rem Builds MarkdownReader.exe (requires GCC/MinGW-w64 on the PATH).
setlocal
cd /d "%~dp0"
if not exist build mkdir build
windres --include-dir=res res\app.rc -O coff -o build\app.res || goto :error
rem an empty object replaces MinGW's default manifest (ours lives in res\app.manifest)
echo.> build\empty.c
gcc -c build\empty.c -o build\default-manifest.o || goto :error
gcc -Bbuild\ -O2 -s -municode -mwindows -static -Wall -Wextra -Wno-cast-function-type -o MarkdownReader.exe src\main.c build\app.res -lcomdlg32 -lcomctl32 -lshell32 -lgdi32 -luser32 -ladvapi32 || goto :error
echo.
echo OK: MarkdownReader.exe built.
exit /b 0
:error
echo.
echo Build FAILED.
exit /b 1
