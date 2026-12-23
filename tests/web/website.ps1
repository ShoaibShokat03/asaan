# Runs samples\11-notes-website.an as a real website and uses it like a visitor.
Set-Location "$PSScriptRoot\..\.."
$asaan = "$PWD\build\asaan.exe"; $work = "$PWD\build\website"; $script:bad = 0; $script:count = 0
Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $work | Out-Null
Copy-Item samples\11-notes-website.an "$work\site.an"; Set-Location $work
$out = & $asaan test site.an; if ($LASTEXITCODE) { 'FAIL the tests in the website'; $out; exit 1 }
if (Test-Path app.db) { 'FAIL the tests touched the real database'; exit 1 }
& $asaan build site.an | Out-Null; if ($LASTEXITCODE) { 'FAIL build'; exit 1 }
$port = 18474; $env:PORT = "$port"; $env:ASAAN_CHECK_MEMORY = '1'; $site = "http://localhost:$port"
function Visit([string]$name, [string[]]$arguments, [string]$want, [string]$never) {
  $script:count++; $text = (& curl.exe -s -i --max-time 10 @arguments | Out-String)
  if ($text -notmatch $want -or ($never -and $text -match $never)) { "FAIL $name"; $text; $script:bad++ }
}
function Start-Site {
  $script:server = Start-Process .\site.exe -PassThru -NoNewWindow -RedirectStandardOutput out.txt -RedirectStandardError err.txt; $null = $server.Handle
  for ($i = 0; $i -lt 50 -and -not (Select-String -Quiet 'ready' out.txt); $i++) { Start-Sleep -Milliseconds 100 }
}
function Stop-Site {
  $script:count++; & curl.exe -s "$site/-stop" | Out-Null
  if (-not $server.WaitForExit(10000)) { $server.Kill(); 'FAIL it did not stop'; $script:bad++ }
  elseif ($server.ExitCode) { "FAIL exit $($server.ExitCode)"; [IO.File]::ReadAllText("$work\err.txt"); $script:bad++ }
}
Start-Site
Visit 'empty page' @("$site/") '200 OK[\s\S]*<title>My notes</title>[\s\S]*No notes here yet'
Visit 'add' @('-d', 'text= Buy milk ', "$site/add") '303[\s\S]*Location: /'
Visit 'add code' @('--data-urlencode', "text=<script>alert('x')</script>", "$site/add") '303'
Visit 'sql text' @('--data-urlencode', "text='); drop table notes; --", "$site/add") '303'
Visit 'nothing' @('-d', 'text=  ', '-H', 'accept: text/html', "$site/add") '400[\s\S]*Write some text first'
Visit 'missing' @('-d', 'a=b', "$site/add") '400[\s\S]*`text` is missing'
Visit 'list' @("$site/") '<a class="an-link" href="/notes/1">Buy milk</a>[\s\S]*Mark as done' '<script|No notes'
Visit 'safe text' @("$site/") '&lt;script&gt;'
Visit 'search' @("$site/?search=milk") 'value="milk"[\s\S]*Buy milk' 'drop table'
Visit 'dangerous search' @("$site/?search=%22%3E%3Cscript%3E") 'value="&quot;&gt;&lt;script&gt;"' '"><script'
Visit 'done' @('-X', 'POST', "$site/done/1") '303'
Visit 'one' @("$site/notes/1") '<h1[^>]*>Buy milk</h1>[\s\S]*This is done\.[\s\S]*<a class="an-link" href="/">Back'
Visit 'missing note' @("$site/notes/99") '400[\s\S]*This note does not exist'
Visit 'wrong id' @("$site/notes/x") '404'
Visit 'json' @("$site/api/notes") '\[\{"id":1,"text":"Buy milk","done":true\},\{"id":2'
Visit 'other website' @('-H', 'origin: http://bad.example', '-d', 'text=a', "$site/add") '403'
$second = (cmd /c 'site.exe 2>&1' | Out-String); $script:count++
if ($LASTEXITCODE -ne 1 -or $second -notmatch 'could not start on port') { 'FAIL two websites on one port'; $second; $script:bad++ }
1..5 | ForEach-Object { & curl.exe -s -o NUL -H 'connection: close' "$site/" } # leaves closed connections on the port
Stop-Site
Start-Site
Visit 'still saved' @("$site/api/notes") '"Buy milk"'
Stop-Site
"website: $script:count checks, $script:bad failed"
exit [int]($script:bad -gt 0)
