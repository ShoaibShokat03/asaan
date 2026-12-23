# Builds and runs the tests of std.h. All files go to build\std.
param([string[]]$Only = @('std'))
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
New-Item -ItemType Directory -Force build\std | Out-Null
$failed = 0
foreach ($t in $Only) {
  foreach ($kind in @('plain', '-O2'), @('checked', '-O1 -fsanitize=undefined -fsanitize-trap=undefined')) {
    $exe = "build\std\$t-$($kind[0]).exe"
    Remove-Item $exe -ErrorAction SilentlyContinue
    $out = cmd /c "gcc -std=gnu11 $($kind[1]) -Wall -Wextra -Wshadow -Werror -Wno-unused-function -o $exe tests\std\$t.c -lws2_32 -lbcrypt 2>&1"
    if ($out) { $out | Select-Object -First 25 }
    if (-not (Test-Path $exe)) { "FAIL $t did not build"; $failed++; continue }
    # A new folder for each run: the test makes files and folders there.
    $folder = "$PWD\build\std\$($kind[0])-$(Get-Random)"
    New-Item -ItemType Directory -Force "$folder\files" | Out-Null
    & ".\$exe" $folder
    if ($LASTEXITCODE) { "FAIL $t $($kind[0]) (exit $LASTEXITCODE)"; $failed++ }
  }
}
if ($failed) { exit 1 }
'All std tests passed'
