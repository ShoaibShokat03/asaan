# Builds and runs the HTTP tests, then the fuzz tests.
param([int]$FuzzSeconds = 5)
Set-Location "$PSScriptRoot\..\.."
New-Item -ItemType Directory -Force build | Out-Null
$flags = '-std=gnu11', '-Wall', '-Wextra', '-Wshadow', '-Werror'
foreach ($name in 'http_test', 'server_test') {
  gcc @flags -O2 -o "build\$name.exe" "tests\http\$name.c" -lws2_32
  if ($LASTEXITCODE) { "FAIL ${name}: build"; exit 1 }
  gcc @flags -O1 -g -fsanitize=undefined '-fsanitize-trap=undefined' -o "build\${name}_ub.exe" "tests\http\$name.c" -lws2_32
  if ($LASTEXITCODE) { "FAIL ${name}: checked build"; exit 1 }
}
Get-Content runtime\runtime.h, runtime\json.h, runtime\task.h, runtime\http.h, runtime\fetch.h, tests\http\joined.c | Set-Content build\joined.c
gcc -std=gnu11 -O2 -Iruntime -o build\joined.exe build\joined.c -lws2_32 -lsecur32
if ($LASTEXITCODE) { 'FAIL http: joined build'; exit 1 }
$seed = Get-Random
foreach ($run in @('joined'), @('http_test'), @('http_test_ub'), @('server_test'), @('server_test_ub'), @('http_test_ub', 'fuzz', $FuzzSeconds, $seed), @('server_test_ub', 'fuzz', $FuzzSeconds, $seed)) {
  $rest = @($run | Select-Object -Skip 1)
  & "build\$($run[0]).exe" @rest
  if ($LASTEXITCODE) { "FAIL $run (exit $LASTEXITCODE)"; exit 1 }
}
