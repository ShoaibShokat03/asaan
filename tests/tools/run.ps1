# Tests the tools around the language: new, dev, format, check --json, and the language server.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
$root = "$PWD"; $asaan = "$root\build\asaan.exe"; $t = "$root\build\tools test"
Remove-Item $t -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $t | Out-Null
$script:bad = 0; $script:count = 0
function Check([string]$name, [bool]$ok, $detail) { $script:count++; if (-not $ok) { "FAIL tools: $name`n     $detail"; $script:bad++ } }
function Invoke-Asaan([string]$arguments, [string]$folder = $t) {
  $i = New-Object Diagnostics.ProcessStartInfo $asaan, $arguments
  $i.UseShellExecute = $false; $i.WorkingDirectory = $folder; $i.RedirectStandardOutput = $i.RedirectStandardError = $true
  $i.StandardOutputEncoding = $i.StandardErrorEncoding = [Text.Encoding]::UTF8
  $p = [Diagnostics.Process]::Start($i); $e = $p.StandardError.ReadToEndAsync(); $o = $p.StandardOutput.ReadToEnd(); $p.WaitForExit()
  [pscustomobject]@{ Code = $p.ExitCode; Out = $o; Err = $e.Result }
}
function Write-Text([string]$path, [string]$text) { [IO.File]::WriteAllText("$t\$path", $text) }
# Our own temporary folder, because other programs can use Asaan at the same time.
$temp = "$t\temp"; $env:TEMP = $temp; New-Item -ItemType Directory -Force $temp | Out-Null
$env:LOCALAPPDATA = "$t\local"; New-Item -ItemType Directory -Force $env:LOCALAPPDATA | Out-Null # its own kept runtime too
function Get-Leftover { @(Get-ChildItem $temp -Directory -Filter 'asaan-*' | ForEach-Object Name) }
function Get-Programs { @(Get-CimInstance Win32_Process -Filter "Name='program.exe'" | Where-Object { "$($_.ExecutablePath)".StartsWith($temp, 'OrdinalIgnoreCase') } | ForEach-Object ProcessId) }

# ---------- new ----------
foreach ($kind in 'website', 'api', 'program') {
  $r = Invoke-Asaan "new my-$kind $kind"
  Check "new $kind" ($r.Code -eq 0 -and (Test-Path "$t\my-$kind\main.an") -and (Test-Path "$t\my-$kind\.gitignore")) $r
  $r = Invoke-Asaan 'test main.an' "$t\my-$kind"; Check "tests of the new $kind" ($r.Code -eq 0 -and $r.Out -match '1 passed') $r
  $r = Invoke-Asaan 'format --check main.an' "$t\my-$kind"; Check "style of the new $kind" ($r.Code -eq 0) $r
}
$r = Invoke-Asaan 'run main.an' "$t\my-program"; Check 'the new program runs' ($r.Out -match 'Together: 6.2') $r
Write-Text 'my-program\main.an' 'mine'
$r = Invoke-Asaan 'new my-program program'; Check 'new never writes over a folder' ($r.Code -eq 2 -and [IO.File]::ReadAllText("$t\my-program\main.an") -eq 'mine') $r
$r = Invoke-Asaan 'new my-login login'; $r2 = Invoke-Asaan 'check main.an' "$t\my-login"; $r3 = Invoke-Asaan 'format --check main.an' "$t\my-login"
Check 'new login' ($r.Code -eq 0 -and $r2.Code -eq 0 -and $r3.Code -eq 0 -and [IO.File]::ReadAllText("$t\my-login\main.an").StartsWith('// A website with accounts, ')) "$r $r2 $r3"
foreach ($name in '..\up', 'a/b', 'C:\x', 'con', 'COM1', '"a b"', '.', '""', 'x.') { $r = Invoke-Asaan "new $name"; Check "new refuses $name" ($r.Code -eq 2) $r }
$r = Invoke-Asaan 'new shop game'; Check 'new refuses another kind' ($r.Code -eq 2 -and -not (Test-Path "$t\shop")) $r

