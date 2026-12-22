# Builds and runs the JSON tests, then the fuzz test.
param([int]$FuzzSeconds = 5)
Set-Location "$PSScriptRoot\..\.."
New-Item -ItemType Directory -Force build | Out-Null
$flags = '-std=gnu11', '-Wall', '-Wextra', '-Wshadow', '-Werror'
gcc @flags -O2 -o build\json_test.exe tests\json\json_test.c
if ($LASTEXITCODE) { 'FAIL json: build'; exit 1 }
gcc @flags -O1 -g -fsanitize=undefined '-fsanitize-trap=undefined' -o build\json_fuzz.exe tests\json\json_test.c
if ($LASTEXITCODE) { 'FAIL json: fuzz build'; exit 1 }
$seed = Get-Random
foreach ($run in @('json_test'), @('json_fuzz'), @('json_fuzz', 'fuzz', $FuzzSeconds, $seed)) {
  $rest = @($run | Select-Object -Skip 1)
  & "build\$($run[0]).exe" @rest
  if ($LASTEXITCODE) { "FAIL $run (exit $LASTEXITCODE)"; exit 1 }
}
