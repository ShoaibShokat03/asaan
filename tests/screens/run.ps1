# Pages with JavaScript: the C side, then real websites with their JavaScript in node, on the fake page of dom.mjs.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
$out = 'build\screens'
Remove-Item $out -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $out | Out-Null
$flags = '-std=gnu11', '-Wall', '-Wextra', '-Wshadow', '-Werror', '-Wno-unused-function', '-Wno-unused-variable', '-Wno-unused-const-variable', '-Wno-format-truncation'
gcc @flags -O2 -o "$out\screen_test.exe" tests\screens\screen_test.c -lws2_32
if ($LASTEXITCODE) { 'FAIL screens: build'; exit 1 }
gcc @flags -O1 -g -fsanitize=undefined '-fsanitize-trap=undefined' -o "$out\screen_check.exe" tests\screens\screen_test.c -lws2_32
if ($LASTEXITCODE) { 'FAIL screens: build with checks'; exit 1 }
foreach ($program in 'screen_test', 'screen_check') {
  & "$out\$program.exe"
  if ($LASTEXITCODE) { "FAIL screens: $program (exit $LASTEXITCODE)"; exit 1 }
  & "$out\$program.exe" write "$out\$program.txt" | Select-String 'FAIL'
}
if ((Get-FileHash "$out\screen_test.txt").Hash -ne (Get-FileHash "$out\screen_check.txt").Hash) { 'FAIL screens: the two builds give different results'; exit 1 }
if (-not (Get-Command node -ErrorAction SilentlyContinue)) { 'FAIL screens: node is needed for these tests'; exit 1 }

$bad = 0
$port = Get-Random -Minimum 21000 -Maximum 40000
$env:ASAAN_CHECK_MEMORY = '1'; $env:DATABASE_URL = "sqlite:build/screens/notes.db"
$sites = @()
foreach ($file in 'tests\screens\app.an', 'samples\08-counter.an', 'samples\10-notes-app.an', 'samples\09-todo-styled.an', 'tests\screens\layout.an', 'samples\14-shop.an', 'samples\15-shop-website.an', 'tests\pages\counter\site.an') {
  $name = $file.Replace('tests\pages\', '').Replace('\', '-') -replace '(tests-screens|samples)-|\.an$'
  cmd /c "build\asaan.exe build $file -o $out\$name.exe 2>&1"
  if ($LASTEXITCODE) { "FAIL screens: $file does not build"; $bad++; continue }
  $env:PORT = "$port"
  $p = Start-Process "$out\$name.exe" -PassThru -NoNewWindow -RedirectStandardOutput "$out\$name.out" -RedirectStandardError "$out\$name.err"
  $null = $p.Handle
  $sites += @{ name = $name; process = $p; at = "http://localhost:$port" }
  $port++
}
if (-not $bad) {
  Start-Sleep -Milliseconds 500
  node tests\screens\test.mjs "$out\screen_test.txt" $sites.at
  if ($LASTEXITCODE) { 'FAIL screens: node'; $bad++ }
  if ($env:ASAAN_TEST_BROWSER) { # the path of Edge or Chrome
    $edge = Start-Process $env:ASAAN_TEST_BROWSER "--headless --disable-gpu --no-first-run --remote-debugging-port=$port --user-data-dir=`"$PWD\$out\browser`" about:blank" -PassThru
    node tests\screens\browser.mjs $port $sites.at
    if ($LASTEXITCODE) { 'FAIL screens: browser'; $bad++ }
    & taskkill.exe /t /f /pid $edge.Id 2>&1 | Out-Null
  }
}
foreach ($site in $sites) {
  & curl.exe -s --max-time 10 "$($site.at)/-stop" | Out-Null
  if (-not $site.process.WaitForExit(10000)) { & taskkill.exe /t /f /pid $site.process.Id | Out-Null; "FAIL screens: $($site.name) does not stop"; $bad++ }
  $log = [IO.File]::ReadAllText("$PWD\$out\$($site.name).err")
  # app.an fails on purpose, and says why here, not to the visitor. Such a stop also ends the memory check.
  $wanted = if ($site.name -eq 'app') { 'never-in-the-browser-2 is gone' } else { '^$' }
  if ($log -notmatch $wanted -or ($site.name -ne 'app' -and $site.process.ExitCode)) { "FAIL screens: memory or log of $($site.name) (exit $($site.process.ExitCode))"; $log; $bad++ }
}
if ($bad) { exit 1 }
'screens: all good'
