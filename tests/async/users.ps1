# Many signed-in visitors at the same time: nobody may see the account or the rows of somebody else.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
Remove-Item build\users -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force build\users | Out-Null
$script:bad = 0; $script:count = 0
$port = Get-Random -Minimum 30000 -Maximum 39000; $site = "http://localhost:$port"
function Check([string]$name, [bool]$ok, [string]$text) {
  $script:count++
  if (-not $ok) { "FAIL users: $name"; if ($text) { $text.Substring(0, [Math]::Min(1500, $text.Length)) }; $script:bad++ }
}
cmd /c "build\asaan.exe build tests\async\users.an -o build\users\site.exe 2>&1"
if ($LASTEXITCODE) { 'FAIL users: build'; exit 1 }
$env:PORT = "$port"; $env:ASAAN_CHECK_MEMORY = '1'; $env:DATABASE_URL = 'sqlite:build/users/users.db'
$server = Start-Process build\users\site.exe -PassThru -NoNewWindow -RedirectStandardOutput build\users\out.txt -RedirectStandardError build\users\err.txt
$null = $server.Handle
try {
  for ($i = 0; $i -lt 100 -and -not $server.HasExited -and -not (Select-String -Quiet 'ready' build\users\out.txt); $i++) { Start-Sleep -Milliseconds 100 }
  $people = 30; $cookies = @{}
  foreach ($i in 1..$people) {
    $text = (& curl.exe -s -i --max-time 30 -H "Origin: $site" --data-urlencode "email=p$i@x.pk" --data-urlencode "password=correct horse $i" "$site/signup" | Out-String)
    if ($text -match '__Host-asaan-session=([\w-]{43})') { $cookies[$i] = $Matches[1] }
  }
  Check 'all signed up, each with an own session' (@($cookies.Values | Sort-Object -Unique).Count -eq $people) $text
  # Every visitor sends 12 requests, all mixed, with different waits, so that the visits overlap in every way.
  $lines = New-Object Collections.Generic.List[string]
  foreach ($round in 1..4) { foreach ($i in (1..$people | Sort-Object { Get-Random })) {
    foreach ($kind in 'me', 'page', 'note') {
      if ($lines.Count) { $lines.Add('next') }
      $wait = Get-Random -Maximum 60
      $lines.Add("url = `"$site/$kind`?who=p$i@x.pk&wait=$wait`"")
      $lines.Add("cookie = `"__Host-asaan-session=$($cookies[$i])`"")
      $lines.Add("header = `"Origin: $site`"")
      if ($kind -eq 'note') { $lines[$lines.Count - 3] = "url = `"$site/note`""; $lines.Add("data = `"who=p$i@x.pk&wait=$wait`"") }
      $lines.Add('silent'); $lines.Add('max-time = 30'); $lines.Add('write-out = "\n%{http_code}\n"')
    }
  } }
  [IO.File]::WriteAllLines("$PWD\build\users\all.txt", $lines)
  $text = (& curl.exe --parallel --parallel-max 100 --parallel-immediate -K build\users\all.txt | Out-String)
  Check 'all 360 answered' (([regex]::Matches($text, '(?m)^200\r?$')).Count -eq 360) $text
  $me = [regex]::Matches($text, '"(p\d+@x\.pk)\|([^|"]*)\|([^|"]*)\|([^|"]*)\|([^|"]*)"')
  $pages = [regex]::Matches($text, '>(p\d+@x\.pk)\|([^<]*)<') # in the title, the heading and the text
  $notes = [regex]::Matches($text, '"(p\d+@x\.pk)\|([^|"]*)\|(\d+)"')
  Check 'all kinds of answers' ($me.Count -eq 120 -and $pages.Count -eq 360 -and $notes.Count -eq 120) "$($me.Count) $($pages.Count) $($notes.Count)"
  $wrong = @($me | Where-Object { $a = $_.Groups; @(2..5 | Where-Object { $a[$_].Value -cne $a[1].Value }).Count }) +
    @($pages | Where-Object { $_.Groups[1].Value -cne $_.Groups[2].Value }) +
    @($notes | Where-Object { $_.Groups[1].Value -cne $_.Groups[2].Value -or $_.Groups[3].Value -ne '0' })
  Check 'nobody sees somebody else' ($wrong.Count -eq 0) ($wrong | ForEach-Object Value | Out-String)

  # Passwords are checked on other threads: a page answers quickly meanwhile, and each gets the right account.
  $lines.Clear()
  foreach ($i in 1..12) {
    if ($lines.Count) { $lines.Add('next') }
    $lines.Add("url = `"$site/login`""); $lines.Add("data = `"email=p$i@x.pk&password=correct+horse+$i`""); $lines.Add("header = `"Origin: $site`"")
    $lines.Add('silent'); $lines.Add('max-time = 30'); $lines.Add('write-out = "\n%{http_code} %{time_total}\n"')
  }
  [IO.File]::WriteAllLines("$PWD\build\users\login.txt", $lines)
  $signing = Start-Process curl.exe '--parallel --parallel-max 50 --parallel-immediate -K build\users\login.txt' -PassThru -NoNewWindow -RedirectStandardOutput build\users\login.out
  $null = $signing.Handle
  $slowest = 0.0; $during = 0
  while (-not $signing.HasExited) {
    $t = [double]::Parse((& curl.exe -s -o NUL -w '%{time_total}' "$site/quick"), [Globalization.CultureInfo]::InvariantCulture)
    if (-not $signing.HasExited) { $during++; $slowest = [Math]::Max($slowest, $t) }
  }
  $signing.WaitForExit()
  $text = (Get-Content build\users\login.out -Raw) -replace "`r", '' # also while Windows still has it open
  $in = [regex]::Matches($text, '"(p\d+@x\.pk)\|([^|"]*)\|([^|"]*)"')
  $longest = ([regex]::Matches($text, '(?m)^\d{3} ([\d.]+)') | ForEach-Object { [double]::Parse($_.Groups[1].Value, [Globalization.CultureInfo]::InvariantCulture) } | Measure-Object -Maximum).Maximum
  Check 'some signed in, all as themselves' ($in.Count -gt 0 -and -not @($in | Where-Object { $_.Groups[1].Value -cne $_.Groups[2].Value -or $_.Groups[1].Value -cne $_.Groups[3].Value }).Count) $text
  Check 'quick while others sign in' ($during -gt 0 -and $slowest -lt $longest / 2) "$during pages, slowest $slowest s, sign in $longest s"
  "users: $($in.Count) of 12 signed in together in $longest s; $during other pages meanwhile, slowest $slowest s"
  & curl.exe -s --max-time 10 "$site/-stop" | Out-Null
  if (-not $server.WaitForExit(9000)) { Check 'stop' $false '' }
  else { $log = [IO.File]::ReadAllText("$PWD\build\users\err.txt"); Check 'memory and log' ($server.ExitCode -eq 0 -and $log -notmatch 'Memory:|mistake') $log }
  $finished = $true
} finally { if (-not $server.HasExited) { $server.Kill() } }
Check 'the test ran to its end' ([bool]$finished) ''
Remove-Item env:PORT, env:ASAAN_CHECK_MEMORY, env:DATABASE_URL
"users: $script:count checks, $script:bad failed"
exit [int]($script:bad -gt 0)
