# Builds and runs the tests of crypto.h and auth.h. All files go to build\auth.
param([string[]]$Only = @('crypto', 'auth'))
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
New-Item -ItemType Directory -Force build\auth | Out-Null
$failed = 0
# gcc wrongly thinks that an empty text in http.h is read, so that one warning is off.
foreach ($t in $Only) {
  foreach ($kind in @('plain', '-O2'), @('checked', '-O1 -fsanitize=undefined -fsanitize-trap=undefined')) {
    $exe = "build\auth\$t-$($kind[0]).exe"
    Remove-Item $exe -ErrorAction SilentlyContinue
    $out = cmd /c "gcc -std=gnu11 $($kind[1]) -Wall -Wextra -Wshadow -Werror -Wno-unused-function -Wno-maybe-uninitialized -o $exe tests\auth\$t.c -lws2_32 -lbcrypt 2>&1"
    if ($out) { $out | Select-Object -First 25 }
    if (-not (Test-Path $exe)) { "FAIL $t did not build"; $failed++; continue }
    & ".\$exe" "$PWD\build\auth"
    if ($LASTEXITCODE) { "FAIL $t $($kind[0]) (exit $LASTEXITCODE)"; $failed++ }
  }
}
# All parts pasted into one file, as the compiler does, without optimizing.
Get-Content runtime\runtime.h, runtime\values.h, runtime\json.h, runtime\http.h, runtime\db.h, runtime\crypto.h, runtime\auth.h, runtime\std.h, tests\auth\joined.c -Encoding UTF8 | Set-Content build\auth\joined.c -Encoding UTF8
gcc -std=gnu11 -O0 -w -Iruntime -o build\auth\joined.exe build\auth\joined.c -lws2_32 -lbcrypt
if ($LASTEXITCODE) { 'FAIL joined build'; $failed++ } else { & .\build\auth\joined.exe; if ($LASTEXITCODE) { 'FAIL joined'; $failed++ } }
if ($failed) { exit 1 }
'All auth tests passed'
