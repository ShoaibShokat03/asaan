# Builds a website written in Asaan, visits it, and checks that no memory is left.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
Remove-Item build\site -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force build\site | Out-Null
$script:bad = 0; $script:count = 0
$port = Get-Random -Minimum 20000 -Maximum 40000; $site = "http://localhost:$port"
function Check([string]$name, [bool]$ok, [string]$text) {
  $script:count++
  if (-not $ok) { "FAIL site: $name"; $text; $script:bad++ }
}
function Visit([string]$name, [string[]]$arguments, [string]$want, [string]$never) {
  $text = (& curl.exe -s -i --max-time 10 @arguments | Out-String)
  Check $name ($text -match $want -and -not ($never -and $text -match $never)) $text
}
$env:PORT = "$port"; $env:DATABASE_URL = 'sqlite:build/site/test.db'; $env:ASAAN_CHECK_MEMORY = '1'
$text = (cmd /c "build\asaan.exe test tests\site\site.an 2>&1" | Out-String)
Check 'asaan test' ($LASTEXITCODE -eq 0 -and $text -match '1 passed, 0 failed' -and -not (Test-Path build\site\test.db)) $text
$server = Start-Process build\asaan.exe 'run tests\site\site.an' -PassThru -NoNewWindow -RedirectStandardOutput build\site\out.txt -RedirectStandardError build\site\err.txt
$null = $server.Handle
for ($i = 0; $i -lt 150 -and -not $server.HasExited -and -not (Select-String -Quiet 'ready' build\site\out.txt); $i++) { Start-Sleep -Milliseconds 100 }
$out = Get-Content build\site\out.txt -Raw
Check 'start' ($out -match '^up 3 4 8\r?\nnone\r?\n[\s\S]*ready') ($out + (Get-Content build\site\err.txt -Raw))
if (-not $server.HasExited) {
  Visit 'add' @('-d', 'text=<b>Milk&price=2.50', "$site/add") '303[\s\S]*Location: /later/2'
  Visit 'add without price' @('--data-urlencode', "text='; drop table notes --", "$site/add") '303[\s\S]*Location: /later/4'
  Visit 'missing input' @('-d', 'price=1', "$site/add") '400[\s\S]*`text` is missing'
  Visit 'read' @("$site/api/notes/1") '200 OK[\s\S]*\{"id":1,"userId":null,"text":"<b>Milk5","price":"2.5","done":false\}|\{"id":1,"userId":null,"text":"\\u003cb\\u003eMilk5","price":"2.5","done":false\}'
  Visit 'optional default' @("$site/api/notes/3") '"price":null'
  Visit 'field default' @("$site/api/notes/2") '"text":"x","price":"1.5"'
  Visit 'public problem' @("$site/api/notes/99") '400[\s\S]*No note 99'
  Visit 'wrong id' @("$site/api/notes/abc") '404'
  Visit 'null' @("$site/api/none") '200 OK[\s\S]*null'
  Visit 'default input' @("$site/api/all") '200 OK[\s\S]*\[\]'
  Visit 'all inputs' @("$site/api/sum?a=1.5&b=2.25&c=true&d=yes") '\{"atrue":3.75,"yes":1(\.0)?\}'
  Visit 'without optional' @("$site/api/sum?a=1&b=2&c=false") '"no":1'
  Visit 'page' @("$site/?search=Milk") '<title>Notes&lt;</title>[\s\S]*<h1>All Notes&lt;</h1>[\s\S]*&lt;b&gt;Milk5[\s\S]*<ul><li class="&lt;b&gt;Milk5">&lt;b&gt;Milk5 false 2.5</li></ul>[\s\S]*>2<[\s\S]*<hr>' '<b>'
  Visit 'page link' @("$site/?search=") '<a href="/2">Home</a>'
  Visit 'page ends early' @("$site/") '<h1>All Notes&lt;</h1>' '<ul>|<hr>'
  Visit 'sql in search' @('-G', '--data-urlencode', "search=' or 1=1 --", "$site/") '200 OK' '<ul>'
  Visit 'go to from a page' @("$site/later/ali") '303[\s\S]*Location: /'
  Visit 'delete' @('-X', 'DELETE', "$site/x/1") '20[04]'
  Visit 'deleted' @("$site/api/notes/1") '400[\s\S]*No note 1'
  Visit 'private field' @("$site/secret") '\[\{"name":"a"\}\]' 'pin'
  Visit 'enum' @("$site/shapes") '"b":null'
  Visit 'database problem' @("$site/bad") '500[\s\S]*Something went wrong' 'nowhere'
  Visit 'database problem in a page' @("$site/bad-page") '500' 'nowhere|before'
  & curl.exe -s --max-time 10 "$site/-stop" | Out-Null
}
if (-not $server.WaitForExit(10000)) { & taskkill.exe /t /f /pid $server.Id | Out-Null; Check 'stop' $false }
$log = [IO.File]::ReadAllText("$PWD\build\site\err.txt")
Check 'memory' ($server.ExitCode -eq 0 -and $log -notmatch 'memory') $log
Check 'log' ($log -match 'no such table: nowhere\s+in .*site.an, line \d+, for GET /bad') $log
Remove-Item env:ASAAN_CHECK_MEMORY, env:PORT, env:DATABASE_URL
"site: $script:count checks, $script:bad failed"
exit [int]($script:bad -gt 0)
