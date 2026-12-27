# Checks the web layer: safe places in HTML, then a small website that is really visited.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
Remove-Item build\web -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force build\web | Out-Null
$flags = '-std=gnu11 -O1 -Wall -Wextra -Wshadow -Wno-unused-function -Wno-missing-field-initializers -fsanitize=undefined -fsanitize-trap=undefined'
$src = (Get-ChildItem src -Filter *.c | Where-Object Name -notin main.c, tools.c, dev.c, lsp.c, learn.c, learn_server.c, web_check.c | ForEach-Object { "src\$($_.Name)" }) -join ' '
$out = cmd /c "gcc $flags -o build\web\html.exe tests\web\html.c build\runtime_text.c $src 2>&1 && gcc $flags -o build\web\site.exe tests\web\site.c -lws2_32 -lbcrypt 2>&1"
if ($LASTEXITCODE -or $out) { $out | Select-Object -First 40; 'FAIL web: warnings or errors'; exit 1 }
& .\build\web\html.exe; if ($LASTEXITCODE) { exit 1 }

$script:bad = 0; $script:count = 0; $port = 18473
function Visit([string]$name, [string[]]$arguments, [string]$want, [string]$never) {
  $script:count++
  $text = (& curl.exe -s -i --max-time 10 @arguments | Out-String)
  if ($text -notmatch $want -or ($never -and $text -match $never)) { "FAIL $name"; $text; $script:bad++ }
}
$site = "http://localhost:$port"
$env:PORT = "$port"; $env:DATABASE_URL = 'sqlite:build/web/test.db'
$server = Start-Process .\build\web\site.exe -PassThru -NoNewWindow -RedirectStandardOutput build\web\out.txt -RedirectStandardError build\web\err.txt
try {
  for ($i = 0; $i -lt 50 -and -not (Select-String -Quiet 'ready' build\web\out.txt); $i++) { Start-Sleep -Milliseconds 100 }
  $json = 'content-type: application/json'
  Visit 'form' @('-d', 'text=Milk&price=2.50', "$site/api/notes") '200 OK[\s\S]*\{"id":1,"text":"Milk","price":"2.5"\}' 'hidden|adminHint'
  [IO.File]::WriteAllText("$PWD\build\web\body.json", '{"text": "<b onclick=''x''>\"&", "price": null, "other": 1}')
  Visit 'json' @('-H', $json, '-d', '@build/web/body.json', "$site/api/notes") '"id":2,.*"price":null\}'
  Visit 'dangerous link' @('--data-urlencode', 'text=JavaScript:alert(1)', "$site/api/notes") '"id":3'
  Visit 'sql text' @('--data-urlencode', "text='; drop table x --", "$site/api/notes") '"id":4'
  Visit 'read' @("$site/api/notes/1") '"Milk"'
  Visit 'public problem' @("$site/api/notes/99") '400 Bad[\s\S]*\{"error":"No (<|\\u003c)note(>|\\u003e)"\}'
  Visit 'wrong id' @("$site/api/notes/abc") '404'
  Visit 'big id' @("$site/api/notes/99999999999999999999") '404'
  Visit 'exact path first' @("$site/api/notes/new?yes=true") 'true'
  Visit 'wrong bool' @("$site/api/notes/new?yes=maybe") '400[\s\S]*`yes` must be true or false'
  Visit 'missing' @('-d', 'price=1', "$site/api/notes") '400[\s\S]*`text` is missing'
  Visit 'wrong number' @('-d', 'text=a&price=abc', "$site/api/notes") '400[\s\S]*`price` must be a number'
  Visit 'too long' @('-d', 'text=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa', "$site/api/notes") '400[\s\S]*`text` must have at most 20 letters'
  Visit 'wrong json' @('-H', $json, '-d', '[1', "$site/api/notes") '400[\s\S]*JSON is not correct'
  Visit 'json list' @('-H', $json, '-d', '[1]', "$site/api/notes") '400[\s\S]*must be an object'
  Visit 'other body' @('-H', 'content-type: text/xml', '-d', '<a/>', "$site/api/notes") '415'
  Visit 'other website' @('-H', 'origin: http://bad.example', '-d', 'text=a', "$site/api/notes") '403'
  Visit 'origin null' @('-H', 'origin: null', '-d', 'text=a', "$site/api/notes") '403'
  Visit 'other website, no origin' @('-H', 'sec-fetch-site: cross-site', '-d', 'text=a', "$site/api/notes") '403'
  Visit 'own origin' @('-H', "origin: $site", '-d', 'text=own', "$site/api/notes") '200 OK'
  Visit 'wrong method' @('-X', 'DELETE', "$site/api/notes") '405[\s\S]*Allow: POST'
  Visit 'missing page' @("$site/nothing") '404[\s\S]*\{"error"'
  Visit 'missing page in a browser' @('-H', 'accept: text/html', "$site/nothing") '404[\s\S]*<h1[^>]*>Not Found</h1>'
  Visit 'page' @("$site/") '<title>My notes &amp; more</title>[\s\S]*<h1[^>]*>My notes &amp; more</h1>[\s\S]*<li title="Milk"><a href="/x\?q=Milk">Milk</a> <a href="Milk">go' '<b onclick|href="JavaScript'
  Visit 'page, safe values' @("$site/") '&lt;b onclick=&#39;x&#39;&gt;&quot;&amp;[\s\S]*<a href="#">go'
  Visit 'page rules' @("$site/") "Content-Security-Policy: default-src 'none'; script-src 'self'"
  Visit 'search text' @("$site/?search=%3Cscript%3E") '&lt;script&gt;</a>' '<script'
  Visit 'head' @('--head', "$site/") '200 OK' '<h1[^>]*>'
  Visit 'stopped' @("$site/crash") '500[\s\S]*number of this problem is \d+' 'divide'
  Visit 'still running' @("$site/api/notes/1") '"Milk"'
  Visit 'private problem' @("$site/broken") '500[\s\S]*Something went wrong' 'private detail'
  Visit 'endless function' @("$site/deep") '500[\s\S]*Something went wrong' 'called itself'
  Visit 'too much memory' @("$site/memory") '500[\s\S]*Something went wrong' 'memory'
  # While one visitor waits, and one runs a loop that never ends, others are answered.
  $slow = Start-Process curl.exe -PassThru -NoNewWindow -ArgumentList '-s', "$site/slow" -RedirectStandardOutput build\web\slow.txt
  Start-Sleep -Milliseconds 300
  $watch = [Diagnostics.Stopwatch]::StartNew()
  Visit 'while another waits' @("$site/api/notes/1") '"Milk"'
  $script:count++; if ($watch.ElapsedMilliseconds -gt 1200 -or $slow.HasExited) { "FAIL one visitor held up another"; $script:bad++ }
  $slow.WaitForExit()
  $script:count++; if ([IO.File]::ReadAllText("$PWD\build\web\slow.txt") -notmatch 'waited') { 'FAIL the slow page'; $script:bad++ }
  Visit 'endless loop' @("$site/forever") '500[\s\S]*Something went wrong' 'pause'
  Visit 'go to' @('-X', 'POST', "$site/leave") '303[\s\S]*Location: /notes'
  $watch = [Diagnostics.Stopwatch]::StartNew(); $web = New-Object Net.WebClient
  for ($i = 0; $i -lt 1000; $i++) { [void]$web.DownloadString("$site/api/notes/1") }
  "web: 1000 visits with SQLite in $($watch.ElapsedMilliseconds) ms"
} finally { if (-not $server.HasExited) { $server.Kill() }; $server.WaitForExit() }
$log = [IO.File]::ReadAllText("$PWD\build\web\err.txt"); $script:count += 2
if ($log -notmatch 'Cannot divide by zero\s+in site.an, line 77, for GET /crash' -or $log -notmatch 'private detail\s+in site.an, line 78') { 'FAIL the log'; $log; $script:bad++ }
# Again without the visit that stops, to find memory that was not freed.
$env:ASAAN_CHECK_MEMORY = '1'; $env:DATABASE_URL = 'sqlite:build/web/memory.db'
$server = Start-Process .\build\web\site.exe -PassThru -NoNewWindow -RedirectStandardOutput build\web\out.txt -RedirectStandardError build\web\err.txt
$null = $server.Handle
for ($i = 0; $i -lt 50 -and -not (Select-String -Quiet 'ready' build\web\out.txt); $i++) { Start-Sleep -Milliseconds 100 }
foreach ($a in @('-d', 'text=a&price=1', "$site/api/notes"), @('-d', 'text=a&price=x', "$site/api/notes"), @('-H', $json, '-d', '{"text":1}', "$site/api/notes"), @("$site/?search=a"), @("$site/api/notes/1"), @("$site/api/notes/9"), @("$site/broken"), @('-d', 'a=1', "$site/leave"), @("$site/-stop")) { & curl.exe -s --max-time 10 @a | Out-Null }
if (-not $server.WaitForExit(10000)) { $server.Kill(); 'FAIL it did not stop'; $script:bad++ }
elseif ($server.ExitCode) { 'FAIL memory'; [IO.File]::ReadAllText("$PWD\build\web\err.txt"); $script:bad++ }
$script:count++; Remove-Item env:ASAAN_CHECK_MEMORY
$again = cmd /c "set DATABASE_URL=sqlite:build/web/html.exe&& build\web\site.exe 2>&1"
if ($LASTEXITCODE -ne 1 -or "$again" -notmatch 'Error') { 'FAIL a wrong database file'; $again; $script:bad++ }
"web: $script:count checks, $script:bad failed"
exit [int]($script:bad -gt 0)
