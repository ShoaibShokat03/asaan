# HTTPS and HTTP/2: the parts alone with broken input, then a real website that Node visits.
param([int]$FuzzSeconds = 5)
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
New-Item -ItemType Directory -Force build\https | Out-Null
$flags = '-std=gnu11', '-Wall', '-Wextra', '-Wshadow', '-Werror'
gcc @flags -O1 -g -fsanitize=undefined '-fsanitize-trap=undefined' -o build\https\frames.exe tests\https\frames.c -lws2_32
if ($LASTEXITCODE) { 'FAIL https: frames build'; exit 1 }
& build\https\frames.exe $FuzzSeconds (Get-Random)
if ($LASTEXITCODE) { "FAIL https: frames (exit $LASTEXITCODE)"; exit 1 }
& build\asaan.exe build tests\https\site.an -o build\https\site.exe | Out-Null
if ($LASTEXITCODE) { 'FAIL https: build'; exit 1 }
& node tests\https\test.mjs
exit $LASTEXITCODE
