# Inputs, rules, forms with mistakes, answers, cookies, limits and other websites, with real visits.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
Remove-Item build\server-test -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force build\server-test | Out-Null
$script:bad = 0; $script:count = 0
$port = Get-Random -Minimum 21000 -Maximum 29000; $site = "http://localhost:$port"
$jar = 'build/server-test/cookies.txt'; $body = 'build/server-test/body.json'
function Check([string]$name, [bool]$ok, [string]$text) {
  $script:count++
  if (-not $ok) { "FAIL server: $name"; $text; $script:bad++; if ($script:bad -gt 25) { 'Too many mistakes'; if ($server) { & taskkill.exe /t /f /pid $server.Id | Out-Null }; exit 1 } }
}
function Visit([string]$name, [string[]]$arguments, [string]$want, [string]$never) {
  $script:last = (& curl.exe -s -i --max-time 10 @arguments | Out-String)
  Check $name ($last -match $want -and -not ($never -and $last -match $never)) $last
}
function Json([string]$name, [string]$path, [string]$json, [string]$want, [string]$never) {
  [IO.File]::WriteAllText("$PWD\$body", $json)
  Visit $name @('-H', 'content-type: application/json', '--data-binary', "@$body", "$site$path") $want $never
}
# Sends exactly these bytes, and gives all that comes back.
function Raw([string]$name, [string]$text, [string]$want, [string]$never) {
  $c = New-Object Net.Sockets.TcpClient('127.0.0.1', $port); $c.ReceiveTimeout = 5000
  $s = $c.GetStream(); $b = [Text.Encoding]::GetEncoding(28591).GetBytes($text); $all = ''
  try {
    $s.Write($b, 0, $b.Length); $c.Client.Shutdown('Send'); $buffer = New-Object byte[] 65536
    while (($n = $s.Read($buffer, 0, $buffer.Length)) -gt 0) { $all += [Text.Encoding]::GetEncoding(28591).GetString($buffer, 0, $n) }
  } catch { }
  $c.Close()
  Check $name ($all -match $want -and -not ($never -and $all -match $never)) $all
}
$env:PORT = "$port"; $env:ASAAN_CHECK_MEMORY = '1'; $env:SECRET_KEY = 'a long secret for the tests'
$env:TRUSTED_PROXY = '127.0.0.1'; $env:LOG_REQUESTS = 'on'
function Start-Site([string]$file = 'server.an') {
  $script:server = Start-Process build\asaan.exe "run tests\server\$file" -PassThru -NoNewWindow -RedirectStandardOutput build\server-test\out.txt -RedirectStandardError build\server-test\err.txt
  $null = $server.Handle
  for ($i = 0; $i -lt 200 -and -not $server.HasExited -and -not (Select-String -Quiet 'ready' build\server-test\out.txt); $i++) { Start-Sleep -Milliseconds 100 }
  Check 'start' (-not $server.HasExited) (Get-Content build\server-test\err.txt -Raw)
  if ($server.HasExited) { exit 1 }
}
function Stop-Site {
  & curl.exe -s --max-time 10 "$site/-stop" | Out-Null
  if (-not $server.WaitForExit(10000)) { & taskkill.exe /t /f /pid $server.Id | Out-Null; Check 'stop' $false }
  $script:log = [IO.File]::ReadAllText("$PWD\build\server-test\err.txt")
}
Start-Site
if (-not $server.HasExited) {
  # Inputs from JSON
  Json 'good order' '/order' '{"name":"Ali","email":"a@b.co","items":[{"name":"x","price":"2.5"}],"pay":"cash"}' '204'
  Json 'all mistakes' '/order' '{"name":"A","email":"no","items":[],"nam":1}' '400[\s\S]*`nam` is not an input[\s\S]*\{"nam":"This is not an input[^}]*"name":"This must have at least 2 letters","email":"This must be an email[^}]*"items":"This must have at least 1 item","pay":"This is missing"\}\}'
  Json 'nested place' '/order' '{"name":"Ali","email":"a@b.co","items":[{"name":"x","price":1},{"name":"x","price":"abc"}],"pay":"cash"}' '400[\s\S]*`items\[1\].price` must be a number'
  Json 'nested missing' '/order' '{"name":"Ali","email":"a@b.co","items":[{"name":"x"}],"pay":"cash"}' '`items\[0\].price` is missing'
  Json 'nested extra' '/order' '{"name":"Ali","email":"a@b.co","items":[{"name":"x","price":1,"admin":true}],"pay":"cash"}' '400[\s\S]*`items\[0\].admin` is not known here'
  Json 'too many items' '/order' '{"name":"Ali","email":"a@b.co","items":[{"name":"x","price":1},{"name":"x","price":1},{"name":"x","price":1},{"name":"x","price":1}],"pay":"cash"}' 'must have at most 3 items'
  Json 'field default' '/echo' '{"items":[{"name":"x","price":1}]}' '"count":1'
  Json 'enum' '/pay' '{"pay":{"card":{"last4":"1234"}}}' '"last4":"1234"'
  Json 'wrong enum' '/pay' '{"pay":"gold"}' '400[\s\S]*`pay` must be a choice of `Payment`'
  Json 'map' '/order' '{"name":"Ali","email":"a@b.co","items":[{"name":"x","price":1}],"pay":"cash","extra":{"a":"b"}}' '`extra.a` must be a whole number, but it is text'
  Json 'same name twice' '/pay' '{"pay":"cash","pay":"cash"}' '400[\s\S]*already used'
  Json 'very deep' '/pay' ('{"pay":' + '[' * 5000) '400'
  Json 'json text' '/pay' '"cash"' '400[\s\S]*must be an object'
  Json 'odd name' '/pay' '{"\u0000<b>\n":1,"pay":"cash"}' '400' '<b>'
  Visit 'object in a form' @('-d', 'pay=cash&items=x', "$site/echo") '400[\s\S]*`items` must be sent as JSON'
  # Inputs from an address
  Visit 'lists' @("$site/colors?color=green&tags=a&tags=b%2Cc&more=red&more=green&size=10&w=0.5&m=-3") '200 OK[\s\S]*green \[\\"a\\", \\"b,c\\"\] \[\w*\.?red, \w*\.?green\] 10 0.5 -3'
  Visit 'nothing sent' @("$site/colors") '200 OK[\s\S]*red \[\] \[\] 1 0(\.0)? 1'
  # Many values with one name, and own lines in <head>
  $from = @('-H', "Origin: $site"); $kind = 'content-type: application/x-www-form-urlencoded'
  Visit 'page with lists' @("$site/boxes?kind=red&kind=green&id=&id=5&id=6") '\[red, green\] \[5, 6\]</p>'
  Visit 'page with nothing' @("$site/boxes") '\[\] \[7\]</p>'
  Visit 'page with a wrong value' @("$site/boxes?kind=red&kind=blue") '400[\s\S]*`kind` must be one of: red, green'
  Visit 'form with lists' ($from + @('-d', 'kind=red&kind=green&id=1&id=2&price=1.5&price=2&on=on&on=false', "$site/boxes")) '200 OK[\s\S]*\[red, green\] \[1, 2\] false \[true, false\]'
  Visit 'empty form' ($from + @('-X', 'POST', '-H', $kind, "$site/boxes")) '200 OK[\s\S]*\[\] \[\] true \[true\]'
  Visit 'no form' ($from + @('-X', 'POST', "$site/boxes")) '400[\s\S]*`kind` is missing. `id` is missing'
  Visit 'wrong in a list' ($from + @('-d', 'kind=red&kind=red&kind=red&id=1&id=x&on=maybe', "$site/boxes")) '400[\s\S]*"kind":"This must have at most 2 items","id":"This must be a whole number","on":"This must be true or false"'
  Json 'json list is missing' '/boxes' '{"kind":[]}' '400[\s\S]*`id` is missing'
  Visit 'boxes come back' ($from + @('-L', '-c', $jar, '-b', $jar, '-H', 'Accept: text/html', '-e', "$site/boxes", '-d', 'kind=red&kind=%22x', "$site/boxes")) '303[\s\S]*value="red" checked=""[\s\S]*value="green"><[\s\S]*value="&quot;x" checked=""[\s\S]*This must be one of: red, green'
  [IO.File]::WriteAllText("$PWD\build\server-test\a.txt", 'hello'); $file = '@build/server-test/a.txt'
  Visit 'files with one name' ($from + @('-F', 'names=a', '-F', 'names=b', '-F', "files=$file", '-F', "files=$file", '-F', "more=$file", "$site/many")) '200 OK[\s\S]*\[\\"a\\", \\"b\\"\] 2 false'
  Visit 'no files' ($from + @('-F', 'names=a', "$site/many")) '200 OK[\s\S]*\] 0 true'
  Visit 'too many files' ($from + @('-F', "files=$file", '-F', "files=$file", '-F', "files=$file", "$site/many")) '400[\s\S]*`files` must have at most 2 items'
  Visit 'own head' @("$site/boxes") '<meta name="author" content="&quot;&gt;&lt;script&gt;\[\]">\s*<meta property="og:type" content="article">\s*<meta property="og:image" content="/a b.png">\s*<link rel="alternate" href="/ur\?a=1&amp;b=&quot;" hreflang="ur">\s*<link rel="icon" href="/i.png" sizes="32x32">' 'javascript:|content="website"|rel="me"'
  Visit 'bad address in head' @("$site/boxes?id=1") 'og:type" content="article"' 'og:image|javascript:'
  Visit 'rules' @("$site/colors?size=11&w=0.4&m=9.991&tags=1&tags=2&tags=3&tags=4&color=blue") '"color":"This must be one of: red, green","tags":"This must have at most 3 items","size":"This must be at most 10","w":"This must be at least 0.5","m":"This must be at most 9.99"'
  Visit 'low' @("$site/colors?size=-6") '`size` must be at least -5'
  Visit 'number text' @("$site/colors?size=1e9") '`size` must be a whole number'
  Visit 'float text' @("$site/colors?w=nan") '400'
  Visit 'enum in path' @("$site/color/green") '"green"'
  Visit 'no such enum in path' @("$site/color/blue") '404'
  foreach ($email in 'a@b', 'a b@c.co', 'a@b..co', '@b.co', 'a@-b.co', 'a@b.co\r\nBcc:x@y.zz', 'a@b@c.co', '.a@b.co') { Json "email $email" '/save' "{`"title`":`"good`",`"email`":`"$email`"}" '"email":"This must be an email' }
  # Forms that come back
  $form = @('-H', 'accept: text/html', '-e', "$site/form?from=x", '-c', $jar, '-b', $jar)
  Visit 'form back' ($form + @('-d', 'title=<i>&email=wrong&password=hidden1&phone=', "$site/save")) '303[\s\S]*Location: /form\?from=x[\s\S]*Set-Cookie: asaan_form=[0-9a-f]{32}; Path=/; Max-Age=600; HttpOnly; SameSite=Lax' 'Secure'
  Visit 'form shows' @('-c', $jar, '-b', $jar, "$site/form") 'value="new"><b></b>|value="&lt;i&gt;"><b></b>[\s\S]*value="wrong"><b>This must be an email' 'hidden1'
  Visit 'only once' @('-b', $jar, "$site/form") 'value="new"><b></b>[\s\S]*value=""><b></b>' 'wrong'
  Visit 'field problem' ($form + @('-d', 'title=good&email=used@example.com', "$site/save")) '303'
  Visit 'field problem shows' @('-c', $jar, '-b', $jar, "$site/form") 'used@example.com"><b>This email is already used</b>[\s\S]*<i></i>'
  Visit 'whole problem' ($form + @('-d', 'title=nothing&email=a@b.co', "$site/save")) '303'
  Visit 'whole problem shows' @('-c', $jar, '-b', $jar, "$site/form") '<i>Not today</i>'
  Visit 'someone else' @('-H', 'cookie: asaan_form=00000000000000000000000000000000', "$site/form") '200 OK[\s\S]*value="new"'
  Visit 'field problem as json' @('-d', 'title=good&email=used@example.com', "$site/save") '400[\s\S]*\{"error":"This email is already used","fields":\{"email":"This email is already used"\}\}'
  Visit 'other page' @('-H', 'accept: text/html', '-e', "$site/plain", '-d', 'title=a&email=b', "$site/save") '400[\s\S]*>Bad Request</h1>'
  Visit 'referer elsewhere' @('-H', 'accept: text/html', '-e', 'http://bad.example/form', '-d', 'title=a&email=b', "$site/save") '400' 'Location'
  Visit 'referer trick' @('-H', 'accept: text/html', '-e', "http://localhost:$port.bad.example/form", '-d', 'title=a&email=b', "$site/save") '400' 'Location'
  Visit 'private problem' @('-d', 'title=private&email=a@b.co', "$site/save") '500' 'secret reason'
  Visit 'empty text' @('-d', 'title=   &email=a@b.co', "$site/save") '"title":"This is missing"'
  # Answers
  Visit 'status' @('-X', 'POST', "$site/made") '201 Created[\s\S]*X-Kind: test[\s\S]*"made"'
  Visit 'status of a problem' @("$site/gone") '410 Gone[\s\S]*This was removed'
  Visit 'status of a page' @("$site/quiet") '404 Not Found[\s\S]*Nothing here'
  Visit 'json' @("$site/test") 'application/json[\s\S]*\{"text":"hello (<|\\u003c)b(>|\\u003e)","count":5,"tags":\["a",2,null,true,\[\],\{\}\],"deep":\{"price":"?2.5"?,"who":\{"name":"Ali"\},"all":\[\{"name":"Sara"\}\],"map":\{"x":1\}\}\}' 'hidden'
  Visit 'json list' @("$site/json/list") '\[1,"two","two"\]'
  Visit 'json object' @("$site/json/one") '\{"name":"Ali"\}' 'hidden'
  Visit 'json null' @("$site/json/none") '\snull\s*$'
  Visit 'json text' @("$site/json/text") '"a \\"b\\""'
  Visit 'json with values' @("$site/json/some") '\{"some":4,"made some":"fine","maybe":null,"color":"red"\}'
  Visit 'json that fails' @("$site/json/some?on=true") '400[\s\S]*Not now' 'some'
  Visit 'empty answer' @("$site/status?code=202") '202 Accepted'
  Visit 'header' @("$site/head?value=good") 'X-Value: good[\s\S]*Cache-Control: max-age=60'
  Visit 'text' @("$site/text") "text/calendar; charset=utf-8[\s\S]*Hello <b>"
  Visit 'text is closed' @("$site/text") "default-src 'none'; sandbox"
  Visit 'csv' @("$site/csv") 'attachment; filename="notes.csv"[\s\S]*id,name,price,done\r\n1,"Ali, ""the"" best",2.5,true\r\n2,''=cmd\(\),,false\r\n3,\+92 300 123,1,false\r\n4,''-1\+A1,1,false'
  Visit 'csv name' @("$site/csv?name=../../a%22%3Bx%3D%22b.csv") 'filename="a__x__b.csv"; filename\*=UTF-8''''a%22%3Bx%3D%22b.csv'
  Visit 'health' @("$site/-health") '200 OK[\s\S]*ok\s*$'
  # Cookies
  Remove-Item $jar -ErrorAction SilentlyContinue
  Visit 'cookie set' @('-c', $jar, '-d', 'value=dark; blue', "$site/cookie") 'Set-Cookie: color=[\w-]+\.\d+\.[\w-]{43}; Path=/; Max-Age=2592000; HttpOnly; SameSite=Lax' 'Secure|Set-Cookie[\s\S]*Set-Cookie'
  $null = $last -match 'color=([^;]+);'; $cookie = $Matches[1]
  Visit 'cookie get' @('-b', $jar, "$site/cookie") '"dark; blue"'
  Visit 'cookie changed' @('-H', "cookie: color=x$cookie", "$site/cookie") 'null'
  Visit 'cookie longer life' @('-H', ('cookie: color=' + ($cookie -replace '\.\d+\.', '.9999999999.')), "$site/cookie") 'null'
  Visit 'cookie of another name' @('-H', "cookie: other=$cookie", "$site/cookie?name=other") 'null'
  Visit 'cookie without sign' @('-H', 'cookie: color=dark', "$site/cookie") 'null'
  foreach ($odd in '.', '..', '...', 'a.b.c', '.0.', ('A' * 5000 + '.0.' + 'A' * 43)) { Visit 'odd cookie' @('-H', "cookie: color=$odd", "$site/cookie") '200 OK[\s\S]*null' }
  Visit 'cookie on a real website' @('-H', 'host: shop.example.com', '-d', 'value=a', "$site/cookie") 'Secure; HttpOnly'
  Visit 'cookie like home' @('-H', 'host: 127.0.0.1.bad.com', '-d', 'value=a', "$site/cookie") 'Secure; HttpOnly'
  Visit 'cookie biggest' @('-d', ('value=' + 'a' * 2800), "$site/cookie") '204[\s\S]*Set-Cookie'
  Visit 'cookie remove' @('-X', 'DELETE', "$site/cookie") 'color=; Path=/; Max-Age=0'
  # The visitor. The test itself is the trusted proxy here.
  Visit 'address' @("$site/me") '"127.0.0.1 none"'
  Visit 'address from the proxy' @('-H', 'x-forwarded-for: 6.6.6.6, 9.8.7.6', '-H', 'x-test: a<b', "$site/me") '"9.8.7.6 a\\u003cb"'
  Visit 'wrong address from the proxy' @('-H', 'x-forwarded-for: 9.8.7.6, <script>', "$site/me") '"127.0.0.1 none"'
  # Limits
  for ($i = 1; $i -le 3; $i++) { Visit "limit $i" @('-H', 'x-forwarded-for: 5.5.5.5', "$site/limited") '200 OK' }
  Visit 'over the limit' @('-H', 'x-forwarded-for: 5.5.5.5', "$site/limited") '429 Too Many Requests[\s\S]*Retry-After: \d+[\s\S]*Try again in \d+ second'
  Visit 'another visitor' @('-H', 'x-forwarded-for: 5.5.5.6', "$site/limited") '200 OK'
  for ($i = 1; $i -le 3; $i++) { Visit "limit IPv6 $i" @('-H', "x-forwarded-for: 2001:db8:1:2::$i", "$site/limited") '200 OK' }
  Visit 'over the limit, IPv6' @('-H', 'x-forwarded-for: 2001:db8:1:2:ffff::9', "$site/limited") '429'
  # Other websites
  Visit 'other website, not allowed' @('-H', 'origin: https://shop.example.com', '-d', 'title=a', "$site/save") '403' 'Allow-Origin'
  Visit 'other website' @('-H', 'origin: https://shop.example.com', '-d', 'n=5', "$site/shop") '200 OK[\s\S]*Vary: Origin[\s\S]*Access-Control-Allow-Origin: https://shop.example.com'
  Visit 'other website, problem' @('-H', 'origin: https://shop.example.com', '-d', 'n=x', "$site/shop") '400[\s\S]*Access-Control-Allow-Origin: https://shop.example.com'
  Visit 'wrong website' @('-H', 'origin: https://bad.example.com', '-d', 'n=5', "$site/shop") '403' 'Allow-Origin'
  Visit 'part of a website' @('-H', 'origin: https://shop.example.com.bad.com', '-d', 'n=5', "$site/shop") '403' 'Allow-Origin'
  Visit 'any website without cookies' @('-H', 'origin: https://x.example', '-H', "cookie: color=$cookie", '-d', 'n=5', "$site/any") '200 OK[\s\S]*Access-Control-Allow-Origin: \*[\s\S]*"5 null"' 'Credentials'
  Visit 'question' @('-X', 'OPTIONS', '-H', 'origin: https://shop.example.com', '-H', 'access-control-request-method: POST', "$site/shop") '204[\s\S]*Allow-Methods: POST'
  Visit 'question, wrong website' @('-X', 'OPTIONS', '-H', 'origin: https://bad.example', '-H', 'access-control-request-method: POST', "$site/shop") '403' 'Allow-Origin'
  Visit 'question, closed address' @('-X', 'OPTIONS', '-H', 'origin: https://x.example', '-H', 'access-control-request-method: POST', "$site/save") '403' 'Allow-Origin'
  # Broken and hostile requests, byte by byte
  $h = "Host: localhost`r`n"
  Raw 'two lengths' "POST /pay HTTP/1.1`r`n${h}Content-Length: 5`r`nContent-Length: 6`r`n`r`npay=c" '400 Bad Request'
  Raw 'length and chunks' "POST /pay HTTP/1.1`r`n${h}Content-Length: 5`r`nTransfer-Encoding: chunked`r`n`r`n0`r`n`r`n" '400 Bad Request'
  Raw 'too big' "POST /pay HTTP/1.1`r`n${h}Content-Length: 99999999`r`n`r`n" '413'
  Raw 'broken letters' "POST /save HTTP/1.1`r`n${h}Content-Type: application/x-www-form-urlencoded`r`nContent-Length: 7`r`n`r`na=%FF%F" '400'
  Raw 'raw broken letters' "POST /save HTTP/1.1`r`n${h}Content-Type: application/json`r`nContent-Length: 9`r`n`r`n{`"a`":`"$([char]0xFF)`"}" '400'
  Raw 'two requests' "GET /me HTTP/1.1`r`n$h`r`nGET /-health HTTP/1.1`r`n${h}Connection: close`r`n`r`n" '127.0.0.1 none[\s\S]*HTTP/1.1 200 OK[\s\S]*ok$'
  Raw 'broken header text' "GET /me HTTP/1.1`r`n${h}X-Test: $([char]0xFF)`r`n`r`n" '200 OK[\s\S]*none'
  Raw 'null letter' "GET /me HTTP/1.1`r`n${h}X-Test: a$([char]0)b`r`n`r`n" '400'
  Raw 'very many inputs' ("GET /colors?" + 'tags=a&' * 1100 + " HTTP/1.1`r`n$h`r`n") '400|414|431'
  Raw 'half a request' "POST /save HTTP/1.1`r`n${h}Content-Le" '^$|408|400'
}
Stop-Site
Check 'memory' ($server.ExitCode -eq 0 -and $log -notmatch 'memory') $log
Check 'log' ($log -match '\d\d:\d\d:\d\d 9\.8\.7\.6 GET /me 200 \d+ ms' -and $log -notmatch 'GET /colors\?') $log
# Mistakes of the program end only that visit. What it was using is not freed, so this is a run of its own.
Start-Site
if (-not $server.HasExited) {
  Visit 'wrong status' @("$site/status?code=99") '500'
  Visit 'status 302' @("$site/status?code=302") '500'
  Visit 'header in a page, and the tag' @("$site/plain") 'X-Page: yes[\s\S]*Vary: Accept[\s\S]*<header>LogoMenu</header>' 'Logo: Menu'
  Visit 'second header' @("$site/head?value=a%0d%0aSet-Cookie:%20x=1") '500' 'x=1|max-age=60|X-Value|Set-Cookie'
  Visit 'second header, one letter' @("$site/head?value=a%0aX:1") '500' 'X-Value'
  Visit 'text as html' @('-G', '--data-urlencode', 'type=text/HTML', "$site/text") '500' 'Hello'
  Visit 'type with a line' @("$site/text?type=text/x%0d%0aA:b") '500' 'Hello'
  Visit 'cookie name' @('-d', 'value=a', '--data-urlencode', 'name=a=b;', "$site/cookie") '500' 'Set-Cookie'
  Visit 'cookie name of asaan' @('-d', 'value=a&name=Asaan_form', "$site/cookie") '500' 'Set-Cookie'
  Visit 'cookie too big' @('-d', ('value=' + 'a' * 2900), "$site/cookie") '500' 'Set-Cookie'
  Visit 'stopped' @("$site/stop?n=0") '500[\s\S]*number of this problem'
  Visit 'still running' @("$site/stop?n=2") '200 OK[\s\S]*1'
}
Stop-Site
# Files, live messages and timed jobs
$dir = "$PWD\build\server-test"
$png = [byte[]](0x89, 0x50, 0x4E, 0x47, 13, 10, 0x1A, 10) + (0..255 | ForEach-Object { [byte]$_ })
[IO.File]::WriteAllBytes("$dir\a.png", $png)
[IO.File]::WriteAllText("$dir\fake.png", '<script>alert(1)</script>')
[IO.File]::WriteAllText("$dir\page.html", '<script>alert(1)</script>')
[IO.File]::WriteAllText("$dir\empty.png", '')
[IO.File]::WriteAllBytes("$dir\big.png", $png + (New-Object byte[] 110000))
[IO.File]::WriteAllBytes("$dir\huge.png", $png + (New-Object byte[] 9000000))
$t = 'build/server-test'
$env:DATABASE_URL = 'sqlite:build/server-test/files.db'
Start-Site 'files.an'
if (-not $server.HasExited) {
  Visit 'upload' @('-F', 'title=ab', '-F', "photo=@$t/a.png;filename=../../C:\x\me.PNG", '-F', "more=@$t/page.html", "$site/photo") 'me\.PNG\|264\|[0-9a-f]{24}\.png,[0-9a-f]{24}\.html'
  $null = $last -match '\|([0-9a-f]{24}\.png),([0-9a-f]{24}\.html)'; $saved = $Matches[1]; $html = $Matches[2]
  Check 'saved bytes' ((Test-Path "$dir\files\$saved") -and [Convert]::ToBase64String([IO.File]::ReadAllBytes("$dir\files\$saved")) -eq [Convert]::ToBase64String($png)) $last
  Copy-Item "$dir\huge.png" "$dir\files\huge.png"; Copy-Item "$dir\page.html" "$dir\files\page.html"; [IO.File]::WriteAllText("$dir\files\.env", 'SECRET=1')
  Visit 'wrong kind' @('-F', 'title=ab', '-F', "photo=@$t/page.html", "$site/photo") '400[\s\S]*"photo":"This must be one of these files: .jpg .png"'
  Visit 'not a real one' @('-F', 'title=ab', '-F', "photo=@$t/fake.png", "$site/photo") 'is not a real .png file'
  Visit 'too big' @('-F', 'title=ab', '-F', "photo=@$t/big.png", "$site/photo") 'is too big. It can be at most 100 KB'
  Visit 'far too big' @('-F', 'title=ab', '-F', "photo=@$t/huge.png", "$site/photo") '413'
  Visit 'empty file' @('-F', 'title=ab', '-F', "photo=@$t/empty.png", "$site/photo") 'is an empty file'
  Visit 'too many' @('-F', 'title=ab', '-F', "photo=@$t/a.png", '-F', "more=@$t/a.png", '-F', "more=@$t/a.png", '-F', "more=@$t/a.png", "$site/photo") '`more` must have at most 2 items'
  Visit 'all mistakes' @('-F', 'title=a', "$site/photo") '"title":"This must have at least 2 letters","photo":"This is missing"'
  Visit 'file as a normal form' @('-d', 'title=ab&photo=x', "$site/photo") '`photo` is missing'
  Visit 'file in json' @('-H', 'content-type: application/json', '-d', '{\"title\":\"ab\",\"photo\":\"x\"}', "$site/photo") 'must be sent as a form'
  Visit 'no file' @('-F', 'x=1', "$site/maybe") '\{"photo":null,"none":true\}'
  Visit 'file as json' @('-F', "photo=@$t/a.png", "$site/maybe") '\{"photo":\{"name":"a.png","size":264\},"none":false\}'
  Visit 'mistake in the form' @('-H', 'accept: text/html', '-e', "$site/upload", '-c', "$t/f.txt", '-F', 'title=ab', "$site/photo") '303[\s\S]*Location: /upload'
  Visit 'mistake shows' @('-b', "$t/f.txt", "$site/upload") '<b>This is missing</b>'
  Visit 'other website' @('-H', 'origin: https://bad.example', '-F', 'title=ab', '-F', "photo=@$t/a.png", "$site/photo") '403'
  $h = "POST /photo HTTP/1.1`r`nHost: localhost`r`nConnection: close`r`nContent-Type: multipart/form-data"
  Raw 'no boundary' "$h`r`nContent-Length: 3`r`n`r`nabc" '400'
  Raw 'no end' "$h; boundary=x`r`nContent-Length: 70`r`n`r`n--x`r`nContent-Disposition: form-data; name=`"title`"`r`n`r`nab`r`n--x`r`n12345678" '400'
  $part = "--x`r`nContent-Disposition: form-data; name=`"photo`"; filename=`"con.png`"`r`n`r`nabcdefg`r`n--x--`r`n"
  Raw 'device name' "$h; boundary=x`r`nContent-Length: $($part.Length)`r`n`r`n$part" 'is not a real'
  # Files as an answer
  Visit 'file' @("$site/files/$saved") '200 OK[\s\S]*Content-Type: image/png' 'Content-Disposition'
  & curl.exe -s -o "$dir\back.png" "$site/files/$saved"
  Check 'same bytes' ([Convert]::ToBase64String([IO.File]::ReadAllBytes("$dir\back.png")) -eq [Convert]::ToBase64String($png)) ''
  & curl.exe -s -o "$dir\back.png" "$site/files/huge.png"
  Check 'big file' ((Get-FileHash "$dir\back.png").Hash -eq (Get-FileHash "$dir\huge.png").Hash) ''
  Visit 'html is saved, not opened' @("$site/files/page.html") 'Content-Disposition: attachment[\s\S]*sandbox'
  Visit 'file with a name' @("$site/save/$saved") 'attachment; filename="my _file_.bin"'
  foreach ($path in 'no.png', '..%2Fa.png', '..%5Ca.png', '.env', '%2Eenv', 'more', 'con', 'page.html%00.png', 'page.html::$DATA', 'C:%5CWindows%5Cwin.ini', '%5C%5Clocalhost%5Cc$') {
    Visit "no file $path" @("$site/files/$path") '40[04]' 'SECRET|alert|\[fonts\]|Content-Disposition'
  }
  # What a table does not take is a mistake of the visitor
  Json 'too long for the table' '/member' '{"email":"a@b.co","nickName":"abcdef","town":"abcdefg"}' '400[\s\S]*\{"error":"`nickName` must have at most 5 letters. `city` must have at most 5 letters","fields":\{"nickName":"This must have at most 5 letters"\}\}' 'went wrong'
  Json 'fits' '/member' '{"email":"a@b.co","nickName":"\u0633\u0634\u0635\u0636\u0637","town":"abc"}' '204'
  Json 'two unique ones' '/member' '{"email":"a@b.co","nickName":"b","town":"abc"}' '400[\s\S]*"error":"One of these is already used: `email`, `nickName`"'
  Json 'new tag' '/tag' '{"name":"one"}' '204'
  Json 'used tag' '/tag' '{"name":"one"}' '400[\s\S]*"error":"`name` is already used","fields":\{"name":"This is already used"\}'
  Json 'caught' '/tag/caught' '{"name":"one"}' '200[\s\S]*duplicate: `name` is already used'
  Json 'caught, too long' '/tag/caught' '{"name":"longer"}' '200[\s\S]*refused: `name` must have at most 5 letters'
  Json 'zero letter' '/tag' '{"name":"a\u0000"}' '400[\s\S]*`name` has a character that cannot be saved'
  Visit 'a mistake of the program' @("$site/tag/own") '500' 'at most'
  $tags = "$dir\tags.txt"
  Visit 'form with a used tag' @('-L', '-H', 'Accept: text/html', '-c', $tags, '-b', $tags, '-e', "$site/tags", '-H', "Origin: $site", '-d', 'name=one', "$site/tag") '303[\s\S]*200 OK[\s\S]*value="one"><b>This is already used'
  # Live messages: two listeners in one room, one in another
  $ears = foreach ($n in 1, 2, 3) { Start-Process curl.exe "-s -N --max-time 6 $site/news/$(if ($n -eq 3) { 'b' } else { 'a' })" -PassThru -NoNewWindow -RedirectStandardOutput "$dir\ear$n.txt" }
  Start-Sleep 1
  Visit 'send' @('--data-urlencode', "text=one`ntwo`r`ndata: x`n`nevent: y", "$site/news/a") '204'
  Visit 'send to nobody' @('-d', 'text=x', "$site/news/empty") '204'
  Visit 'others go on' @("$site/files/$saved") '200 OK'
  $ears | Wait-Process -Timeout 15
  foreach ($n in 1, 2) { $text = [IO.File]::ReadAllText("$dir\ear$n.txt"); Check "ear $n" ($text -ceq ": hello`n`ndata: one`ndata: two`ndata: data: x`ndata: `ndata: event: y`n`n") $text }
  Check 'other room' ([IO.File]::ReadAllText("$dir\ear3.txt") -ceq ": hello`n`n") ''
  $text = (& curl.exe -s -N --max-time 4 "$site/news/clock" | Out-String)
  Check 'every second' (([regex]::Matches($text, 'data: tick')).Count -in 2..5) $text
  # Stops at once, also with an open connection
  $ear = Start-Process curl.exe "-s -N --max-time 30 $site/news/a" -PassThru -NoNewWindow -RedirectStandardOutput "$dir\ear4.txt"
  Start-Sleep 1
}
$watch = [Diagnostics.Stopwatch]::StartNew()
Stop-Site
Check 'stops soon' ($watch.ElapsedMilliseconds -lt 5000) "$($watch.ElapsedMilliseconds) ms"
Check 'timed mistakes' ($log -match 'Error in `every`: not this time\s+in .*files.an, line 22' -and $log -match 'Error in `every`: .*\s+in .*files.an, line 26') $log
Check 'no leaks' ($server.ExitCode -eq 0 -and $log -notmatch 'memory') $log
# With own error pages and a layout: a browser gets the page, a program gets JSON
Start-Site 'pages.an'
if (-not $server.HasExited) {
  $html = @('-H', 'Accept: text/html'); $own = 'text/html[\s\S]*My site: '; $json = 'application/json[\s\S]*\{"error":"'
  Visit 'own 400' ($html + @('-d', 'n=9', "$site/save")) "400 Bad[\s\S]*$own[\s\S]*Please check[\s\S]*must be at most 5"
  Visit 'json 400' @('-d', 'n=9', "$site/save") "400 Bad[\s\S]*$json``n`` must be at most 5`",`"fields`":\{`"n`":`"This must be at most 5" 'My site'
  Json 'own 400 after json' '/save' '{"no":1}' "400 Bad[\s\S]*$json``no`` is not an input" 'My site'
  Visit 'own 400 for json in a browser' ($html + @('-H', 'content-type: application/json', '-d', '{\"no\":1}', "$site/save")) "400 Bad[\s\S]*$own[\s\S]*Please check[\s\S]*is not an input"
  Visit 'back to the form' ($html + @('-L', '-c', $jar, '-b', $jar, '-e', "$site/form", '-d', 'n=9', "$site/save")) '303[\s\S]*200 OK[\s\S]*My site: [\s\S]*value="9"><b>This must be at most 5' 'Please check|ETag'
  Visit 'own 404' ($html + "$site/no") "404 Not[\s\S]*$own[\s\S]*Nothing here"
  Visit 'json 404' @("$site/no") "404 Not[\s\S]*$json" 'My site'
  Visit 'own 500' ($html + "$site/broken?n=1") "500 [\s\S]*$own[\s\S]*Our mistake[\s\S]*The number of this problem" 'secret detail'
  Visit 'json 500' @("$site/broken?n=1") "500 [\s\S]*$json[\s\S]*The number of this problem" 'secret detail|My site'
  Visit 'own 500 after a stop' ($html + "$site/stops?n=0") "500 [\s\S]*$own[\s\S]*Our mistake"
  Visit 'json 500 after a stop' @("$site/stops?n=0") "500 [\s\S]*$json" 'My site'
  Visit 'first' @("$site/once") '200 OK'
  Visit 'json 429' @("$site/once") "429 [\s\S]*Retry-After[\s\S]*$json" 'My site'
  Visit '429 page' ($html + "$site/once") "429 [\s\S]*Retry-After[\s\S]*$own[\s\S]*Too many requests"
}
Stop-Site
Check 'no leaks with own pages' ($server.ExitCode -eq 0 -and $log -notmatch 'memory') $log
Check 'log once' (([regex]::Matches($log, 'GET /stops 500')).Count -eq 2) $log
# The examples of the docs. A `goTo("/")` or a class of another example does not matter for the check.
$n = 0
foreach ($m in [regex]::Matches([IO.File]::ReadAllText("$PWD\docs\server.md"), '(?s)```js\r?\n(.*?)```')) {
  $n++
  $code = $m.Groups[1].Value
  if ($code -notmatch '(?m)^(page|api) ') { $code += "`npage `"/`" () allow public { }`n" }
  [IO.File]::WriteAllText("$dir\doc$n.an", $code)
  $text = (cmd /c "build\asaan.exe check build\server-test\doc$n.an 2>&1" | Out-String)
  Check "example $n of the docs" ($LASTEXITCODE -eq 0) $text
}
$env:SECRET_KEY = 'short'
$text = (cmd /c "build\asaan.exe run tests\server\server.an 2>&1" | Out-String)
Check 'short key' ($text -match 'SECRET_KEY is too short') $text
Remove-Item env:ASAAN_CHECK_MEMORY, env:DATABASE_URL, env:PORT, env:SECRET_KEY, env:TRUSTED_PROXY, env:LOG_REQUESTS
"server: $script:count checks, $script:bad failed"
exit [int]($script:bad -gt 0)
