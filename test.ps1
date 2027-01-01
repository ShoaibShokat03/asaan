# Builds the compiler and runs every test. Two at a time, to stay light on small PCs.
# -Part files: the many small programs. -Part others: everything else. Both can run side by side, with -NoBuild.
param([int]$FuzzSeconds = 15, [ValidateSet('all', 'files', 'others')][string]$Part = 'all', [switch]$NoBuild)
$ErrorActionPreference = 'Continue'
Set-Location $PSScriptRoot
# The kept runtime of the tests stays here, away from the one of an installed Asaan.
$local = $env:LOCALAPPDATA; $env:LOCALAPPDATA = "$PSScriptRoot\build\local"
New-Item -ItemType Directory -Force $env:LOCALAPPDATA | Out-Null
if (-not $NoBuild) {
  cmd /c .\build.bat
  if ($LASTEXITCODE) { exit 1 }
}
$failed = 0
if ($Part -ne 'others') {

$worker = {
  param($root, $files)
  Set-Location $root
  $env:ASAAN_CHECK_MEMORY = '1'
  function Invoke-Asaan([string]$Arguments) {
    $i = New-Object Diagnostics.ProcessStartInfo "$root\build\asaan.exe", $Arguments
    $i.UseShellExecute = $false; $i.WorkingDirectory = $root
    $i.RedirectStandardOutput = $true; $i.RedirectStandardError = $true; $i.RedirectStandardInput = $true
    $i.StandardOutputEncoding = $i.StandardErrorEncoding = [Text.Encoding]::UTF8
    $p = [Diagnostics.Process]::Start($i); $p.StandardInput.Close()  # nobody types here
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
      $said = if ([IO.File]::ReadAllLines($f)[0] -match '^// errors: (.+)$') { $r.Err.Contains($Matches[1]) } else { $r.Err -eq '' }
      $ok = $r.Code -eq 0 -and $r.Out -ceq $want -and $said
    } elseif ($kind -eq 'checks') {
      $r = Invoke-Asaan "test `"$f`""
      $r.Out = $r.Out.Replace("$root\", '').Replace("`r", '')
      $want = [IO.File]::ReadAllText(($f -replace '\.an$', '.out')).Replace("`r", '')
      $ok = $r.Code -eq [int]$want.Contains('FAIL') -and $r.Out -ceq $want -and $r.Err -eq ''
    } elseif ($kind -eq 'warnings') {
      $want = ([IO.File]::ReadAllLines($f)[0]) -replace '^// expect: ', ''
      $r = Invoke-Asaan "check `"$f`""
      $ok = $r.Code -eq 0 -and $r.Err.Contains($want) -and [regex]::Matches($r.Err, 'Warning: ').Count -eq 1
    } else {
      $want = ([IO.File]::ReadAllLines($f)[0]) -replace '^// expect: ', ''
      $r = Invoke-Asaan "run `"$f`""
      $ok = $r.Code -eq 1 -and $r.Err.Contains($want)
    }
    if ($ok) { "ok   $kind/$(Split-Path $f -Leaf)" }
    else { "FAIL $kind/$(Split-Path $f -Leaf) (exit $($r.Code))`n  wanted: $want`n  output: $($r.Out)`n  errors: $($r.Err)" }
  }
}
$files = @(Get-ChildItem tests\run, tests\checks, tests\errors, tests\crashes, tests\warnings -Filter *.an | ForEach-Object FullName)
$files += @(Get-ChildItem tests\samples -Filter *.out | ForEach-Object { "$PSScriptRoot\samples\$($_.BaseName).an" })
Remove-Item settings.json, build\test-files -Recurse -Force -ErrorAction SilentlyContinue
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

# The second visit finds the file of the first one.
$text = (& build\asaan.exe run samples\06-files-and-json.an | Out-String).Trim()
if ($text -cne 'Welcome Guest, visit number 2') { "FAIL sample 6, second visit: $text"; $failed++ }
Remove-Item settings.json -ErrorAction SilentlyContinue
}
if ($Part -eq 'files') { $env:LOCALAPPDATA = $local; if ($failed) { exit 1 }; 'All good'; exit }

powershell -NoProfile -ExecutionPolicy Bypass -File tests\folder.ps1
if ($LASTEXITCODE) { $failed++ }

powershell -NoProfile -ExecutionPolicy Bypass -File tests\words-doc.ps1
if ($LASTEXITCODE) { $failed++ }

