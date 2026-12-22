@echo off
rem Builds the compiler: build\asaan.exe
setlocal
cd /d "%~dp0"
call :build
set RESULT=%errorlevel%
rem Keep the window open when this file was double-clicked.
if not defined NO_PAUSE echo %cmdcmdline% | findstr /i /c:"/c \"\"" >nul && pause
exit /b %RESULT%

:build
if not exist build mkdir build
set FLAGS=%EXTRA_FLAGS% -std=gnu11 -O2 -Wall -Wextra -Wshadow -Wl,--stack,67108864
gcc -O1 -o build\embed.exe tools\embed.c || exit /b 1
build\embed.exe build\runtime_text.c runtime_text runtime\runtime.h web_text runtime\web.h || exit /b 1
gcc %FLAGS% -s -o build\asaan.exe src\main.c src\util.c src\lexer.c src\parser.c src\types.c src\check.c src\generate.c src\html.c build\runtime_text.c -lshell32 || exit /b 1
echo Built build\asaan.exe
exit /b 0
