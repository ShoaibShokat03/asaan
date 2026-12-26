# Builds websites with logins and attacks them, as a thief, a stranger, another user and another website would.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
Remove-Item build\login -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force build\login | Out-Null
$script:bad = 0; $script:count = 0
$port = Get-Random -Minimum 21000 -Maximum 40000; $site = "http://localhost:$port"
function Check([string]$name, [bool]$ok, [string]$text) {
  $script:count++
  if (-not $ok) { "FAIL login: $name"; $text; $script:bad++ }
}
# $who is a browser with its own cookies. A form of this site always sends its Origin.
function Get-Answer([string]$who, [string[]]$arguments) { (& curl.exe -s -i --max-time 30 -b "build\login\$who.txt" -c "build\login\$who.txt" @arguments | Out-String) }
function Visit([string]$name, [string]$who, [string[]]$arguments, [string]$want, [string]$never) {
  $text = Get-Answer $who $arguments
  Check $name ($text -match $want -and -not ($never -and $text -match $never)) $text
}
function Post([string]$path, [string[]]$fields) { @('-H', "Origin: $site") + @($fields | ForEach-Object { '--data-urlencode'; $_ }) + "$site$path" }
function Get-Cookie([string]$who) { (Get-Content "build\login\$who.txt" | Where-Object { $_ -match '__Host-asaan-session\t(\S+)' } | ForEach-Object { $Matches[1] }) }
function Start-Site([string]$file, [string]$name) {
  $env:DATABASE_URL = if ($env:ASAAN_TEST_SERVER) { "$env:ASAAN_TEST_SERVER/login_$name" } else { "sqlite:build/login/$name.db" }
  $script:server = Start-Process build\asaan.exe "run $file" -PassThru -NoNewWindow -RedirectStandardOutput "build\login\$name.out" -RedirectStandardError "build\login\$name.err"
  $null = $server.Handle
  for ($i = 0; $i -lt 300 -and -not $server.HasExited -and -not (Select-String -Quiet 'ready' "build\login\$name.out"); $i++) { Start-Sleep -Milliseconds 100 }
  Check "start $name" (-not $server.HasExited) (Get-Content "build\login\$name.err" -Raw)
}
function Stop-Site([string]$name) {
  & curl.exe -s --max-time 10 "$site/-stop" | Out-Null
  if (-not $server.WaitForExit(10000)) { & taskkill.exe /t /f /pid $server.Id | Out-Null; Check "stop $name" $false }
  $log = [IO.File]::ReadAllText("$PWD\build\login\$name.err")
  Check "memory and log $name" ($server.ExitCode -eq 0 -and $log -eq '') $log
}
$env:PORT = "$port"; $env:ASAAN_CHECK_MEMORY = '1'; $env:DATABASE_URL = if ($env:ASAAN_TEST_SERVER) { "$env:ASAAN_TEST_SERVER/login_test" } else { 'sqlite:build/login/test.db' }
$text = (cmd /c "build\asaan.exe test tests\login\site.an 2>&1" | Out-String)
Check 'asaan test' ($LASTEXITCODE -eq 0 -and $text -match '1 passed, 0 failed') $text
$text = (cmd /c "build\asaan.exe test tests\login\docs.an 2>&1" | Out-String)
Check 'examples of the docs' ($LASTEXITCODE -eq 0) $text

