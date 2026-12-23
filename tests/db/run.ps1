# Builds and runs the database tests. All files go to build\db.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
Remove-Item build\db -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force build\db | Out-Null
$failed = 0
if (-not $env:AN_TEST_LIBPQ -and (Test-Path C:\php\libpq.dll)) { $env:AN_TEST_LIBPQ = 'C:\php\libpq.dll' } # part of PHP, only read
$tests = 'shared', 'sqlite', 'fake', 'store'
if (Test-Path runtime\task.h) { $tests += 'together' } # tasks are made in another part of the project
foreach ($t in $tests) {
  # Unused functions are normal here: each program uses only a part of the runtime.
  $out = cmd /c "gcc -std=gnu11 -O1 -Wall -Wextra -Wshadow -Wno-unused-function -Wno-unused-variable -fsanitize=undefined -fsanitize-trap=undefined -o build\db\$t.exe tests\db\$t.c -lws2_32 2>&1"
  if ($out) { $out | Select-Object -First 40; $failed++ }
  if (-not (Test-Path "build\db\$t.exe")) { "FAIL $t did not build"; continue }
  & ".\build\db\$t.exe" "$PWD\build\db"
  if ($LASTEXITCODE) { "FAIL $t (exit $LASTEXITCODE)"; $failed++ }
}
if ($failed) { exit 1 }
'All database tests passed. PostgreSQL and MySQL were tested only without a real server.'
