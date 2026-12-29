# Builds pages with every part of the screen, visits them, and checks the HTML, the CSS and the memory.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
$folder = 'build\look'
Remove-Item $folder -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $folder | Out-Null
$script:bad = 0; $script:count = 0
$port = Get-Random -Minimum 21000 -Maximum 40000; $site = "http://localhost:$port"
function Check([string]$name, [bool]$ok, [string]$text) {
  $script:count++
  if (-not $ok) { "FAIL look: $name"; $text; $script:bad++ }
}
function Get-Page([string[]]$arguments) {
  & curl.exe -s -i --max-time 10 -o "$folder\page.txt" @arguments
  [IO.File]::ReadAllText("$PWD\$folder\page.txt")
}
function Has([string]$name, [string]$page, [string]$want) { Check $name $page.Contains($want) "wanted: $want" }
$env:PORT = "$port"; $env:ASAAN_CHECK_MEMORY = '1'
$server = Start-Process build\asaan.exe 'run tests\look\look.an' -PassThru -NoNewWindow -RedirectStandardOutput "$folder\out.txt" -RedirectStandardError "$folder\err.txt"
$null = $server.Handle
for ($i = 0; $i -lt 300 -and -not $server.HasExited -and -not (Select-String -Quiet 'ready' "$folder\out.txt"); $i++) { Start-Sleep -Milliseconds 100 }
Check 'start' (-not $server.HasExited) "$(Get-Content "$folder\err.txt" -Raw)"
if (-not $server.HasExited) {
  $p = Get-Page @("$site/")
  Has 'page' $p '200 OK'
  Has 'title' $p '<title>Hello ok</title>'
  Has 'menu' $p '<header class="an-menu"><a class="an-brand" href="ok">ok</a><button class="an-button an-menu-button" type="button" popovertarget="an1" aria-label="Menu">'
  Has 'this page' $p '<a class="an-link" href="/" aria-current="page">Home</a>'
  Has 'main link' $p '<a class="an-link an-button an-main" href="ok">ok</a>'
  Has 'hero' $p '<img class="an-image" src="/a.png" alt="ok" fetchpriority="high" decoding="async"><div class="an-hero-text"><h1 class="an-heading">Hello ok</h1>'
  Has 'later look' $p 'style="gap:12px"'
  Has 'later color' $p 'style="color:var(--an-d,#ff0000)'
  Has 'later choice' $p 'font-weight:700"'
  Has 'policy with later look' $p "style-src 'self'; style-src-attr 'unsafe-inline';"
  Has 'style' $p '<div class="an-box s-wide c'
  Has 'grid' $p '<div class="an-grid an-n3">'
  Has 'card' $p '<article class="an-card"><img class="an-image an-cover" src="/a.png" alt="" loading="lazy" decoding="async"><h3 class="an-heading">a</h3>'
  Has 'badge' $p '<span class="an-badge an-good">ok</span>'
  Has 'first tab' $p '" checked><label for="an'
  Check 'one first tab' (([regex]::Matches($p, 'class="an-tab"[^>]* checked')).Count -eq 1) $p
  Has 'accordion' $p '<details class="an-accordion" open><summary><span>ok</span>'
  Has 'dialog' $p 'popovertargetaction="hide" aria-label="Close">'
  Has 'form' $p '<form class="an-form" action="/sent" method="post">'
  Has 'input' $p '<input class="an-input" type="email" name="text" required placeholder="ok" value="ok"></label>'
  Check 'password' (-not $p.Contains('hidden-value')) $p
  Has 'textarea' $p "<textarea class=`"an-input`" rows=`"3`" name=`"more`">`n`nok</textarea>"
  Has 'select' $p '<option>Small</option><option selected>ok</option>'
  Has 'radio' $p 'name="way" value="Bus" checked>'
  Has 'switch' $p '<input type="checkbox" role="switch" name="news" checked="">'
  Has 'submit' $p '<button class="an-button" type="submit">Send</button>'
  Has 'icon' $p ' viewBox="0 0 24 24" role="img" aria-label="ok"><path d="M3 4h2l2.5 11'
  Has 'avatar' $p 'aria-label="Sara  Bano Khan">SK</span>'
  Has 'avatar in Urdu' $p ([string][char]0x0639 + [char]0x0631 + '</span>')
  Has 'progress' $p '<progress max="100" value="40"></progress>'
  Has 'table' $p '<tr><td>ok</td><td class="an-number">1,250.50</td></tr>'
  Has 'bar chart' $p '<rect width="50.42%" height="14" rx="4"/></svg></td><td>60.5</td>'
  Has 'line chart' $p 'aria-label="May 1, June 3, July 2"><polyline points="0.00,65.33 50.00,4.00 100.00,34.67 "/>'
  Check 'all is closed' (([regex]::Matches($p, '<div')).Count -eq ([regex]::Matches($p, '</div>')).Count) $p

  # Nothing that a visitor sends can become HTML, CSS or a script.
  $evil = '"><script>alert(1)</script>''x'
  $values = @{ bad = $evil; color = 'red;}body{display:none'; mood = 'good" onclick="x'; size = '-5' }
  $p = Get-Page @("$site/?" + (($values.Keys | ForEach-Object { "$_=" + [uri]::EscapeDataString($values[$_]) }) -join '&'))
  Has 'evil text' $p '&quot;&gt;&lt;script&gt;alert(1)&lt;/script&gt;&#39;x'
  Has 'evil page' $p '200 OK'
  Check 'evil values' ($p -notmatch '<script>alert' -and $p -notmatch 'display:none' -and $p -notmatch 'onclick') $p
  Has 'evil mood' $p '<span class="an-badge an-info">'
  Has 'evil size' $p 'an-n1'
  $p = Get-Page @('-G', '--data-urlencode', 'bad=javascript:alert(1)', "$site/")
  Check 'evil link' ($p -notmatch '(href|src|action)="javascript') $p

  $p = Get-Page @("$site/")
  $home_ = [regex]::Match($p, 'href="(/_an/[0-9a-f]+/)style.css"').Groups[1].Value
  Check 'address of the files' ($home_ -ne '') $p
  $css = Get-Page @("$site${home_}style.css")
  Has 'style.css' $css 'Content-Type: text/css; charset=utf-8'
  Has 'kept' $css 'immutable'
  Has 'style.css has the parts' $css '.an-tabs'
  $app = Get-Page @("$site${home_}app.css")
  Has 'theme' $app '--an-radius:8px;--an-font:ui-serif'
  Has 'theme color' $app '--t-brand:'
  Has 'dark enough letters' $app '--t-primary:var(--an-d,#'
  Has 'style rule' $app '.s-wide{padding:16px;gap:12px;background-color:var(--t-brand-behind);color:#fff'
  Has 'hover' $app '@media (hover:hover){.s-wide:hover{box-shadow:var(--an-shadow-2)}}'
  Has 'small screens' $app '@media not all and (min-width:600px){.s-wide{padding:8px}}'
  Has 'big screens' $app '@media (min-width:900px){.s-wide{padding:24px}}'
  Has 'look.js' (Get-Page @("$site${home_}look.js")) '200 OK'
  Has 'no such file' (Get-Page @("$site${home_}other.css")) '404'
  Has 'old address' (Get-Page @("$site/_an/0/style.css")) '404'

  $p = Get-Page @("$site/urdu")
  Has 'Urdu' $p '<html lang="ur" dir="rtl">'
  Check 'one box is left out' (([regex]::Matches($p, 'class="an-box"')).Count -eq 2) $p
  Has 'policy' $p "style-src 'self'; img-src"
  Check 'ends early' (-not (Get-Page @("$site/urdu?code=stop")).Contains([string][char]0x0622)) ''
  Has 'English' (Get-Page @("$site/urdu?code=en-GB")) '<html lang="en-GB">'
  Has 'evil language' (Get-Page @("$site/urdu?code=u%22%3E")) '<html lang="en">'
  Has 'raw' (Get-Page @("$site/plain")) '<div class="an-raw"><p>raw</p></div>'
  $p = Get-Page @("$site/fails")
  Check 'fails inside a part' ($p.Contains('Not &lt;now&gt;') -and $p.Contains('400')) $p
  Has 'form is sent' (Get-Page @('-d', 'text=a&size=b&way=c&agree=on', "$site/sent")) '"a b c true false"'
  & curl.exe -s --max-time 10 "$site/-stop" | Out-Null
}
if (-not $server.WaitForExit(10000)) { & taskkill.exe /t /f /pid $server.Id | Out-Null; Check 'stop' $false }
$log = "$(Get-Content "$folder\err.txt" -Raw)"
Check 'memory' ($server.ExitCode -eq 0 -and $log -eq '') $log

