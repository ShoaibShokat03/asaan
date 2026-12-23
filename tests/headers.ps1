# Every file of the runtime compiles alone without a warning, with and without memory that has an owner.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\.."
New-Item -ItemType Directory -Force build | Out-Null
$bad = 0
foreach ($n in 'runtime', 'library', 'values', 'std', 'library_std', 'task', 'http', 'web', 'fetch', 'client', 'keyboard') {
  [IO.File]::WriteAllText("$PWD\build\header.c", "#include `"../runtime/$n.h`"`nint main(void) { return 0; }`n")
  foreach ($more in '', '-DAN_NO_OWNERS') {
    if ($more -and $n -notin 'runtime', 'library', 'values', 'std', 'library_std', 'keyboard') { continue }
    $out = cmd /c "gcc -std=gnu11 -O1 $more -Wall -Wextra -Wshadow -Wno-unused-function -Wno-unused-variable -o build\header.exe build\header.c -lws2_32 -lbcrypt -lsecur32 2>&1"
    if ($LASTEXITCODE -or $out) { "FAIL header $n $more"; $out | Select-Object -First 25; $bad++ }
  }
}
if ($bad) { exit 1 }
'headers: all good'
