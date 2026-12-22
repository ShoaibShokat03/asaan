# Builds the compiler and runs every test. Two at a time, to stay light on small PCs.
param([int]$FuzzSeconds = 15)
$ErrorActionPreference = 'Continue'
Set-Location $PSScriptRoot
cmd /c build.bat
if ($LASTEXITCODE) { exit 1 }

$worker = {
  param($root, $files)
  Set-Location $root
  $env:ASAAN_CHECK_MEMORY = '1'
  function Invoke-Asaan([string]$Arguments) {
    $i = New-Object Diagnostics.ProcessStartInfo "$root\build\asaan.exe", $Arguments
    $i.UseShellExecute = $false; $i.WorkingDirectory = $root
    $i.RedirectStandardOutput = $true; $i.RedirectStandardError = $true
    $i.StandardOutputEncoding = $i.StandardErrorEncoding = [Text.Encoding]::UTF8
    $p = [Diagnostics.Process]::Start($i)
    $e = $p.StandardError.ReadToEndAsync(); $o = $p.StandardOutput.ReadToEnd()
    $p.WaitForExit()
    [pscustomobject]@{ Out = $o; Err = $e.Result; Code = $p.ExitCode }
  }
  foreach ($f in $files) {
    $kind = Split-Path (Split-Path $f) -Leaf
    if ($kind -in 'run', 'samples') {
      $r = Invoke-Asaan "run `"$f`""
      $out = $f -replace '\.an$', '.out' -replace '\\samples\\', '\tests\samples\'
      $want = [IO.File]::ReadAllText($out).Replace("`r", '')
      $ok = $r.Code -eq 0 -and $r.Out -ceq $want -and $r.Err -eq ''
    } elseif ($kind -eq 'checks') {
      $r = Invoke-Asaan "test `"$f`""
      $want = [IO.File]::ReadAllText(($f -replace '\.an$', '.out')).Replace("`r", '')
      $ok = $r.Code -eq [int]$want.Contains('FAIL') -and $r.Out -ceq $want -and $r.Err -eq ''
    } else {
      $want = ([IO.File]::ReadAllLines($f)[0]) -replace '^// expect: ', ''
      $r = Invoke-Asaan "run `"$f`""
      $ok = $r.Code -eq 1 -and $r.Err.Contains($want)
    }
    if ($ok) { "ok   $kind/$(Split-Path $f -Leaf)" }
    else { "FAIL $kind/$(Split-Path $f -Leaf) (exit $($r.Code))`n  wanted: $want`n  output: $($r.Out)`n  errors: $($r.Err)" }
  }
}
$files = @(Get-ChildItem tests\run, tests\checks, tests\errors, tests\crashes -Filter *.an | ForEach-Object FullName)
$files += @(Get-ChildItem tests\samples -Filter *.out | ForEach-Object { "$PSScriptRoot\samples\$($_.BaseName).an" })
$half = @{ 0 = @(); 1 = @() }
for ($i = 0; $i -lt $files.Count; $i++) { $half[$i % 2] += $files[$i] }
$jobs = 0, 1 | ForEach-Object { Start-Job $worker -ArgumentList $PSScriptRoot, $half[$_] }
$lines = @($jobs | Wait-Job | Receive-Job)
$jobs | Remove-Job
$lines | Where-Object { $_ -like 'FAIL*' }
$failed = @($lines | Where-Object { $_ -like 'FAIL*' }).Count
$passed = @($lines | Where-Object { $_ -like 'ok *' }).Count
"$passed of $($files.Count) tests passed"
if ($passed -ne $files.Count) { $failed++ }

powershell -NoProfile -ExecutionPolicy Bypass -File tests\site\run.ps1
if ($LASTEXITCODE) { $failed++ }

if ($FuzzSeconds) {
  gcc -std=gnu11 -O1 -fsanitize=undefined -fsanitize-trap=undefined '-Wl,--stack,67108864' -o build\fuzz.exe tests\fuzz.c src\util.c src\lexer.c src\parser.c src\types.c src\check.c src\html.c src\generate.c
  $programs = @(Get-ChildItem tests\run -Filter *.an | Where-Object Name -ne 'decimals-random.an' | ForEach-Object FullName) + @(Get-ChildItem samples\0[2-5]*.an, tests\site\site.an, tests\checks\database.an | ForEach-Object FullName)
  $seed = Get-Random
  & .\build\fuzz.exe $FuzzSeconds $seed $programs
  if ($LASTEXITCODE) { "FAIL fuzz (exit $LASTEXITCODE). Seed $seed. The program should be in build\fuzz-last.an"; $failed++ }
}
if ($failed) { exit 1 }
'All good'
