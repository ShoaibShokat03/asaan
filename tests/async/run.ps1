# Many visitors at the same time, limits for each of them, and programs that ask other servers.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
Remove-Item build\async -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force build\async | Out-Null
$script:bad = 0; $script:count = 0
$port = Get-Random -Minimum 21000 -Maximum 29000; $site = "http://localhost:$port"
function Check([string]$name, [bool]$ok, [string]$text) {
  $script:count++
  if (-not $ok) { "FAIL async: $name"; $text; $script:bad++ }
}
function Visit([string]$name, [string[]]$arguments, [string]$want, [string]$never) {
  $text = (& curl.exe -s -i --max-time 15 @arguments | Out-String)
  Check $name ($text -match $want -and -not ($never -and $text -match $never)) $text
}
[IO.File]::WriteAllText("$PWD\build\async\site.an", [IO.File]::ReadAllText("$PWD\tests\async\site.an").Replace('PORT', "$port").Replace('MOVED', "$($port + 1)"))
cmd /c "build\asaan.exe build build\async\site.an -o build\async\site.exe 2>&1"
if ($LASTEXITCODE) { 'FAIL async: build'; exit 1 }
$env:PORT = "$port"; $env:ASAAN_CHECK_MEMORY = '1'
$server = Start-Process build\async\site.exe -PassThru -NoNewWindow -RedirectStandardOutput build\async\out.txt -RedirectStandardError build\async\err.txt
$null = $server.Handle
try {
  for ($i = 0; $i -lt 50 -and -not $server.HasExited -and -not (Select-String -Quiet 'ready' build\async\out.txt); $i++) { Start-Sleep -Milliseconds 100 }
  Visit 'two at the same time' @("$site/two") '<h1[^>]*>Lahore &amp; more, London, 21.5</h1>'
  # Each one waits 400 ms. Only the visit is measured, without the time that curl needs to start.
  $ms = 1000 * [double]::Parse((& curl.exe -s -o NUL -w '%{time_total}' --max-time 15 "http://127.0.0.1:$port/two"), [Globalization.CultureInfo]::InvariantCulture)
  Check 'not after each other' ($ms -ge 350 -and $ms -lt 780) "$ms ms"
  # 30 visitors who each wait half a second
  $watch = [Diagnostics.Stopwatch]::StartNew()
  $text = (& curl.exe -s --max-time 15 --parallel --parallel-max 30 --parallel-immediate "$site/city?name=n[1-30]&wait=500" | Out-String)
  Check '30 visitors, all answered' (([regex]::Matches($text, '"degrees":21.5')).Count -eq 30) $text
  Check '30 visitors, together' ($watch.ElapsedMilliseconds -lt 3000) "$($watch.ElapsedMilliseconds) ms"
  Visit 'a wrong pattern' @('-G', '--data-urlencode', 'pattern=(a', "$site/words?text=abc") '500[\s\S]*Something went wrong'
  for ($i = 0; $i -lt 3; $i++) { Visit 'the pattern of an older visit' @("$site/words?text=ab-cd9ef") 'ab\+cd\+ef ef\+cd\+ab true' }
  $text = (& curl.exe -s --max-time 15 --parallel --parallel-max 20 --parallel-immediate "$site/words?text=a[1-20]b&pattern=%5Ba-z%5D%7B1%7D" "$site/words?text=a[1-20]b" | Out-String)
  Check '40 visitors with patterns' (([regex]::Matches($text, 'a\+b b\+a true')).Count -eq 40) $text
  Visit 'a loop that never ends' @("$site/forever") '500[\s\S]*Something went wrong' 'pause'
  Visit 'a function that never ends' @("$site/endless") '500[\s\S]*Something went wrong'
  Visit 'too much memory' @("$site/memory") '500[\s\S]*Something went wrong'
  foreach ($url in "$site/city?name=a", "http://127.0.0.1:$port/", "http://[::1]:$port/", 'http://169.254.169.254/latest', 'http://192.168.0.1/', 'http://2130706433/', "http://0.0.0.0:$port/") {
    Visit "closed address $url" @('-G', '--data-urlencode', "url=$url", "$site/any") '400[\s\S]*(private network|was not found|not correct)'
  }
  Visit 'file address' @('-G', '--data-urlencode', 'url=file:///c:/windows/win.ini', "$site/any") '400[\s\S]*must start with http'
  # The code may name a server on this computer, but that server may not send us to another one.
  $mover = Start-Job -ArgumentList $port { param($port)
    $l = New-Object Net.Sockets.TcpListener([Net.IPAddress]::Loopback, ($port + 1)); $l.Start()
    try {
      $c = $l.AcceptTcpClient(); $s = $c.GetStream(); $null = $s.Read((New-Object byte[] 4096), 0, 4096)
      $b = [Text.Encoding]::ASCII.GetBytes("HTTP/1.1 302 Found`r`nLocation: http://127.0.0.1:$port/city?name=secret`r`nContent-Length: 0`r`nConnection: close`r`n`r`n")
      $s.Write($b, 0, $b.Length); $c.Close()
    } finally { $l.Stop() } }
  for ($i = 0; $i -lt 100 -and -not (Get-NetTCPConnection -State Listen -LocalPort ($port + 1) -ErrorAction SilentlyContinue); $i++) { Start-Sleep -Milliseconds 100 }
  Visit 'sent on to a private address' @("$site/moved") '400[\s\S]*private network' 'secret'
  Stop-Job $mover; Remove-Job $mover -Force
  $env:CLIENT = '1'
  $env:PORT = 'none' # so that this copy does not become a server
  $text = (cmd /c "build\async\site.exe 2>&1" | Out-String).Replace("`r", '')
  $want = "200 Multan 41 application/json; charset=utf-8`n404`n415`nThe other server took too long`nThis web address is not correct. It must start with http:// or https://`nCould not connect to the other server`none two`n"
  Check 'client' $text.StartsWith($want) $text
  Remove-Item env:CLIENT
  # A visitor who leaves early: the work for them stops.
  & curl.exe -s --max-time 1 "$site/slow" | Out-Null
  Visit 'still running' @("$site/city?name=x") '"name":"x"'
  & curl.exe -s --max-time 10 "$site/-stop" | Out-Null
  if (-not $server.WaitForExit(9000)) { Check 'stop' $false '' }
  else { Check 'memory' ($server.ExitCode -eq 0) ([IO.File]::ReadAllText("$PWD\build\async\err.txt")) }
  $finished = $true
} finally { if (-not $server.HasExited) { $server.Kill() } }
Check 'the test ran to its end' ([bool]$finished) ''
$log = [IO.File]::ReadAllText("$PWD\build\async\err.txt")
Check 'log' ($log -match 'ran too long without a pause' -and $log -match 'called itself too many times\s+in .*site.an, line \d+' -and $log -match 'used too much memory' -and $log -notmatch 'Memory:') $log
Remove-Item env:PORT, env:ASAAN_CHECK_MEMORY
"async: $script:count checks, $script:bad failed"
powershell -NoProfile -ExecutionPolicy Bypass -File tests\async\users.ps1
if ($LASTEXITCODE) { $script:bad++ }
exit [int]($script:bad -gt 0)
