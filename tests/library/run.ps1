# Tests the ready functions: random values in C, the log, and the speed. All files go to build\library.
param([switch]$Speed)
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
New-Item -ItemType Directory -Force build\library | Out-Null
$failed = 0
foreach ($kind in @('plain', '-O2'), @('checked', '-O1 -fsanitize=undefined -fsanitize-trap=undefined')) {
  $exe = "build\library\$($kind[0]).exe"
  Remove-Item $exe -ErrorAction SilentlyContinue
  $out = cmd /c "gcc -std=gnu11 $($kind[1]) -Wall -Wextra -Wshadow -Werror -Wno-unused-function -o $exe tests\library\library.c -lws2_32 -lbcrypt 2>&1"
  if ($out) { $out | Select-Object -First 25 }
  if (-not (Test-Path $exe)) { "FAIL library $($kind[0]) did not build"; $failed++; continue }
  & ".\$exe"
  if ($LASTEXITCODE) { "FAIL library $($kind[0]) (exit $LASTEXITCODE)"; $failed++ }
}

# The log goes to the error output, one JSON object in each line.
$env:ASAAN_CHECK_MEMORY = '1'
$log = cmd /c 'build\asaan.exe run tests\library\log.an 2>&1 >nul' | ForEach-Object { "$_" -replace '"time":"[^"]*"', '"time":"T"' }
$want = [IO.File]::ReadAllLines("$PWD\tests\library\log.out")
if (($log -join "`n") -cne ($want -join "`n")) { "FAIL log"; $log; $failed++ } else { 'log: passed' }

# The functions for the browser must give the same as the ones in C.
cmd /c 'build\asaan.exe run tests\library\same.an > build\library\same-c.txt 2>&1'
if ($LASTEXITCODE) { 'FAIL same.an'; Get-Content build\library\same-c.txt; $failed++ }
if ((Get-Command node -ErrorAction SilentlyContinue) -and (Test-Path runtime\browser.js)) {
  cmd /c 'node --no-warnings tests\library\same.mjs > build\library\same-js.txt 2>&1'
  $c = [IO.File]::ReadAllLines("$PWD\build\library\same-c.txt"); $js = [IO.File]::ReadAllLines("$PWD\build\library\same-js.txt")
  $different = @(0..([Math]::Max($c.Count, $js.Count) - 1) | Where-Object { $c[$_] -cne $js[$_] })
  if ($different) { "FAIL library.js: $($different.Count) lines are different"; $different | Select-Object -First 5 | ForEach-Object { "  C:  $($c[$_])"; "  JS: $($js[$_])" }; $failed++ } else { "library.js: $($c.Count) lines are the same as in C" }
} else { 'library.js was not tested here: it needs node and runtime\browser.js' }

if ($Speed) { build\asaan.exe run tests\library\speed.an }
if ($failed) { exit 1 }
'All library tests passed'