# ---------- format ----------
$ugly = "fn main( ){`r`n`r`n`r`nlet a=[1,2 ,3]   // three`r`n  if a.length>2{print( `"{ a }`" )}`r`n  else{ print(-1) }`r`n}`r`n"
$good = "fn main() {`r`n  let a = [1, 2, 3]   // three`r`n  if a.length > 2 { print(`"{ a }`") } else { print(-1) }`r`n}`r`n"
Write-Text 'ugly.an' $ugly
$r = Invoke-Asaan 'format --check ugly.an'; Check 'format --check only looks' ($r.Code -eq 1 -and [IO.File]::ReadAllText("$t\ugly.an") -ceq $ugly) $r
$r = Invoke-Asaan 'format ugly.an'; Check 'format' ($r.Code -eq 0 -and [IO.File]::ReadAllText("$t\ugly.an") -ceq $good) ([IO.File]::ReadAllText("$t\ugly.an"))
$r = Invoke-Asaan 'format --check ugly.an'; Check 'format --check is happy' ($r.Code -eq 0) $r
Write-Text 'open.an' "fn main() {`n   print(1`n"
$r = Invoke-Asaan 'format open.an'; Check 'format leaves a file with a mistake' ($r.Code -eq 1 -and [IO.File]::ReadAllText("$t\open.an") -ceq "fn main() {`n   print(1`n" -and -not (Test-Path "$t\open.an.new")) $r

foreach ($dots in '[2.  1]', '[2 .1]', '[2 . 1]') { # wrong code, but it must not become 2.1
  Write-Text 'dots.an' "print($dots)`n"
  $r = Invoke-Asaan 'format dots.an'; Check "format $dots" ($r.Code -eq 0 -and [IO.File]::ReadAllText("$t\dots.an") -notmatch '2\.1') "$r $([IO.File]::ReadAllText("$t\dots.an"))"
}

# ---------- check --json ----------
Write-Text 'two.an' "print(one)`nprint(`"$([char]0x633) {two}`")`n"
$r = Invoke-Asaan 'check --json two.an'; $j = $r.Out | ConvertFrom-Json
Check 'check --json' ($r.Code -eq 1 -and $r.Err -eq '' -and $j.version -eq 1 -and -not $j.ok -and $j.errors.Count -eq 2 -and $j.errors[0].line -eq 1 -and $j.errors[0].column -eq 7 -and $j.errors[0].endColumn -eq 10 -and $j.errors[1].line -eq 2 -and $j.errors[1].column -eq 11 -and $j.errors[0].message -match 'one' -and $j.errors[0].file -eq 'two.an') $r
Write-Text 'fine.an' "print(1)`n"
$r = Invoke-Asaan 'check fine.an --json'; Check 'check --json without errors' ($r.Code -eq 0 -and $r.Out.Trim() -ceq '{"version":1,"ok":true,"errors":[],"warnings":[]}') $r
Write-Text 'unused.an' "let one = 1`nprint(2)`n"
$r = Invoke-Asaan 'check --json unused.an'; $j = $r.Out | ConvertFrom-Json
Check 'check --json with a warning' ($r.Code -eq 0 -and $r.Err -eq '' -and $j.ok -and $j.errors.Count -eq 0 -and $j.warnings.Count -eq 1 -and $j.warnings[0].line -eq 1 -and $j.warnings[0].column -eq 5 -and $j.warnings[0].message -match 'never used') $r