powershell -NoProfile -ExecutionPolicy Bypass -File tests\ask.ps1
if ($LASTEXITCODE) { $failed++ }

powershell -NoProfile -ExecutionPolicy Bypass -File tests\cache.ps1
if ($LASTEXITCODE) { $failed++ }

powershell -NoProfile -ExecutionPolicy Bypass -File tests\std\run.ps1
if ($LASTEXITCODE) { $failed++ }

powershell -NoProfile -ExecutionPolicy Bypass -File tests\library\run.ps1
if ($LASTEXITCODE) { $failed++ }

powershell -NoProfile -ExecutionPolicy Bypass -File tests\site\run.ps1
if ($LASTEXITCODE) { $failed++ }

powershell -NoProfile -ExecutionPolicy Bypass -File tests\server\run.ps1
if ($LASTEXITCODE) { $failed++ }

foreach ($name in 'numbers', 'async', 'db', 'store', 'auth', 'login', 'tools', 'look', 'pages', 'screens') {
  powershell -NoProfile -ExecutionPolicy Bypass -File "tests\$name\run.ps1"
  if ($LASTEXITCODE) { $failed++ }
}

if (Get-Command node -ErrorAction SilentlyContinue) {
  node tests\live\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\live-data\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\live-data\shared.mjs
  if ($LASTEXITCODE) { $failed++ }
  node --expose-internals tests\small-files\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\offline\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\needed\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\signature\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\events\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\window\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\browser-library\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\without-js\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\live\hot.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\cores\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\features\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\features\pause.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\features\many-servers.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\features\user-language.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\features\send-zip.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\features\picture-sizes.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\features\traces.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ready-libraries\qr.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ready-libraries\browser.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\features\supabase-login.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\storage\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\pdf-read\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\pdf-small\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\webp\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\video\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\parts-page\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\client-sockets\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\services\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\more\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ai\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ai\talk.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ai\system.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ai\work.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ai\agent.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ai\team.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ai\voice.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ai\company.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ai\computers.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ai\servers.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ai\services.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\ai\office.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\helper\tools.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\memory\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  foreach ($name in 'clicks', 'speed-page', 'web-check') {
    node "tests\$name\test.mjs"
    if ($LASTEXITCODE) { $failed++ }
  }
  node tests\sockets\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\packages\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\types\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\companies\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\members\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\freed\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\gif\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  powershell -NoProfile -ExecutionPolicy Bypass -File tests\https\run.ps1
  if ($LASTEXITCODE) { $failed++ }
  node tests\check-guide.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\learn\test.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\learn\browser.mjs
  if ($LASTEXITCODE) { $failed++ }
  node tests\data-page\test.mjs
  if ($LASTEXITCODE) { $failed++ }
} else { 'skip  live tests and guide: Node.js is not installed' }

powershell -NoProfile -ExecutionPolicy Bypass -File installer\test-kept-runtime.ps1
if ($LASTEXITCODE) { $failed++ }

if ($FuzzSeconds) {
  gcc -std=gnu11 -O1 -fsanitize=undefined -fsanitize-trap=undefined '-Wl,--stack,67108864' -o build\fuzz.exe tests\fuzz.c build\runtime_text.c (Get-ChildItem src -Filter *.c | Where-Object Name -notin main.c, tools.c, dev.c, lsp.c, learn.c, learn_server.c, web_check.c, guide.c, repair.c, mcp_server.c | ForEach-Object { "src\$($_.Name)" })
  $programs = @(Get-ChildItem tests\run -Filter *.an | Where-Object Name -ne 'decimals-random.an' | ForEach-Object FullName) + @(Get-ChildItem samples\0[2-5]*.an, tests\site\site.an, tests\server\server.an, tests\server\files.an, tests\login\site.an, tests\pages\site\site.an, samples\15-shop-website.an, samples\12-private-notes.an, tests\checks\database.an, tests\checks\store.an, tests\store\changes.an, tests\store\databases.an, samples\14-shop.an, tests\look\look.an, samples\08-counter.an, tests\screens\app.an | ForEach-Object FullName)
  $seed = Get-Random
  & .\build\fuzz.exe $FuzzSeconds $seed $programs
  if ($LASTEXITCODE) { "FAIL fuzz (exit $LASTEXITCODE). Seed $seed. The program should be in build\fuzz-last.an"; $failed++ }
}
$env:LOCALAPPDATA = $local
if ($failed) { exit 1 }
'All good'
