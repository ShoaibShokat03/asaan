# Runs the same website from the disk and as one finished program, and visits it with real requests.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
Remove-Item build\pages -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force build\pages | Out-Null
Copy-Item tests\pages\site, tests\pages\broken build\pages -Recurse
$public = "$PWD\build\pages\site\public"
New-Item -ItemType Directory -Force "$public\.git", "$public\empty" | Out-Null
foreach ($f in '.env', '.git\config', 'app.db', 'code.an', 'key.pem', 'CODE2.AN') { [IO.File]::WriteAllText("$public\$f", 'TOP-SECRET-TEXT') }
[IO.File]::WriteAllText("$public\images\a b $([char]0xFC).txt", 'hello')
[IO.File]::WriteAllText("$PWD\build\pages\site\outside.txt", 'TOP-SECRET-TEXT')
cmd /c "mklink /J `"$public\way-out`" `"$PWD\build\pages\site`"" | Out-Null
$big = New-Object byte[] 60000000; (New-Object Random 7).NextBytes($big); [IO.File]::WriteAllBytes("$public\images\big.bin", $big); $big = $null
$bigHash = (Get-FileHash "$public\images\big.bin").Hash
$script:bad = 0; $script:count = 0
$port = Get-Random -Minimum 21000 -Maximum 40000; $site = "http://localhost:$port"
function Check([string]$name, [bool]$ok, [string]$text) {
  $script:count++
  if (-not $ok) { [Console]::WriteLine("FAIL pages: $script:mode $name`n$text"); $script:bad++ }
}
function Read-Answer([string[]]$arguments) {
  $file = "$PWD\build\pages\answer.txt"
  Remove-Item $file -ErrorAction SilentlyContinue
  & curl.exe -s -i --max-time 10 --path-as-is -g -o $file ($arguments | ForEach-Object { $_.Replace('"', '\"') })
  if (Test-Path $file) { [IO.File]::ReadAllText($file) } else { '' }
}
function Visit([string]$name, [string[]]$arguments, [string]$want, [string]$never) {
  $text = Read-Answer $arguments
  Check $name ($text -cmatch $want -and -not ($never -and $text -cmatch $never)) $text
}
function Start-Site([string]$program, [string]$arguments) {
  $o = @{ FilePath = $program; PassThru = $true; NoNewWindow = $true; RedirectStandardOutput = 'build\pages\out.txt'; RedirectStandardError = 'build\pages\err.txt' }
  if ($arguments) { $o.ArgumentList = $arguments }
  $p = Start-Process @o
  if ($p) { $null = $p.Handle }
  for ($i = 0; $i -lt 200 -and $p -and -not $p.HasExited -and -not (Select-String -Quiet 'ready' build\pages\out.txt); $i++) { Start-Sleep -Milliseconds 100 }
  Check 'start' ($p -and -not $p.HasExited) (Get-Content build\pages\err.txt -Raw)
  $p
}
function Stop-Site($p) {
  if (-not $p) { return }
  & curl.exe -s --max-time 10 "$site/-stop" | Out-Null
  if (-not $p.WaitForExit(10000)) { & taskkill.exe /t /f /pid $p.Id | Out-Null; Check 'stop' $false }
  $log = [IO.File]::ReadAllText("$PWD\build\pages\err.txt")
  Check 'memory' ($p.ExitCode -eq 0 -and $log -notmatch 'memory') $log
  $log
}
$html = 'Accept: text/html'
$env:PORT = "$port"; $env:DATABASE_URL = 'sqlite:build/pages/test.db'; $env:ASAAN_CHECK_MEMORY = '1'