New-Item -ItemType Directory -Force "$t\parts" | Out-Null
Write-Text 'parts\bad.an' "`n`nexport fn bad(): int { return nope }`n"; Write-Text 'uses.an' "import { bad } from `"./parts/bad.an`"`nprint(bad())`n"
$r = Invoke-Asaan 'check --json uses.an'; $j = $r.Out | ConvertFrom-Json
Check 'check --json shows the file of an import' ($r.Code -eq 1 -and $j.errors.Count -eq 1 -and $j.errors[0].file -eq 'parts/bad.an' -and $j.errors[0].line -eq 3 -and $j.errors[0].column -eq 31) $r

# ---------- the C code before and after format, for every program ----------
$src = Get-ChildItem src -Filter *.c | Where-Object Name -notin main.c, tools.c, dev.c, lsp.c, learn.c, learn_server.c, web_check.c, guide.c, repair.c, mcp_server.c | ForEach-Object { "src\$($_.Name)" }
gcc -std=gnu11 -O1 -DAN_NO_LINES '-Wl,--stack,67108864' -o build\format-test.exe tests\tools\format.c build\runtime_text.c $src
$programs = Get-ChildItem samples, tests, templates -Recurse -File -Filter *.an | ForEach-Object { $_.FullName.Substring($root.Length + 1) } # short names in groups, because a command line has a limit
for ($i = 0; $i -lt $programs.Count; $i += 400) {
  & build\format-test.exe $programs[$i..([Math]::Min($i + 399, $programs.Count - 1))]
  if ($LASTEXITCODE) { $script:bad++ }
}

# ---------- the language server ----------
if (Get-Command node -ErrorAction SilentlyContinue) { node tests\tools\lsp.mjs build\asaan.exe "$t\lsp" 2>&1; if ($LASTEXITCODE) { $script:bad++ } }
else { 'lsp: not tested, because node is not installed' }

# ---------- dev ----------
gcc -o build\press.exe tests\tools\press.c
$port = Get-Random -Minimum 21000 -Maximum 40000; $site = "http://localhost:$port"; $env:PORT = "$port"
Remove-Item env:DATABASE_URL -ErrorAction SilentlyContinue
function Start-Dev([string]$file, [string]$folder) {
  $i = New-Object Diagnostics.ProcessStartInfo $asaan, "dev $file"
  $i.UseShellExecute = $false; $i.CreateNoWindow = $true; $i.WorkingDirectory = $folder; $i.RedirectStandardOutput = $i.RedirectStandardError = $true
  $p = [Diagnostics.Process]::Start($i)
  $p | Add-Member Out $p.StandardOutput.ReadToEndAsync(); $p | Add-Member Err $p.StandardError.ReadToEndAsync(); $p
}
function Get-Page([string]$path) { (& curl.exe -s -i --max-time 5 "$site$path" | Out-String) }
function Wait-Page([string]$name, [string]$path, [string]$want, [string]$never) {
  $text = ''; $end = (Get-Date).AddSeconds(40)
  while ((Get-Date) -lt $end) { $text = Get-Page $path; if ($text -match $want -and -not ($never -and $text -match $never)) { break }; Start-Sleep -Milliseconds 100 }
  Check $name ($text -match $want -and -not ($never -and $text -match $never)) $text
}
New-Item -ItemType Directory -Force "$t\site\parts", "$t\site\public" | Out-Null
$page = "import { word } from `"./parts/word.an`"`npage `"/`" () allow public { heading(`"One {word()} {env(`"MARK`") ?? `"none`"}`") }`n"
Write-Text 'site\main.an' "page `"/`" () allow public { heading(wrong) }`n"
$dev = Start-Dev 'main.an' "$t\site"
Wait-Page 'dev shows a mistake before the first good version' '/-asaan/state' 'wrong.*does not exist.*line 1'
Check 'the page of the mistake has the helper' ((Get-Page '/') -match '<script src="/-asaan/dev.js\?\d+"></script>') ''
Write-Text 'site\main.an' $page
Wait-Page 'dev shows a missing import' '/-asaan/state' 'there is no such file'
Write-Text 'site\parts\word.an' "export fn word(): string { return `"first`" }`n"
Wait-Page 'dev starts when the import is there' '/' '<h1[^>]*>One first none</h1>'
Check 'the mistake is gone' ((Get-Page '/-asaan/state') -match '"problem":""') ''
$build = [regex]::Match((Get-Page '/-asaan/state'), '"build":"(\d+)"').Groups[1].Value
Write-Text 'site\parts\word.an' "export fn word(): string { return `"second`" }`n"
Wait-Page 'dev sees a change in an import' '/' '<h1[^>]*>One second none</h1>'
Check 'the build has another number' ([regex]::Match((Get-Page '/-asaan/state'), '"build":"(\d+)"').Groups[1].Value -ne $build) ''
Write-Text 'site\.env' "MARK=yes`n"
Wait-Page 'dev sees .env' '/' '<h1[^>]*>One second yes</h1>'
$build = [regex]::Match((Get-Page '/-asaan/state'), '"build":"(\d+)"').Groups[1].Value
Write-Text 'site\public\a.css' 'a{}'
Wait-Page 'dev sees the public folder' '/-asaan/state' '"build":"\d+"' "`"build`":`"$build`""
Write-Text 'site\main.an' $page.Replace('heading(', 'heading(1 + ')
Wait-Page 'dev shows a new mistake' '/-asaan/state' 'Error: .*main.an, line 2'
Check 'the last good version keeps running' ((Get-Page '/') -match '<h1[^>]*>One second yes</h1>') (Get-Page '/')
Write-Text 'site\main.an' $page.Replace('One', 'Two')
Wait-Page 'dev goes on after the mistake' '/' '<h1[^>]*>Two second yes</h1>'
Check 'the script' ((Get-Page '/-asaan/dev.js') -match 'text/javascript[\s\S]*location.reload') ''
Check 'one program runs' (@(Get-Programs).Count -eq 1) (Get-Programs)
if ($env:ASAAN_TEST_BROWSER) { # a real browser: it must reload by itself, and show the mistake
  $edge = Start-Process $env:ASAAN_TEST_BROWSER "--headless --disable-gpu --no-first-run --remote-debugging-port=$($port + 1) --user-data-dir=`"$t\browser`" $site/" -PassThru
  node tests\tools\browser.mjs ($port + 1) "$t\site\main.an"; if ($LASTEXITCODE) { $script:bad++ }
  & taskkill.exe /t /f /pid $edge.Id 2>&1 | Out-Null
}
build\press.exe $dev.Id
Check 'Ctrl+C stops dev' ($dev.WaitForExit(8000) -and $dev.ExitCode -eq 0) $dev.ExitCode
if (-not $dev.HasExited) { $dev.Kill() }
Check 'dev leaves no program' (@(Get-Programs).Count -eq 0) (Get-Programs)
Check 'dev shows the mistake in its window' ($dev.Err.Result -match 'last good version keeps running') $dev.Err.Result
$left = @(Get-Leftover); Check 'nothing is left in the temporary folder' ($left.Count -eq 0) ($left -join ', ')

# Ctrl+C while gcc is working.
$dev = Start-Dev 'main.an' "$t\my-website"
Start-Sleep -Milliseconds 700
build\press.exe $dev.Id
Check 'Ctrl+C during a build' ($dev.WaitForExit(8000) -and $dev.ExitCode -eq 0) "$($dev.ExitCode) $($dev.Err.Result)"
foreach ($i in 1..20) { $left = @(Get-Leftover); if ($left.Count -eq 0 -and @(Get-Programs).Count -eq 0) { break }; Start-Sleep -Milliseconds 250 } # a busy PC needs a moment
Check 'nothing is left after that' ($left.Count -eq 0 -and @(Get-Programs).Count -eq 0) ($left -join ', ')

# When dev is killed, its program ends too.
$dev = Start-Dev 'main.an' "$t\my-website"
Wait-Page 'the new website in dev' '/' '<h1[^>]*>My notes</h1>'
& curl.exe -s -d 'text=Hello' "$site/add" | Out-Null
Check 'the new website saves a note' ((Get-Page '/') -match 'Hello') ''
$dev.Kill(); $dev.WaitForExit(); Start-Sleep -Milliseconds 500
Check 'killing dev ends its program' (@(Get-Programs).Count -eq 0) (Get-Programs)
Get-Leftover | ForEach-Object { Remove-Item "$temp\$_" -Recurse -Force -ErrorAction SilentlyContinue }

# Without PORT, dev takes the next port when 8080 is busy, and keeps it. A program with `run` stops.
$old = $env:PORT; $env:PORT = '8080'
$busy = $null; try { $busy = New-Object Net.Sockets.TcpListener ([Net.IPAddress]::Loopback), 8080; $busy.ExclusiveAddressUse = $true; $busy.Start() } catch { $busy = $null } # or another program has it already
$r = Invoke-Asaan 'run main.an' "$t\my-website"; Check 'run stops when the port is busy' ($r.Code -eq 1 -and $r.Err -match 'could not start on port 8080') $r
Remove-Item env:PORT
$dev = Start-Dev 'main.an' "$t\my-website"
$found = 0; $end = (Get-Date).AddSeconds(40)
while (-not $found -and (Get-Date) -lt $end) {
  Start-Sleep -Milliseconds 300
  $own = @(Get-Programs); if ($own) { $found = (Get-NetTCPConnection -State Listen -OwningProcess $own[0] -ErrorAction SilentlyContinue | Select-Object -First 1).LocalPort }
}
$site = "http://localhost:$found"
Check 'dev takes the next free port' ($found -gt 8080 -and $found -lt 8180) $found
Wait-Page 'the website is on that port' '/' '<h1[^>]*>My notes</h1>'
Write-Text 'my-website\main.an' ([IO.File]::ReadAllText("$t\my-website\main.an").Replace('heading(name)', 'heading("Again")'))
Wait-Page 'it keeps the port after a change' '/' '<h1[^>]*>Again</h1>'
build\press.exe $dev.Id
Check 'dev says which port it uses' ($dev.WaitForExit(8000) -and $dev.Out.Result -match "Port 8080 is used by another program, so this website uses port $found") $dev.Out.Result
$left = @(Get-Leftover); Check 'nothing is left of the port' ($left.Count -eq 0) ($left -join ', ')
if ($busy) { $busy.Stop() }
$env:PORT = $old

# A program that is not a website, and a finished program without the helper.
$dev = Start-Dev 'fine.an' $t
Start-Sleep -Seconds 4; Write-Text 'fine.an' "print(22)`n"; Start-Sleep -Seconds 5
build\press.exe $dev.Id; Check 'dev with a normal program' ($dev.WaitForExit(8000) -and $dev.Out.Result -match '1[\s\S]*finished[\s\S]*22') $dev.Out.Result
# The kept runtime of dev is another one than the normal one, whichever was made first.
$kept = "$t\local\Asaan\runtime"
function Get-Kinds { $all = @(Get-ChildItem $kept -Directory | ForEach-Object { [IO.File]::ReadAllText("$($_.FullName)\runtime.h").StartsWith('#define AN_DEV 1') }); "$(@($all -eq $true).Count) $(@($all -eq $false).Count)" }
function Test-Kinds([string[]]$order) {
  Remove-Item $kept -Recurse -Force
  foreach ($how in $order) {
    $one = if ($how -eq 'dev') { Start-Dev 'main.an' "$t\site" } else { Start-Process $asaan 'run main.an' -WorkingDirectory "$t\site" -PassThru -WindowStyle Hidden }
    $null = $one.Handle
    Wait-Page "$how starts ($order)" '/' '<h1[^>]*>Two second yes</h1>'
    $has = (Get-Page '/') -match 'asaan'; $state = (Get-Page '/-asaan/state') -match '"build"'
    Check "the helper is only in dev: $how ($order)" ($has -eq ($how -eq 'dev') -and $state -eq ($how -eq 'dev')) "$has $state"
    if ($how -eq 'dev') { build\press.exe $one.Id; [void]$one.WaitForExit(8000) } else { & taskkill.exe /t /f /pid $one.Id 2>&1 | Out-Null; [void]$one.WaitForExit(8000) }
  }
  Check "two kept runtimes ($order)" ((Get-Kinds) -eq '1 1') (Get-Kinds)
}
$port = Get-Random -Minimum 21000 -Maximum 40000; $site = "http://localhost:$port"; $env:PORT = "$port"
Test-Kinds dev, run
Test-Kinds run, dev
Check 'no half-made runtime is left' (-not (Get-ChildItem $kept -Directory | Where-Object Name -match '-')) ''
$r = Invoke-Asaan 'build main.an' "$t\site"
$bytes = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes("$t\site\main.exe"))
Check 'a finished program has no helper' ($r.Code -eq 0 -and $bytes -notmatch '-asaan/|asaan-build|ASAAN_DEV') $r
Remove-Item env:PORT
"tools: $script:count checks, $script:bad failed"
exit [int]($script:bad -gt 0)
