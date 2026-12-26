# 50 signed-in people use tests\store\together.an at the same time. Nobody may reach the rows of another one.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
$folder = "$PWD\build\together"
Remove-Item $folder -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $folder | Out-Null
$script:bad = 0; $script:count = 0
$port = Get-Random -Minimum 21000 -Maximum 40000; $site = "http://localhost:$port"; $people = 50; $rounds = 4
function Check([string]$name, [bool]$ok, [string]$text) {
  $script:count++
  if (-not $ok) { "FAIL together: $name`n  $($text.Substring(0, [Math]::Min(1500, $text.Length)))"; $script:bad++ }
}
function Get([string]$path) { (& curl.exe -s --max-time 30 "$site$path" | Out-String).Trim() }
# Sends all requests at the same time. Each is: path, fields, cookie. Gives a running curl.
function Send([string]$name, $requests) {
  $lines = New-Object Collections.Generic.List[string]
  foreach ($r in $requests) {
    if ($lines.Count) { $lines.Add('next') }
    $lines.Add("url = `"$site$($r[0])`"")
    if ($r[1]) { $lines.Add("data = `"$($r[1])`"") }
    if ($r[2]) { $lines.Add("cookie = `"__Host-asaan-session=$($r[2])`"") }
    $lines.Add("header = `"Origin: $site`""); $lines.Add('silent'); $lines.Add('max-time = 60'); $lines.Add('write-out = "\n%{http_code}\n"')
  }
  [IO.File]::WriteAllLines("$folder\$name.txt", $lines)
  $p = Start-Process curl.exe "--parallel --parallel-max 100 --parallel-immediate -K build\together\$name.txt" -PassThru -NoNewWindow -RedirectStandardOutput "build\together\$name.out"
  $null = $p.Handle
  $p
}
function Answers($curl, [string]$name) { $curl.WaitForExit(); (Get-Content "build\together\$name.out" -Raw) -replace "`r", '' }

cmd /c 'build\asaan.exe build tests\store\together.an -o build\together\site.exe 2>&1'
if ($LASTEXITCODE) { 'FAIL together: build'; exit 1 }
$env:PORT = "$port"; $env:ASAAN_CHECK_MEMORY = '1'; $env:DATABASE_URL = if ($env:ASAAN_TEST_SERVER) { "$env:ASAAN_TEST_SERVER/together_app" } else { 'sqlite:build/together/app.db' }
$server = Start-Process build\together\site.exe -PassThru -NoNewWindow -RedirectStandardOutput build\together\out.txt -RedirectStandardError build\together\err.txt
$null = $server.Handle
try {
  for ($i = 0; $i -lt 100 -and -not $server.HasExited -and -not (Select-String -Quiet 'ready' build\together\out.txt); $i++) { Start-Sleep -Milliseconds 100 }
  $cookies = @{}
  foreach ($i in 1..$people) {
    $text = (& curl.exe -s -i --max-time 30 -H "Origin: $site" -d "email=p$i@x.pk&password=correct+horse+$i" "$site/signup" | Out-String)
    if ($text -match '__Host-asaan-session=([\w-]{43})') { $cookies[$i] = $Matches[1] }
  }
  Check 'all signed up in a transaction' (@($cookies.Values | Sort-Object -Unique).Count -eq $people) $text
  $text = (& curl.exe -s -i --max-time 30 -H "Origin: $site" -d 'email=no@x.pk&password=correct+horse+1&stop=true' "$site/signup" | Out-String)
  Check 'a stopped sign-up saves no account' ($text -match 'stopped' -and (Get '/people') -eq "$people") "$text $(Get '/people')"

  Check 'a layout, sitemap and page 404 with the database' ((Get '/quick') -match "<p>$people people</p>" -and (Get '/sitemap.xml') -match '/people/2<' -and
    (& curl.exe -s -H 'Accept: text/html' "$site/nothing" | Out-String) -match "$people people[\s\S]*Not one of 0 notes") "$(Get '/quick') $(Get '/sitemap.xml') $(& curl.exe -s -H 'Accept: text/html' "$site/nothing")"

  # Everybody works at the same time, and some try to reach the rows of others.
  $work = foreach ($round in 1..$rounds) { foreach ($i in (1..$people | Sort-Object { Get-Random })) { , @('/work', "wait=$(Get-Random -Maximum 30)", $cookies[$i]) } }
  $watch = [Diagnostics.Stopwatch]::StartNew()
  $curl = Send 'work' $work
  $text = Answers $curl 'work'
  $time = $watch.Elapsed.TotalSeconds
  $answers = [regex]::Matches($text, '\["(p\d+@x\.pk)","([^"]*)"([^\]]*)\]')
  Check 'everybody got an answer' ($answers.Count -eq $people * $rounds -and [regex]::Matches($text, '(?m)200$').Count -eq $people * $rounds) "$($answers.Count) answers. $($text -replace '\[[^\]]*\]|\b200\b|\s')"
  $wrong = @($answers | Where-Object {
    $me = $_.Groups[1].Value
    $_.Groups[2].Value -cne $me -or @([regex]::Matches($_.Groups[3].Value, '"([^" ]*) [a-d]"') | Where-Object { $_.Groups[1].Value -cne $me }).Count -or $_.Groups[3].Value -notmatch " c`"" -or $_.Groups[3].Value -notmatch " d`""
  })
  Check 'nobody sees somebody else' ($wrong.Count -eq 0) ($wrong | Select-Object -First 5 | ForEach-Object Value | Out-String)
  $left = foreach ($letter in 'a', 'b', 'c', 'd') { 0 + (1..$people | ForEach-Object { [int](Get "/count?text=p$_@x.pk%20$letter") } | Measure-Object -Sum).Sum }
  Check 'every row was saved once' ("$left" -eq "0 0 $($people * $rounds) $($people * $rounds)") "$left"
  $i = $people + 1
  $cookie = if ((& curl.exe -s -i -H "Origin: $site" -d "email=p$i@x.pk&password=correct+horse+$i" "$site/signup" | Out-String) -match '__Host-asaan-session=([\w-]{43})') { $Matches[1] }
  $text = (& curl.exe -s --max-time 60 -H "Origin: $site" -b "__Host-asaan-session=$cookie" -d "most=$($people * $rounds * 3)" "$site/steal" | Out-String).Trim()
  Check 'nobody can reach the rows of others' ($text -eq '0' -and (Get '/count?text=stolen') -eq '0') $text

  # The connection of a visitor breaks in a transaction: it is undone at once, and does not hold up the next one.
  $body = 'name=gone&ms=20000'
  $gone = New-Object Net.Sockets.TcpClient('localhost', $port)
  $bytes = [Text.Encoding]::ASCII.GetBytes("POST /hold HTTP/1.1`r`nHost: localhost:$port`r`nOrigin: $site`r`nCookie: __Host-asaan-session=$($cookies[1])`r`nContent-Type: application/x-www-form-urlencoded`r`nContent-Length: $($body.Length)`r`n`r`n$body")
  $gone.GetStream().Write($bytes, 0, $bytes.Length)
  Start-Sleep -Milliseconds 700
  $watch.Restart()
  $text = (& curl.exe -s -o NUL -w '%{http_code}' --max-time 1 -H "Origin: $site" -b "__Host-asaan-session=$($cookies[1])" -d 'name=waits&ms=0' "$site/hold" | Out-String).Trim()
  # SQLite lets only one visitor save at a time. A server lets both.
  Check 'the transaction is open' ($text -match $(if ($env:ASAAN_TEST_SERVER) { '^20\d$' } else { '^000$' })) $text
  $gone.Client.LingerState = New-Object Net.Sockets.LingerOption($true, 0) # so that closing breaks it
  $gone.Client.Close()
  $watch.Restart()
  $text = (& curl.exe -s -w '%{http_code}' --max-time 30 -H "Origin: $site" -b "__Host-asaan-session=$($cookies[1])" -d 'name=stays&ms=0' "$site/hold" | Out-String).Trim()
  $after = $watch.Elapsed.TotalSeconds
  Check 'the next one can write' ($text -match '20\d$' -and $after -lt 3) "$text after $after s"
  Check 'the transaction of the visitor who left is undone' ((Get '/count?text=gone') -eq '0' -and (Get '/count?text=stays') -eq '1') "$(Get '/count?text=gone')"
  & curl.exe -s --max-time 30 -H "Origin: $site" -b "__Host-asaan-session=$($cookies[1])" -X POST "$site/break" | Out-Null
  Check 'a mistake in a transaction' ((Get '/count?text=broken') -eq '0') ''

  # While somebody keeps a transaction open, others sign in, and pages stay quick.
  $holding = Send 'hold' @(, @('/hold', 'name=held&ms=2500', $cookies[1]))
  Start-Sleep -Milliseconds 500
  $signing = Send 'login' (1..3 | ForEach-Object { , @('/login', "email=p$_@x.pk&password=correct+horse+$_", '') })
  $slowest = 0.0; $pages = 0
  while (-not $signing.HasExited) {
    foreach ($path in '/quick', '/count?text=held', '/me') {
      $answer = (& curl.exe -s -b "__Host-asaan-session=$($cookies[9])" -w ' %{time_total}' "$site$path" | Out-String).Trim() -split ' '
      $slowest = [Math]::Max($slowest, [double]::Parse($answer[-1], [Globalization.CultureInfo]::InvariantCulture)); $pages++
    }
  }
  $text = Answers $signing 'login'
  Check 'three people signed in' ([regex]::Matches($text, '(?m)^20\d$').Count -eq 3) $text
  Check 'pages stay quick during a transaction' ($pages -gt $(if ($env:ASAAN_TEST_SERVER) { 0 } else { 5 }) -and $slowest -lt 1) "$pages pages, slowest $slowest s"
  $null = Answers $holding 'hold'
  Check 'the long transaction was saved' ((Get '/count?text=held') -eq '1') ''
  "together: $($people * $rounds) visits of $people people in $time s; next writer after $after s; $pages pages during a transaction, slowest $slowest s"

  & curl.exe -s --max-time 10 "$site/-stop" | Out-Null
  $stopped = $server.WaitForExit(10000)
  $log = [IO.File]::ReadAllText("$folder\err.txt")
  Check 'the end' ($stopped -and $server.ExitCode -eq 0 -and $log -notmatch 'Memory:' -and [regex]::Matches($log, '(?m)^Error').Count -eq 1) $log
  $finished = $true
} finally { if (-not $server.HasExited) { $server.Kill() } }
Check 'the test ran to its end' ([bool]$finished) ''
Remove-Item env:PORT, env:ASAAN_CHECK_MEMORY, env:DATABASE_URL
"together: $script:count checks, $script:bad failed"
exit [int]($script:bad -gt 0)