# Own parts, more styles, and the small helpers
$server = Start-Process build\asaan.exe 'run tests\look\own.an' -PassThru -NoNewWindow -RedirectStandardOutput "$folder\own.txt" -RedirectStandardError "$folder\own-err.txt"
$null = $server.Handle
for ($i = 0; $i -lt 300 -and -not $server.HasExited -and -not (Select-String -Quiet 'ready' "$folder\own.txt"); $i++) { Start-Sleep -Milliseconds 100 }
Check 'own start' (-not $server.HasExited) "$(Get-Content "$folder\own-err.txt" -Raw)"
if (-not $server.HasExited) {
  $p = Get-Page @("$site/")
  Has 'own part' $p '<div class="an-box s-plain small"><h2 class="an-heading">Orders</h2>'
  Has 'second place' $p '<div class="an-row"><button class="an-button" type="submit">Show all</button>'
  Check 'optional place' (([regex]::Matches($p, 'class="an-row"')).Count -eq 1) $p
  Has 'own part with a style' $p '<div class="an-box s-plain big o-sale ok">'
  Has 'several styles' $p '<article class="an-card s-named-round">'
  Has 'dropdown' $p 'popovertarget="an1">ok</button><div class="an-panel an-drop" id="an1" popover>'
  Has 'tooltip with the focus' $p 'role="group" aria-describedby="an2" tabindex="0"><span class="an-tip" id="an2" role="tooltip">ok</span>'
  Has 'tooltip of a link' $p 'aria-describedby="an3"><span'
  Has 'empty' $p '<p class="an-empty-title">ok</p><p class="an-empty-text">ok</p><a class="an-link" href="/"'
  Has 'first day' $p 'name="stayFrom" required min="2026-01-01" value="ok">'
  Has 'last day' $p 'name="stayTo" required min="2026-01-01">'
  $p = Get-Page @("$site/?bad=%3C%2Fdiv%3E%3Cscript%3Ealert%22%20onclick%3D%22x&size=9999")
  Check 'evil values in own parts' ($p -notmatch '<script>alert' -and $p -notmatch ' onclick="') $p
  Check 'own parts are closed' (([regex]::Matches($p, '<div')).Count -eq ([regex]::Matches($p, '</div>')).Count) $p
  $home_ = [regex]::Match($p, '/_an/[^"/]+/').Value
  $css = Get-Page @("$site${home_}app.css")
  foreach ($rule in '.s-sale{padding:16px;background-color:#8a1c1c', '.s-sale:active{opacity:0.8}', '.s-sale:where(:first-child){border-top:1px solid', '.s-named-round>.an-heading:first-child', 'linear-gradient(', '.o-sale.o-sale{', 'width:50%') { Has "rule $rule" $css $rule }
  $css = Get-Page @("$site${home_}style.css")
  foreach ($rule in '.an-drop', '.an-tip', '.an-empty', '.an-range', '.an-toast', 'prefers-reduced-motion') { Has "piece $rule" $css $rule }
  $p = Get-Page @("$site/live")
  Has 'own part in a live screen' $p '<div class="an-box s-plain small o-round"><h2 class="an-heading">Count 1</h2>'
  Has 'two dates' $p '<input class="an-input" type="date" value="2026-01-02">'
  Has 'dates are sent' (Get-Page @('-d', 'stayFrom=a&stayTo=b', "$site/sent")) '"a to b"'
  & curl.exe -s --max-time 10 "$site/-stop" | Out-Null
}
if (-not $server.WaitForExit(10000)) { & taskkill.exe /t /f /pid $server.Id | Out-Null; Check 'own stop' $false }
$log = "$(Get-Content "$folder\own-err.txt" -Raw)"
Check 'own memory' ($server.ExitCode -eq 0 -and $log -eq '') $log
Remove-Item env:ASAAN_CHECK_MEMORY, env:PORT
"look: $script:count checks, $script:bad failed"
exit [int]($script:bad -gt 0)