Start-Site 'tests\login\site.an' 'site'
if (-not $server.HasExited) {
  $pw = 'password=correct horse 9'
  # Signed out: a page leads to the login page, an api answers 401.
  Visit 'page signed out' ali @("$site/secret/5?tab=a%20b") '303[\s\S]*__Host-asaan-next=\S+; Path=/; Max-Age=600; Secure; HttpOnly; SameSite=Lax[\s\S]*Location: /login' 'Secret'
  Visit 'role page signed out' none @("$site/admin") '303[\s\S]*Location: /login' 'Admin'
  Visit 'api signed out' none @("$site/api/me") '401[\s\S]*\{"error":"Please sign in first"\}'
  Visit 'role api signed out' none @("$site/api/admin") '401'
  Visit 'post signed out' none (Post '/api/notes' 'text=x') '401'
  Visit 'public page' none @("$site/") 'Hello stranger'
  # Accounts
  Visit 'short password' ali (Post '/signup' 'email=ali@x.pk', 'password=abc') '400[\s\S]*at least 8' 'Set-Cookie'
  Visit 'easy password' ali (Post '/signup' 'email=ali@x.pk', 'password=password1') '400[\s\S]*easy' 'Set-Cookie'
  Visit 'sign up' sara (Post '/signup' 'email=sara@x.pk', $pw) '__Host-asaan-session=[\w-]{43}; Path=/; Max-Age=\d+; Secure; HttpOnly; SameSite=Lax'
  Visit 'sign up ali' other (Post '/signup' 'email=ali@x.pk', $pw) '204'
  Visit 'sign up admin' boss (Post '/signup' 'email=boss@x.pk', $pw, 'role=admin') '204'
  Visit 'wrong password' ali (Post '/login' 'email=ali@x.pk', 'password=wrong') '400[\s\S]*Wrong email or password' 'asaan-session'
  Visit 'no such account' ali (Post '/login' 'email=nobody@x.pk', $pw) '400[\s\S]*Wrong email or password' 'asaan-session'
  Visit 'sign in and come back' ali (Post '/login' 'email=ali@x.pk', $pw) '303[\s\S]*Location: /secret/5\?tab=a%20b'
  Visit 'the page' ali @("$site/secret/5?tab=a%20b") '200 OK[\s\S]*Cache-Control: no-store[\s\S]*Secret 5 a b for ali@x.pk'
  Visit 'public page knows' ali @("$site/") 'Hello ali@x.pk'
  Visit 'next time normal' ali (Post '/login' 'email=ali@x.pk', $pw) '303[\s\S]*Location: /\r'
  Visit 'secret is not sent' ali @("$site/api/me") '\{"id":2,"email":"ali@x.pk","role":"user"\}' 'scrypt|pin|1234|asswordHash'
  Visit 'secret is not in json' ali @("$site/api/mixed") '\{"who":\{"id":2,"email":"ali@x.pk","role":"user"\},"all":\[\{"id":2,"email":"ali@x.pk","role":"user"\},1\]\}' 'scrypt|pin|1234|asswordHash'
  Visit 'secret is not in a table' ali @("$site/api/table") 'id,email,role\s+2,ali@x.pk,user' 'scrypt|pin|1234|asswordHash'
  Visit 'json signed out' none @("$site/api/mixed") '401' '@x.pk'
  Visit 'table signed out' none @("$site/api/table") '401' '@x.pk|attachment'
  Visit 'upload signed out' none @('-H', "Origin: $site", '-F', 'file=@build/login/ali.txt', "$site/api/file") '401'
  Visit 'upload' ali @('-H', "Origin: $site", '-F', 'file=@build/login/none.txt', "$site/api/file") '200 OK[\s\S]*"[0-9a-f]{24}\.txt"'
  $file = (Get-ChildItem build\login\files | Select-Object -First 1).Name
  Visit 'file signed out' none @("$site/api/file/$file") '401' 'attachment|Netscape'
  Visit 'file' ali @("$site/api/file/$file") '200 OK'
  Visit 'live signed out' none @("$site/api/live") '401' 'event-stream'
  $ear = Start-Process curl.exe "-s -N --max-time 4 -b build\login\ali.txt $site/api/live" -PassThru -NoNewWindow -RedirectStandardOutput build\login\ear.txt
  Start-Sleep 1
  Visit 'live' ali @('-X', 'POST', '-H', "Origin: $site", "$site/api/live") '204'
  $ear | Wait-Process -Timeout 15
  $text = [IO.File]::ReadAllText("$PWD\build\login\ear.txt")
  Check 'live message without secrets' ($text -match 'data: \{"id":2,"email":"ali@x.pk","role":"user"\}' -and $text -notmatch 'scrypt|pin|asswordHash') $text
  Visit 'limit signed out' none @("$site/api/quick") '401' 'quick'
  Visit 'limit signed in' ali @("$site/api/quick") '200 OK[\s\S]*quick'
  Visit 'over the limit' ali @("$site/api/quick") '429'
  # Open redirect: a planted cookie can only lead to a page of this site.
  foreach ($to in 'https://bad.example/', '//bad.example', '/\bad.example', "/x`r`nSet-Cookie: a=b", 'javascript:alert(1)', '') {
    $planted = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($to)).TrimEnd('=').Replace('+', '-').Replace('/', '_')
    Visit "redirect $to" none$script:count (@('-H', "Cookie: __Host-asaan-next=$planted") + (Post '/login' 'email=sara@x.pk', $pw)) '303[\s\S]*Location: /\r' 'bad.example|a=b|javascript'
  }
  # Roles
  Visit 'wrong role page' ali @("$site/admin") '403[\s\S]*cannot use this' 'Admin ali'
  Visit 'wrong role api' ali @("$site/api/admin") '403' 'yes'
  Visit 'right role' boss @("$site/admin") 'Admin boss@x.pk'
  Visit 'right role api' boss @("$site/api/admin") '"yes"'
  # Rows of others
  Visit 'note of ali' ali (Post '/api/notes' 'text=mine') '200 OK[\s\S]*1'
  Visit 'owner cannot be chosen' sara (Post '/api/notes' 'text=hers', 'userId=2', 'user=2') '200 OK[\s\S]*2'
  Visit 'own rows' ali @("$site/api/notes") '\["ali@x.pk:mine"\]'
  Visit 'own rows of sara' sara @("$site/api/notes") '\["sara@x.pk:hers"\]'
  Visit 'row of someone else' sara @("$site/api/notes/1") '200 OK[\s\S]*null' 'mine'
  Visit 'own row' ali @("$site/api/notes/1") 'mine'
  Visit 'all rows for the admin' boss @("$site/api/all") '200 OK[\s\S]*2'
  # Forged, changed and stolen cookies
  $cookie = Get-Cookie ali
  Check 'has a cookie' ($cookie.Length -eq 43) $cookie
  $forged = $(if ($cookie[5] -ceq 'A') { 'B' } else { 'A' })
  foreach ($c in $cookie.Remove(5, 1).Insert(5, $forged), ('A' * 43), '', "$cookie$cookie", "' or 1=1 --", '2') {
    Visit "forged cookie $c" thief @('-H', "Cookie: __Host-asaan-session=$c", "$site/api/me") '401'
  }
  Visit 'cookie under another name' thief @('-H', "Cookie: asaan-session=$cookie", "$site/api/me") '401'
  # Fixed session: a cookie that someone else planted is never used for the new session.
  Visit 'fixed session' victim (@('-H', "Cookie: __Host-asaan-session=$('Q' * 43)") + (Post '/login' 'email=sara@x.pk', $pw)) '__Host-asaan-session=[\w-]{43}' "asaan-session=$('Q' * 43)"
  Visit 'planted cookie stays useless' thief @('-H', "Cookie: __Host-asaan-session=$('Q' * 43)", "$site/api/me") '401'
  # Other websites
  $mine = '-H', "Cookie: __Host-asaan-session=$cookie"
  Visit 'form on another website' thief (@($mine) + '-H', 'Origin: https://bad.example', '-d', 'text=x', "$site/api/notes") '403'
  Visit 'form without origin' thief (@($mine) + '-H', 'Origin: null', '-d', 'text=x', "$site/api/notes") '403'
  Visit 'cross-site by the browser' thief (@($mine) + '-H', 'Sec-Fetch-Site: cross-site', '-d', 'text=x', "$site/api/notes") '403'
  Visit 'nearby website' thief (@($mine) + '-H', 'Sec-Fetch-Site: same-site', '-d', 'text=x', "$site/api/notes") '403'
  Visit 'says nothing' thief (@($mine) + '-d', 'text=x', "$site/api/notes") '403'
  Visit 'login by another website' thief @('-H', 'Origin: https://bad.example', '-d', "email=sara@x.pk&$pw", "$site/login") '403' 'asaan-session'
  Visit 'nothing was added' ali @("$site/api/notes") '\["ali@x.pk:mine"\]'
  # Signing out ends the session itself, also for a copy of the cookie.
  Visit 'copy works before' thief (@($mine) + "$site/api/me") 'ali@x.pk'
  Visit 'sign out' ali (Post '/logout' 'all=false') '__Host-asaan-session=; Path=/; Max-Age=0'
  Visit 'copy is dead' thief (@($mine) + "$site/api/me") '401'
  # A new password ends the other sessions, and keeps this browser signed in.
  $null = Get-Answer ali (Post '/login' 'email=ali@x.pk', $pw)
  Visit 'other browser of ali' other @("$site/api/me") 'ali@x.pk'
  Visit 'new password' ali (Post '/api/password' 'password=better horse 10') '204'
  Visit 'this browser stays' ali @("$site/api/me") 'ali@x.pk'
  Visit 'other browser is out' other @("$site/api/me") '401'
  Visit 'old password' other (Post '/login' 'email=ali@x.pk', $pw) '400'
  Visit 'sign in elsewhere' other (Post '/login' 'email=ali@x.pk', 'password=better horse 10') '303'
  Visit 'sign out everywhere' ali (Post '/logout' 'all=true') '204'
  Visit 'everywhere' other @("$site/api/me") '401'
  # A forgotten password
  $code = ((Get-Answer none (Post '/forgot' 'email=sara@x.pk')) -split '"')[1]
  Check 'code' ($code.Length -eq 64) $code
  Visit 'changed code' thief (Post '/reset' "code=B$($code.Substring(1))", 'password=stolen horse 1') '400'
  Visit 'id of someone else' thief (Post '/reset' "code=AwAAAAAA$($code.Substring(8))", 'password=stolen horse 1') '400'
  Visit 'reset' new (Post '/reset' "code=$code", 'password=third horse 11') '204'
  Visit 'signed in after it' new @("$site/api/me") 'sara@x.pk'
  Visit 'old session is out' sara @("$site/api/me") '401'
  Visit 'code works once' thief (Post '/reset' "code=$code", 'password=stolen horse 1') '400[\s\S]*too old'
  # An account that is gone
  Visit 'remove account' new (Post '/remove' 'a=1') '204'
  Visit 'removed account' new @("$site/api/me") '401'
  # Guessing
  $tries = 1..12 | ForEach-Object { Get-Answer guess (Post '/login' 'email=boss@x.pk', "password=guess number $_") }
  Check 'guessing is stopped' ($tries[0] -match 'Wrong email' -and $tries[11] -match 'Too many tries') $tries[11]
  Visit 'right password is also stopped' guess (Post '/login' 'email=boss@x.pk', $pw) 'Too many tries' 'asaan-session'
  Visit 'also with other letters' guess (Post '/login' 'email= BOSS@x.pk', $pw) 'Too many tries'
  Visit 'other accounts still work' ali (Post '/login' 'email=ali@x.pk', 'password=better horse 10') '303'
  Visit 'boss is still signed in' boss @("$site/api/me") 'boss@x.pk'
  Stop-Site 'site'
  if (-not $env:ASAAN_TEST_SERVER) {
    $db = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes("$PWD\build\login\site.db"))
    Check 'no password or cookie in the database' (-not ($db.Contains('horse') -or $db.Contains((Get-Cookie boss)))) ''
  }
}

