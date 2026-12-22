# Builds and runs the test that uses the web server, JSON and SQLite in one program.
Set-Location "$PSScriptRoot\..\.."
New-Item -ItemType Directory -Force build\together | Out-Null
$out = cmd /c "gcc -std=gnu11 -O1 -Wall -Wextra -Wshadow -Wno-unused-function -fsanitize=undefined -fsanitize-trap=undefined -o build\together\together.exe tests\together\together.c -lws2_32 2>&1"
$code = $LASTEXITCODE
if ($out) { $out | Select-Object -First 40; 'FAIL together: warnings or errors'; exit 1 }
if ($code) { exit 1 }
& .\build\together\together.exe "$PWD\build\together"
if ($LASTEXITCODE) { "FAIL together (exit $LASTEXITCODE)"; exit 1 }