function Test-Site {
  Visit 'head' @("$site/") '(?s)200 OK.*<html lang="ur" dir="rtl">.*<title>Home &quot;&lt;b&gt;&quot; - My shop</title>.*name="description" content="Best &lt;/title&gt; &quot;shoes&quot; &amp; more">.*og:title" content="Home &quot;.*og:image" content="https://shop.pk/images/cover.jpg"'
  Visit 'canonical' @("$site/?utm=1") 'rel="canonical" href="https://shop.pk/">'
  Visit 'own canonical' @("$site/p/x") 'rel="canonical" href="https://shop.pk/p/one\?x=1">'
  Visit 'icon' @("$site/") 'rel="icon" href="/icon.svg"'
  Visit 'layout' @("$site/") '(?s)<body>\s*<header><a href="/" aria-current="page">My shop</a></header><main>.*</main><footer>End</footer>\s*</body>'
  Visit 'no aria-current' @("$site/hidden") '<a href="/">My shop'
  Visit 'json-ld' @("$site/") '\{"@context":"https://schema.org","@type":"Product","name":"\\u003c/script\\u003e\\u003cscript\\u003ealert\(1\)\\u003c/script\\u003e \\"type\\": \{\\"type\\":1\}","offers":\{"@type":"Offer","price":"19.99"\}\}</script>' 'cost'
  Visit 'cards' @("$site/") '<section><article class="a&lt;b&gt;"><a href="/p/a&lt;b&gt;">a&lt;b&gt;</a><button disabled="" data-busy="true">Go</button></article><article class="x&quot; onclick=&quot;y"><a href="/p/x&quot; onclick=&quot;y">x&quot; onclick=&quot;y</a><button data-busy="false">Go</button></article></section>' '&amp;lt;|<b>'
  Visit 'join' @("$site/") '</article><hr><article'
  Visit 'left out' @("$site/") '<article class="none"><a>none</a><button data'
  Visit 'bad link' @("$site/") '<article class="bad"><a href="#">' 'javascript:'
  Visit 'strict policy' @("$site/styled") "Content-Security-Policy: default-src 'none'; script-src 'self'; connect-src 'self'; style-src 'self'; " "unsafe|<style|<script>"
  $styled = Read-Answer @("$site/styled?color=blue%22%3E&width=5px;x:y")
  Check 'css value refused' ($styled -match '/_an/values.css\?x\d+=3&amp;x\d+=6">') $styled
  Check 'js values' ($styled -match '\.js" data-values="\[\{&quot;color&quot;:&quot;blue\\&quot;(&gt;|\\u003e)&quot;\},\[3,2\],&quot;blue\\&quot;(&gt;|\\u003e)&quot;,&quot;blue\\&quot;(&gt;|\\u003e)&quot;\]"></script>') $styled
  Check 'one plain script' ([regex]::Matches($styled, '<script defer src="/_an/[0-9a-f]{16}\.js"></script>').Count -eq 1 -and $styled -match '<script defer src="/app.js"></script>') $styled
  $files = [regex]::Matches($styled, '"(/_an/[^"?]+)"') | ForEach-Object { $_.Groups[1].Value } | Select-Object -Unique
  Check 'number of files' (@($files).Count -eq 5 -and "$files" -notmatch 'app\.css') "$files" # no empty app.css
  $css = @($files | Where-Object { $_ -like '*.css' })[2]; $js = @($files | Where-Object { $_ -like '*.js' })[0]
  Visit 'css file' @("$site$css") '(?s)200 OK.*Cache-Control: public, max-age=31536000, immutable.*text/css.*content: "}"; color: var\(--x\d+\); width: var\(--x\d+\); }.*margin: calc\(var\(--x\d+\)\*1px\) calc\(var\(--x\d+\)\*1%\);'
  Visit 'js file' @("$site$js") '(?s)text/javascript.*\(async \(\$an1, \$an2, \$an3, \$an4\) => \{.*const data =  \$an1 , list =  \$an2 ;.*\+ "\\n" \+.*dataset.values\)\);'
  Visit 'css values' @("$site/_an/values.css?x1=red&x2=-1.5rem&x3=rgb(1,2%2C3)&x4=%23ff0000") ':root\{--x1:red;--x2:-1.5rem;--x3:rgb\(1,2,3\);--x4:#ff0000;\}'
  Visit 'hostile css values' @("$site/_an/values.css?x1=red;}*{a:b&x2=url(//a)&x=1&y1=1&x1a=1&x3=a/**/&x4=%3C/style%3E&x5=expression(1)&x6=rgb(url(x))&x7=&x8=1px;&x9=%5Ca") ':root\{\}'
  # Code pasted into html: each fixed script and style is a file, and nothing stays inline
  $pasted = Read-Answer @("$site/counter")
  Check 'pasted' ([regex]::Matches($pasted, '<script src="/_an/[0-9a-f]{16}\.js"></script>').Count -eq 3 -and $pasted -match '<link rel="stylesheet" href="/_an/[0-9a-f]{16}\.css" media="screen">' -and $pasted -match '<p id="s" data-an-style="[0-9a-f]{16}">' -and $pasted.Contains('id="data">{"a": {"b": "x\ny"}}</script>') -and $pasted -notmatch '<style|count\+\+| style=') $pasted
  $code = [regex]::Matches($pasted, '<script src="([^"]+)"') | ForEach-Object { $_.Groups[1].Value }
  Visit 'pasted script' @("$site$($code[0])") '(?s)text/javascript.*let count = 0.*\.onclick = \(\) => \{\s+count\+\+\s'
  Visit 'pasted backslash' @("$site$($code[1])") 'split\("\\n"\).*/\^\\d\{2\}\$/'
  Visit 'pasted short text' @("$site$($code[2])") '\{ document\.body\.dataset\.short = "a\\nb" \}'
  Visit 'style attribute' @("$site$([regex]::Matches($pasted, '/_an/[0-9a-f]{16}\.css')[0].Value)") ':not\(#_\):not\(#_\)\{color: rgb\(9, 8, 7\); font-family: "Arial"\}'
  Visit 'no such code' @("$site/_an/x.js") '404'
  # The folder public
  Visit 'file' @("$site/site.css") '(?s)200 OK.*Content-Type: text/css; charset=utf-8.*max-width: none'
  Visit 'svg' @("$site/icon.svg") 'Content-Type: image/svg\+xml'
  Visit 'page before file' @("$site/logo.txt") 'the page wins'
  Visit 'spaces and letters' @("$site/images/a%20b%20%C3%BC.txt") '(?s)200 OK.*hello'
  & curl.exe -s --max-time 60 -o build\pages\big.bin "$site/images/big.bin" # goes out in pieces
  Check 'big file' ((Get-FileHash build\pages\big.bin).Hash -eq $bigHash) "$((Get-Item build\pages\big.bin).Length) bytes"
  Visit 'big HEAD' @('-I', "$site/images/big.bin") '200 OK[\s\S]*Content-Length: 60000000'
  Visit 'HEAD' @('-I', "$site/images/data.bin") '(?s)200 OK.*Content-Length: 10|(?s)Content-Length: 0' '012'
  Visit 'part' @('-H', 'Range: bytes=2-4', "$site/images/data.bin") '(?s)206 .*Content-Range: bytes 2-4/10.*\n234$'
  Visit 'last part' @('-H', 'Range: bytes=-3', "$site/images/data.bin") '(?s)bytes 7-9/10.*\n789$'
  Visit 'open part' @('-H', 'Range: bytes=8-', "$site/images/data.bin") '(?s)bytes 8-9/10.*\n89$'
  Visit 'part too far' @('-H', 'Range: bytes=50-', "$site/images/data.bin") '416 [\s\S]*bytes \*/10'
  Visit 'wrong part' @('-H', 'Range: bytes=5-2', "$site/images/data.bin") '(?s)200 OK.*0123456789'
  Visit 'huge part' @('-H', 'Range: bytes=0-99999999999999999999999', "$site/images/data.bin") '(?s)20[06] .*0123456789'
  Visit 'folder' @("$site/docs/") '(?s)200 OK.*<h1>Docs'
  Visit 'folder without /' @("$site/docs?a=1") '301[\s\S]*Location: /docs/\?a=1'
  Visit 'empty folder' @("$site/empty/") '404'
  Visit 'POST to a file' @('-d', 'a=1', "$site/site.css") '40[45]'
  foreach ($path in '.env', '.git/config', 'app.db', 'APP.DB', 'code.an', 'CODE2.AN', 'key.pem', 'way-out/outside.txt', '../outside.txt', '%2e%2e/outside.txt', '..%5coutside.txt', '..%2foutside.txt', 'docs/../.env', 'app.db.', 'app.db%20', 'app.db::$DATA', '.env%00.txt', 'way-out/', 'CON', 'images%5cdata.bin', '//localhost/c$/x', 'C:/Windows/win.ini', '%c0%ae%c0%ae/outside.txt', 'SITE.CSS', 'APP~1.DB', '.well-known/../.env') {
    Visit "closed $path" @('-H', $html, "$site/$path") 'HTTP/1.1 4\d\d' 'TOP-SECRET-TEXT|200 OK'
  }
  $tag = [regex]::Match((Read-Answer @("$site/site.css")), 'ETag: (\S+)').Groups[1].Value
  Visit 'file not changed' @('-H', "If-None-Match: $tag", "$site/site.css") '304 ' 'max-width'
  Visit 'file changed' @('-H', 'If-None-Match: "x"', "$site/site.css") '200 OK'
  $tag = [regex]::Match((Read-Answer @("$site/hidden")), 'ETag: (\S+)').Groups[1].Value
  Visit 'page not changed' @('-H', "If-None-Match: W/$tag", "$site/hidden") '304 ' 'Hidden'
  Visit 'page HEAD' @('-I', "$site/hidden") '(?s)200 OK.*ETag' '<html'
  # Addresses
  Visit 'moved' @("$site/old") '301[\s\S]*Location: /new%20page'
  Visit 'go' @("$site/go") '303[\s\S]*Location: /'
  Visit 'last /' @("$site/hidden/?a=%2F1") '301[\s\S]*Location: /hidden\?a=%2F1'
  Visit 'last / with input' @("$site/p/a%20b/") '301[\s\S]*Location: /p/a%20b\r'
  Visit 'last / nowhere' @("$site/nowhere/") '404'
  Visit 'hidden' @("$site/hidden") 'name="robots" content="noindex"' 'canonical'
  Visit 'robots' @("$site/robots.txt") '(?s)200 OK.*User-agent: \*\s+Allow: /\s+Sitemap: https://shop.pk/sitemap.xml'
  Visit 'add' @('-d', "title=a%26b%3C%2Floc%3E%20%22%C3%BC", "$site/add") '20[04]'
  Visit 'sitemap' @("$site/sitemap.xml") '(?s)application/xml.*<loc>https://shop.pk/</loc>.*<loc>https://shop.pk/styled</loc>.*<loc>https://shop.pk/p/a&amp;b%3C/loc%3E%20%22%C3%BC</loc></url>\s*</urlset>' 'hidden|\{'
  # Error pages
  Visit 'own 404' @('-H', $html, "$site/nowhere") '(?s)404 Not Found.*<title>Nothing here - My shop</title>.*noindex.*<header>.*<h1[^>]*>Nothing here</h1>'
  Visit '404 for programs' @("$site/nowhere") '404[\s\S]*\{"error":"This page does not exist"\}'
  Visit 'own 500' @("$site/broken") '(?s)500 .*<title>Sorry - My shop</title>.*<header>.*The number of this problem is' 'secret reason'
  Visit 'own 500 after a stop' @("$site/stops") '(?s)500 .*<title>Sorry - My shop' 'before'
  Visit 'standard 400' @("$site/refused") '(?s)400 .*<header>.*<h1[^>]*>Bad Request</h1>\s*<p[^>]*>No &lt;b&gt;shoes'
  # Many visitors at once: everybody gets only their own values, also when others stop with a mistake
  $urls = 1..80 | ForEach-Object { "$site/styled?color=c$_"; if ($_ % 4 -eq 0) { "$site/stops" } }
  $all = (& curl.exe -s --parallel --parallel-max 40 --max-time 30 $urls | Out-String)
  $seen = [regex]::Matches($all, 'data-values="\[\{&quot;color&quot;:&quot;(c\d+)&quot;\},\[3,2\],&quot;(c\d+)&quot;,&quot;(c\d+)&quot;\]') | Where-Object { $_.Groups[1].Value -eq $_.Groups[2].Value -and $_.Groups[1].Value -eq $_.Groups[3].Value } | ForEach-Object { $_.Groups[1].Value } | Select-Object -Unique
  $sorry = [regex]::Matches($all, 'Sorry - My shop').Count
  Check 'many at once' (@($seen).Count -eq 80 -and [regex]::Matches($all, 'Something went wrong|"error"|Sorry').Count -ge 20) "$(@($seen).Count) of 80, $sorry"
  Visit 'broken layout' @("$site/broken-layout") '(?s)500 .*<header>.*The number|500 ' 'the layout is broken'
}

