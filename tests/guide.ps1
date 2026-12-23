# Runs every example in the guide, in every page, and compares it with what the page says.
# Each page has its own folder, and its blocks run in their order, so a page can build on its files.
#
#   ```js              a program. The blocks after it say what it must do
#   ```js file a.an    the same, but saved with this name for the next programs of the page
#   ```js website      a website. Its tests run, and the `visit` blocks after it
#   ```js check        a program that is only checked, because it needs the internet or a person
#   ```text file a     any other file
#   ```input           what a person types in the next run, one answer on each line
#   ```output          what `asaan run` shows
#   ```error           what `asaan run` shows when the program is refused, or stops
#   ```tests           what `asaan test` shows
#   ```check           what `asaan check` shows
#   ```visit           what the website answers: `GET /path`, or `POST /path name=Ali`, then the
#                      status with the type (or the new address), then the text. With text/html it
#                      asks as a browser does, and each line must be somewhere in the page. The `class="an-..."` of
#                      Asaan itself is left out first. Cookies are kept, as a browser does, until the next program
#
# Blocks with other names are not run. Use -Only lists to run the pages with `lists` in their name.
# With -Fill, a result block that only has `?` gets the real result. Read it before you keep it.
param([string]$Asaan, [string]$Guide, [string]$Only, [switch]$Fill)
$ErrorActionPreference = 'Continue'
$root = Split-Path $PSScriptRoot
if (-not $Asaan) { $Asaan = "$root\build\asaan.exe" }
[Console]::OutputEncoding = New-Object Text.UTF8Encoding $false
$env:PORT = "$(Get-Random -Minimum 21000 -Maximum 29000)"; $site = "http://localhost:$env:PORT"
$script:bad = 0; $script:count = @{ run = 0; error = 0; website = 0; visit = 0; tests = 0; check = 0 }
function Bad([string]$text) { "FAIL $script:page, line $script:line`: $text"; $script:bad++ }
function Clean([string]$text) { (($text.Replace("`r", '') -split "`n" | ForEach-Object TrimEnd) -join "`n").Trim("`n") }
function Same([string]$is, [string]$want) {
  if ($Fill -and $want.Trim() -eq '?') { $script:fills += , @($script:block, (Clean $is)); return }
  if ((Clean $is) -cne (Clean $want)) { Bad "wanted:`n$(Clean $want)`n--- but it is:`n$(Clean $is)" }
}
$script:typed = 'nul'
function Invoke-Asaan([string]$command, [string]$file) { $script:out = (cmd /c "`"$Asaan`" $command $file 2>&1 <$script:typed") -join "`n"; $script:exit = $LASTEXITCODE }

function Stop-Site { if ($script:server) { & taskkill.exe /t /f /pid $script:server.Id 2>&1 | Out-Null; $script:server.WaitForExit(5000) | Out-Null; $script:server = $null } }
function Start-Site([string]$file) {
  $script:server = Start-Process $Asaan "run $file" -WorkingDirectory $PWD -PassThru -NoNewWindow -RedirectStandardOutput site-out.txt -RedirectStandardError site-err.txt
  $null = $script:server.Handle
  for ($i = 0; $i -lt 600; $i++) {
    if (Select-String -Quiet 'ready' site-out.txt) { return }
    if ($script:server.HasExited) { break }
    Start-Sleep -Milliseconds 100
  }
  Bad "the website did not start: $(Get-Content site-err.txt -Raw)"; Stop-Site
}
function Visit([string]$text) {
  $lines = (Clean $text) -split "`n"; $method, $path, $data = $lines[0] -split ' ', 3; $script:count.visit++
  $arguments = @('-s', '-i', '--max-time', '20', '-X', $method, '-b', 'visit.jar', '-c', 'visit.jar')
  if ($method -ne 'GET') { $arguments += '-H', "Origin: $site" }
  if ($lines[1] -match 'text/html') { $arguments += '-H', 'Accept: text/html' } # as a browser asks
  if ($data) {
    [IO.File]::WriteAllText("$PWD\visit.txt", $data)
    $arguments += '--data-binary', '@visit.txt', '-H', "Content-Type: $(if ($data[0] -eq '{') { 'application/json' } else { 'application/x-www-form-urlencoded' })"
  }
  $answer = ((& curl.exe @arguments "$site$path") -join "`n") -replace "`r", ''
  $head, $body = $answer -split "`n`n", 2
  $body = $body -replace ' class="an-[^"]*"', ''
  $is = [regex]::Match($head, '^HTTP/1.1 (\d+)').Groups[1].Value
  $about = [regex]::Match($head, "(?m)^$(if ($is[0] -eq '3') { 'Location' } else { 'Content-Type' }): (.*)$").Groups[1].Value
  $status, $want = $lines[1] -split ' ', 2
  if ($is -ne $status -or ($want -and -not $about.StartsWith($want))) { Bad "$($lines[0]) answers $is $about`n$body"; return }
  $rest = @($lines | Select-Object -Skip 2)
  if ($about.StartsWith('text/html')) { foreach ($l in $rest) { if (-not $body.Contains($l.Trim())) { Bad "$($lines[0]) does not show: $l`n$body" } } }
  elseif ($rest.Count) { Same $body ($rest -join "`n") }
}

$pages = if ($Guide) { @(Get-Item $Guide) } else { @(Get-Item "$root\GUIDE.md", "$root\AI-GUIDE.md", "$root\README.md") + @(Get-ChildItem "$root\docs\guide", "$root\docs\tutorials" -Filter *.md -ErrorAction SilentlyContinue) }
$work = "$root\build\guide"; if (-not $Only -and (Test-Path $work)) { Remove-Item $work -Recurse -Force }
function Get-Anchors([string]$text) { [regex]::Matches(($text -creplace '(?ms)^```.*?^```', ''), '(?m)^#+ (.*)$') | ForEach-Object { (($_.Groups[1].Value.ToLower() -replace '[^\w\- ]', '') -replace ' ', '-') } }

foreach ($p in $pages) {
  $script:page = $p.FullName.Substring($root.Length + 1); $script:line = 1
  if ($Only -and $script:page -notmatch $Only) { continue }
  $text = [IO.File]::ReadAllText($p.FullName).Replace("`r", '')
  if ($text -match "[$([char]0x2013)$([char]0x2014)]") { Bad 'this page has a long dash' }
  foreach ($m in [regex]::Matches(($text -creplace '(?ms)^```.*?^```', ''), '\]\(([^)#:\s]*)(?:#([^)]*))?\)')) {
    $to = if ($m.Groups[1].Value) { Join-Path $p.DirectoryName $m.Groups[1].Value } else { $p.FullName }
    if (-not (Test-Path $to)) { Bad "this link leads to nothing: $($m.Value)" }
    elseif ($m.Groups[2].Value -and (Get-Anchors ([IO.File]::ReadAllText($to).Replace("`r", ''))) -notcontains $m.Groups[2].Value) { Bad "there is no such heading: $($m.Value)" }
  }
  $folder = "$work\$($script:page -replace '\.md$', '' -replace '[\\/]', '-')"; if (Test-Path $folder) { Remove-Item $folder -Recurse -Force }
  New-Item -ItemType Directory -Force $folder | Out-Null; Push-Location $folder
  $file = $null; $checked = $true; $server = $null; $first = 0; $script:fills = @()
  $blocks = [regex]::Matches($text, '(?ms)^```([^\n]*)\n(.*?)^```[ \t]*$')
  foreach ($b in $blocks) {
    $kind = $b.Groups[1].Value.Trim(); $code = $b.Groups[2].Value
    if ($kind -match '^(js|text|json)\b(.*)$' -and ($Matches[1] -eq 'js' -or $Matches[2] -match ' file ')) {
      Stop-Site
      if (-not $checked) { $at = $script:line; $script:line = $first; Bad 'nothing says what this program must do'; $script:line = $at }
      $script:line = $first = ($text.Substring(0, $b.Index) -split "`n").Count
      $name = if ($kind -match ' file (\S+)$') { $Matches[1] } else { 'hello.an' }
      if ($name -match '^(.+)/') { New-Item -ItemType Directory -Force $Matches[1] | Out-Null }
      [IO.File]::WriteAllText("$folder\$name", $code)
      $checked = $kind -notmatch '^js$'
      if ($kind -match '^js\b') { $file = $name }
      if ($kind -match '^js check') { Invoke-Asaan check $file; if ($script:exit -or $script:out -match 'Warning') { Bad $script:out }; $script:count.check++ }
      if ($kind -match '^js website') {
        $script:count.website++; Remove-Item app.db*, visit.jar -ErrorAction SilentlyContinue
        Invoke-Asaan check $file; if ($script:exit -or $script:out -match 'Warning') { Bad $script:out }
        if ($code -match '(?m)^test "') { Invoke-Asaan test $file; if ($script:exit) { Bad $script:out } }
      }
      continue
    }
    $script:block = $b
    if ($kind -eq 'input') { [IO.File]::WriteAllText("$folder\typed.txt", $code); $script:typed = 'typed.txt'; continue }
    if ($kind -notin 'output', 'error', 'tests', 'check', 'visit') { continue }
    $script:line = ($text.Substring(0, $b.Index) -split "`n").Count; $checked = $true
    if ($kind -eq 'visit') {
      if (-not $server) { Start-Site $file }
      if ($server) { foreach ($v in [regex]::Split($code.Trim(), '\n\n(?=[A-Z]+ /)')) { Visit $v } }
      continue
    }
    Stop-Site
    Invoke-Asaan $(switch ($kind) { 'tests' { 'test' } 'check' { 'check' } default { 'run' } }) $file
    $script:typed = 'nul'
    if ($kind -eq 'output') { $script:count.run++; if ($script:exit) { Bad $script:out } else { Same $script:out $code } }
    elseif ($kind -eq 'error') { $script:count.error++; if (-not $script:exit) { Bad 'this was not refused' }; Same $script:out $code }
    else { $script:count[$kind]++; Same $script:out $code }
  }
  Stop-Site
  if (-not $checked) { $script:line = $first; Bad 'nothing says what this program must do' }
  Pop-Location
  for ($i = $script:fills.Count - 1; $i -ge 0; $i--) {
    $place = $script:fills[$i][0].Groups[2]
    $text = $text.Substring(0, $place.Index) + $script:fills[$i][1] + "`n" + $text.Substring($place.Index + $place.Length)
  }
  if ($script:fills.Count) { [IO.File]::WriteAllText($p.FullName, $text) }
}
# What the tables of common mistakes say is wrong must really be refused, and a finished program must work.
if (-not $Only -and -not $Guide) {
  $script:page = 'common mistakes'; $script:line = 0; Push-Location $work
  $wrong = 'echo "hi"', '$name = "Ali"', 'count = 5', 'const max = 5', "print('hi')", 'let a = 1; let b = 2', "let name = `"Ali`"`nprint(`"Hi `" + name)",
    "let a = 1`nprint(a === 1)", "var i = 1`ni++", 'let a = 1,000', 'let a = 1_000', 'let t = "abc".length()', 'print("{")', "let a = true`nlet b = a ? 1 : 2",
    "let a = true`nif a and true { print(1) }", "if false { print(1) } elseif true { print(2) }", 'for (let i = 0; i < 3; i++) { print(i) }', 'for x in "abc" { print(x) }',
    'for i in 5 { print(i) }', 'for a in { "x": 1 } { print(a) }', 'function f() { }', 'def f() { }', 'fn f(a) { }', 'fn f(int a) { }', 'fn f() -> int { return 1 }',
    'print([1].map(n => n * 2))', 'fn f(): void { }', 'fn f(): str { return "a" }', 'fn f(): boolean { return true }', 'fn f() fails: int { return 1 }',
    'fn f(): int { return 1, 2 }', "var l = [1]`nl.push(2)", "var l = [1]`nl[] = 2", 'print([1, "two"])', 'print([1] + [2])', "let m = { `"a`": 1 }`nprint(m.a)",
    "let m = { `"a`": 1 }`nprint(m[`"a`"] + 1)", 'let m = ["a" => 1]', 'let m = { "name": "Ali", "age": 30 }', 'var name = null', 'let a = undefined',
    "let a: string? = null`nif a { }", "let a: string? = null`nprint(a)", "class A {`n  n: int`n}`nlet a = new A(1)", "class A {`n  let n: int`n}",
    "class A { a: int, b: int }", "class A {`n  static fn b() { }`n}", "enum E { a, b }", 'try { print(1) } catch (e) { }', 'throw "x"',
    "fn f() fails { fail `"x`" }`nf() catch { }", "fn f(): int fails { fail `"x`" }`nprint(try f() catch 0)", 'import total from "./shop.an"',
    'import { total } from "shop"', 'import { total as sum } from "./shop.an"', 'page "about" () allow public { }', 'page "/" (): string allow public { return "a" }',
    'page "/" () allow public { text(5) }', 'page "/" () allow public { raw("<b>Hi</b>") }', 'api GET "/a" () { }', 'api get "/a" () allow public { }',
    'api GET "/a" () allow public fails { }', 'api GET "/a" (): html allow public { return html"a" }', 'await email.send("a")', 'page "/" () allow user { heading("x") }'
  $many = 0
  foreach ($w in $wrong) {
    $many++; [IO.File]::WriteAllText("$work\wrong.an", "$w`n"); Invoke-Asaan check wrong.an
    if ($script:exit -ne 1) { Bad "this mistake was not refused: $w`n$script:out" } elseif ($env:SHOW_MISTAKES) { "--- $w"; $script:out }
  }
  [IO.File]::WriteAllText("$work\finished.an", "print(`"Finished`")`n"); Invoke-Asaan build finished.an
  if ($script:exit -or $script:out -notmatch 'Made finished.exe' -or (& "$work\finished.exe") -ne 'Finished') { Bad "the finished program does not work: $script:out" }
  "$many common mistakes, and a finished program"
  Pop-Location
}
$c = $script:count
"$($c.run) programs, $($c.error) mistakes, $($c.website) websites with $($c.visit) visits, $($c.tests) test runs and $($c.check) checks: $script:bad failed"
if ($script:bad) { exit 1 }
'Everything in the guide works as it is written'
