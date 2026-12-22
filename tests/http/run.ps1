# Builds and runs the HTTP tests, then the fuzz test.
param([int]$FuzzSeconds = 5)
Set-Location "$PSScriptRoot\..\.."
New-Item -ItemType Directory -Force build | Out-Null
$flags = '-std=gnu11', '-Wall', '-Wextra', '-Wshadow', '-Werror'
gcc @flags -O2 -o build\http_test.exe tests\http\http_test.c -lws2_32
if ($LASTEXITCODE) { 'FAIL http: build'; exit 1 }
gcc @flags -O1 -g -fsanitize=undefined '-fsanitize-trap=undefined' -o build\http_fuzz.exe tests\http\http_test.c -lws2_32
if ($LASTEXITCODE) { 'FAIL http: fuzz build'; exit 1 }
Get-Content runtime\runtime.h, runtime\json.h, runtime\http.h, tests\http\joined.c | Set-Content build\joined.c
gcc -std=gnu11 -O2 -o build\joined.exe build\joined.c -lws2_32
if ($LASTEXITCODE) { 'FAIL http: joined build'; exit 1 }
$seed = Get-Random
foreach ($run in @('joined'), @('http_test'), @('http_fuzz'), @('http_fuzz', 'fuzz', $FuzzSeconds, $seed)) {
  $rest = @($run | Select-Object -Skip 1)
  & "build\$($run[0]).exe" @rest
  if ($LASTEXITCODE) { "FAIL $run (exit $LASTEXITCODE)"; exit 1 }
}
