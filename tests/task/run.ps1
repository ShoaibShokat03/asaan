# Builds and runs the tests for tasks and for the HTTP client, normally and with the checks for undefined behaviour.
param([string[]]$Only = @('task_test', 'fetch_test'), [int]$FuzzSeconds = 5)
Set-Location "$PSScriptRoot\..\.."
New-Item -ItemType Directory -Force build | Out-Null
$flags = '-std=gnu11', '-Wall', '-Wextra', '-Wshadow', '-Werror'
$libs = '-lws2_32', '-lsecur32', '-lcrypt32'
foreach ($name in $Only) {
  gcc @flags -O2 -o "build\$name.exe" "tests\task\$name.c" @libs
  if ($LASTEXITCODE) { "FAIL ${name}: build"; exit 1 }
  gcc @flags -O1 -g -fsanitize=undefined '-fsanitize-trap=undefined' -o "build\${name}_ub.exe" "tests\task\$name.c" @libs
  if ($LASTEXITCODE) { "FAIL ${name}: checked build"; exit 1 }
  foreach ($exe in $name, "${name}_ub") {
    & "build\$exe.exe"
    if ($LASTEXITCODE) { "FAIL $exe (exit $LASTEXITCODE)"; exit 1 }
  }
}
if ($Only -contains 'fetch_test') {
  $seed = Get-Random
  & .\build\fetch_test_ub.exe fuzz $FuzzSeconds $seed
  if ($LASTEXITCODE) { "FAIL fetch fuzz (exit $LASTEXITCODE), seed $seed"; exit 1 }
}