$env:ADMIN = 'ali@x.pk'
Start-Site 'samples\12-private-notes.an' 'sample'
if (-not $server.HasExited) {
  $pw = 'password=correct horse 9'
  Visit 'sample signed out' s1 @("$site/") '303[\s\S]*Location: /login'
  Visit 'sample login page' s1 @("$site/login") '200 OK[\s\S]*action="/signup"'
  Visit 'sample sign up' s1 (Post '/signup' 'email= Ali@x.pk', $pw) '303[\s\S]*Location: /\r'
  Visit 'sample again' s2 (Post '/signup' 'email=ali@x.pk', $pw) '400[\s\S]*already has an account' 'asaan-session'
  Visit 'sample second' s2 (Post '/signup' 'email=sara@x.pk', $pw) '303'
  Visit 'sample note' s1 (Post '/notes' 'text=<b>private') '303'
  Visit 'sample page' s1 @("$site/") 'Notes of ali@x.pk[\s\S]*&lt;b&gt;private' '<b>private'
  Visit 'sample other' s2 @("$site/") 'Notes of sara@x.pk' 'private'
  $null = Get-Answer s2 (Post '/notes/1/delete' 'a=1')
  Visit 'sample delete of others' s1 @("$site/") 'private'
  $null = Get-Answer s1 (Post '/notes/1/delete' 'a=1')
  Visit 'sample own delete' s1 @("$site/") 'Notes of ali' 'private'
  Visit 'sample not admin' s1 @("$site/admin") '403'
  Stop-Site 'sample'
  Start-Site 'samples\12-private-notes.an' 'sample'
  Visit 'sample still signed in, now admin' s1 @("$site/admin") '200 OK[\s\S]*ali@x.pk \(admin\)[\s\S]*sara@x.pk \(user\)'
  Visit 'sample not admin sara' s2 @("$site/admin") '403'
  Visit 'sample sign out' s1 (Post '/logout' 'a=1') '303[\s\S]*Location: /login'
  Visit 'sample out' s1 @("$site/") '303[\s\S]*Location: /login'
  Stop-Site 'sample'
}
Remove-Item env:ASAAN_CHECK_MEMORY, env:PORT, env:DATABASE_URL, env:ADMIN
"login: $script:count checks, $script:bad failed"
exit [int]($script:bad -gt 0)
