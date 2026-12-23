# Builds, and runs only the tests whose names match: some.ps1 "try|loose"
param([string]$Name = '.', [switch]$NoBuild)
Set-Location "$PSScriptRoot\.."
$env:ASAAN_CHECK_MEMORY = '1'; $env:NO_PAUSE = '1'
if (-not $NoBuild) { cmd /c "build.bat 2>&1"; if ($LASTEXITCODE) { exit 1 } }
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$bad = 0; $good = 0
foreach ($f in Get-ChildItem tests\run, tests\errors, tests\crashes, tests\warnings -Filter *.an | Where-Object BaseName -match $Name) {
  $command = if ($f.Directory.Name -eq 'warnings') { 'check' } else { 'run' }
  $text = (cmd /c "build\asaan.exe $command `"$($f.FullName)`" 2>&1" | Out-String).Replace("`r", '')
  $code = $LASTEXITCODE
  if ($f.Directory.Name -eq 'run') { $ok = $code -eq 0 -and $text.TrimEnd() -eq ([IO.File]::ReadAllText(($f.FullName -replace '\.an$', '.out'))).Replace("`r", '').TrimEnd() }
  else { $ok = $code -eq [int]($command -eq 'run') -and $text.Contains(((Get-Content $f.FullName -TotalCount 1 -Encoding UTF8) -replace '^// expect: ', '')) }
  if ($ok) { $good++ } else { $bad++; "FAIL $($f.Name) (exit $code)`n$text" }
}
"$good good, $bad bad"