$script:mode = 'docs' # every example must be right
$n = 0
foreach ($m in [regex]::Matches([IO.File]::ReadAllText("$PWD\docs\pages.md").Replace("`r", ''), '(?s)```js\n(.*?)```')) {
  $n++
  $before = if ($m.Groups[1].Value -match '<Note>') { "class Note {`n  id: int`n  text: string`n}`ntable notes of Note { id: auto }`n" }
  [IO.File]::WriteAllText("$PWD\build\pages\docs-$n.an", $before + $m.Groups[1].Value)
  $text = (cmd /c "build\asaan.exe check build\pages\docs-$n.an 2>&1" | Out-String)
  Check "example $n" ($LASTEXITCODE -eq 0) $text
}
Check 'examples' ($n -ge 6) "$n"

$env:SITE_URL = 'https://shop.pk/'
$script:mode = 'run'
$p = Start-Site build\asaan.exe 'run build\pages\site\site.an'
if ($p -and -not $p.HasExited) { Test-Site }
$log = Stop-Site $p
Check 'log' ($log -match 'secret reason' -and $log -match 'the layout is broken' -and $log -match 'site.an, line \d+, for GET /stops') $log

$script:mode = 'build'
Remove-Item build\pages\test.db*
$text = (cmd /c "build\asaan.exe build build\pages\site\site.an -o build\pages\one.exe 2>&1" | Out-String)
Check 'build' ($LASTEXITCODE -eq 0 -and $text -match 'with 8 files from the folder public') $text
cmd /c "rmdir `"$public\way-out`""
Remove-Item build\pages\site -Recurse -Force # the program must not need it
$p = Start-Site build\pages\one.exe
if ($p -and -not $p.HasExited) { Test-Site }
$null = Stop-Site $p
$bytes = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes("$PWD\build\pages\one.exe"))
Check 'no secret files inside' (-not $bytes.Contains('TOP-SECRET-TEXT')) ''

$script:mode = 'broken'
Remove-Item env:SITE_URL
$p = Start-Site build\asaan.exe 'run build\pages\broken\site.an'
if ($p -and -not $p.HasExited) {
  Visit 'layout' @("$site/") '(?s)500 .*<h1[^>]*>Internal Server Error</h1>' 'never works'
  Visit '404' @('-H', $html, "$site/x") '(?s)404 .*<h1[^>]*>Not Found</h1>' 'broken'
  Visit 'no database, no sitemap' @("$site/sitemap.xml") "<loc>http://localhost:$port/</loc>"
}
$null = Stop-Site $p

$script:mode = 'counter' # code pasted from another page
$p = Start-Site build\asaan.exe 'run tests\pages\counter\site.an'
if ($p -and -not $p.HasExited) {
  Visit 'page' @("$site/about") '(?s)<button id="add">Add</button>\s*<script src="/_an/[0-9a-f]{16}.js"></script>' 'count\+\+'
  if ($env:ASAAN_TEST_BROWSER) { # a real browser, which clicks
    $edge = Start-Process $env:ASAAN_TEST_BROWSER "--headless --disable-gpu --no-first-run --remote-debugging-port=$($port + 1) --user-data-dir=`"$PWD\build\pages\browser`" about:blank" -PassThru
    node tests\pages\browser.mjs ($port + 1) $site | Write-Host; Check 'browser' ($LASTEXITCODE -eq 0)
    & taskkill.exe /t /f /pid $edge.Id 2>&1 | Out-Null
  }
}
$null = Stop-Site $p
$env:SITE_URL = 'shop.pk'
$text = (cmd /c "build\asaan.exe run build\pages\broken\site.an 2>&1" | Out-String)
Check 'wrong SITE_URL' ($LASTEXITCODE -eq 1 -and $text -match 'SITE_URL must be the address') $text
Remove-Item env:SITE_URL, env:ASAAN_CHECK_MEMORY, env:PORT, env:DATABASE_URL
"pages: $script:count checks, $script:bad failed"
exit [int]($script:bad -gt 0)
