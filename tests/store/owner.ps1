# Two people use tests\store\owner.an. Nobody may reach the rows of the other one.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
Remove-Item build\owner -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force build\owner | Out-Null
$script:bad = 0; $script:count = 0
$port = Get-Random -Minimum 21000 -Maximum 40000; $site = "http://localhost:$port"
function Ask([string]$who, [string]$path, [string[]]$fields, [string]$want) {
  $more = @(); if ($fields) { $more = @('-H', "Origin: $site") + @($fields | ForEach-Object { '--data-urlencode'; $_ }) }
  $text = (& curl.exe -s --max-time 30 -b "build\owner\$who.txt" -c "build\owner\$who.txt" @more "$site$path" | Out-String).Trim()
  $script:count++
  if ($text -cne $want) { "FAIL owner: $who $path`n  wanted: $want`n  got: $text"; $script:bad++ }
}
$env:PORT = "$port"; $env:ASAAN_CHECK_MEMORY = '1'; $env:DATABASE_URL = if ($env:ASAAN_TEST_SERVER) { "$env:ASAAN_TEST_SERVER/owner_app" } else { 'sqlite:build/owner/app.db' }
$server = Start-Process build\asaan.exe 'run tests\store\owner.an' -PassThru -NoNewWindow -RedirectStandardOutput build\owner\out.txt -RedirectStandardError build\owner\err.txt
$null = $server.Handle
for ($i = 0; $i -lt 300 -and -not $server.HasExited -and -not (Select-String -Quiet 'ready' build\owner\out.txt); $i++) { Start-Sleep -Milliseconds 100 }
if (-not $server.HasExited) {
  foreach ($who in 'ali', 'sara') { Ask $who '/signup' "email=$who@x.pk", 'password=correct horse 9' '' }
  Ask ali '/add' 'text=a1' '1'
  Ask ali '/add' 'text=a2' '2'
  Ask sara '/add' 'text=s1' '3'
  Ask ali '/one?id=1' $null '"a1"'
  Ask sara '/one?id=1' $null '"nothing"'
  foreach ($list in '/list', '/list-sql', '/list-where') {
    Ask ali "$($list)?sort=-text" $null '["a2","a1"]'
    Ask sara "$($list)?sort=-id" $null '["s1"]'
    Ask sara "$($list)?page=2&size=1" $null '[]'
    Ask sara "$($list)?page=1&size=1000&sort=userId%20or%201=1" $null '["s1"]'
  }
  Ask ali '/count' $null '[2,2,2,2]'
  Ask sara '/count' $null '[1,1,1,1]'
  Ask ali '/count-where' $null '[2,2,1,1,0]'
  Ask sara '/count-where' $null '[1,1,1,3,0]'
  foreach ($path in '/change', '/change-sql', '/change-where') { Ask sara $path 'id=1', 'text=stolen' '0' }
  foreach ($path in '/remove', '/remove-sql', '/remove-where') { Ask sara $path 'id=1' '0' }
  Ask ali '/list' $null '["a1","a2"]'
  Ask ali '/change' 'id=1', 'text=new' '1'
  Ask ali '/change-where' 'id=2', 'text=newer' '1'
  Ask ali '/list' $null '["new","newer"]'
  Ask none '/everyone' $null '[3,3,3,1,3]'
  Ask ali '/remove' 'id=1' '1'
  Ask ali '/remove-where' 'id=2' '1'
  Ask sara '/list' $null '["s1"]'
  & curl.exe -s --max-time 10 "$site/-stop" | Out-Null
}
$script:count++
$stopped = $server.WaitForExit(10000)
if (-not $stopped) { & taskkill.exe /t /f /pid $server.Id | Out-Null }
$log = [IO.File]::ReadAllText("$PWD\build\owner\err.txt")
if (-not $stopped -or $server.ExitCode -or $log) { "FAIL owner: the end: $log"; $script:bad++ }
"owner: $script:count checks, $script:bad failed"
if ($script:bad) { exit 1 }
