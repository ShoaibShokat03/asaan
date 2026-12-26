# Compares Asaan with C, C++, Rust, Go, C#, Node.js, PHP and Python. Python and .NET can also be in build\langs\python and build\langs\dotnet. Languages that are not on this PC are left out with a message.
#   run.ps1 -Size small           only checks that all results are the same. The times mean nothing
#   run.ps1 -Part work            the real sizes. Parts: start, work, web, or all. Use a quiet PC
#   run.ps1 -Part work -Only sort,json -Rounds 9
# Each result is measured -Rounds times in a new random order. The tables also go to build\speed\<part>.md
param([ValidateSet('all', 'start', 'work', 'web')][string]$Part = 'all', [ValidateSet('small', 'full')][string]$Size = 'full', [int]$Rounds = 5, [string]$Only = '')
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
$out = "$PWD\build\speed"
New-Item -ItemType Directory -Force $out | Out-Null
$env:PATH = "$PWD\build\langs\python;$PWD\build\langs\dotnet;$env:PATH;$env:USERPROFILE\.cargo\bin;C:\php;$env:ProgramFiles\Go\bin"
$env:DOTNET_CLI_TELEMETRY_OPTOUT = $env:DOTNET_NOLOGO = $env:DOTNET_SKIP_FIRST_TIME_EXPERIENCE = '1'; $env:DOTNET_GENERATE_ASPNET_CERTIFICATE = 'false'; $env:NUGET_PACKAGES = "$out\nuget"; $env:DOTNET_CLI_HOME = "$out\dotnet-home"; $env:PYTHONDONTWRITEBYTECODE = '1'
$env:GOTOOLCHAIN = 'local'; $env:GOCACHE = "$out\go-cache"; $env:GO111MODULE = 'off'; $env:GOTELEMETRY = 'off' # nothing is downloaded
$invariant = [Globalization.CultureInfo]::InvariantCulture
$script:bad = 0
$small = $Size -eq 'small'
if ($small) { $Rounds = 1 }
$has = @{ asaan = Test-Path build\asaan.exe }
foreach ($p in @('rust', 'rustc'), @('go', 'go'), @('node', 'node'), @('php', 'php'), @('c', 'gcc'), @('c++', 'g++')) { $has[$p[0]] = [bool](Get-Command $p[1] -ErrorAction SilentlyContinue) }
# Windows has an empty `python` that only opens its shop
$has.python = [bool](Get-Command python -ErrorAction SilentlyContinue | Where-Object Source -notlike '*WindowsApps*')
$has['c#'] = [bool](Get-Command dotnet -ErrorAction SilentlyContinue) -and [bool](dotnet --list-sdks)
if (-not $has.asaan) { 'Run build.bat first'; exit 1 }
$list = @('c', 'c++', 'rust', 'go', 'c#', 'asaan', 'node', 'php', 'python' | Where-Object { if ($has[$_]) { $true } else { Write-Host "$_ is not on this PC, so it is left out" } })

function Fail([string]$text) { "FAIL speed: $text"; $script:bad++ }
function Number([string]$text) { [double]::Parse($text, $invariant) }
function Get-Middle([double[]]$values) { $s = @($values | Sort-Object); ($s[[Math]::Floor(($s.Count - 1) / 2)] + $s[[Math]::Floor($s.Count / 2)]) / 2 }
function Show([double]$value) { if ($value -ge 100) { $value.ToString('#,0', $invariant) } elseif ($value -ge 10) { $value.ToString('0.0', $invariant) } else { $value.ToString('0.00', $invariant) } }
$script:page = New-Object Collections.Generic.List[string]
function Say([string]$line) { $script:page.Add($line); if (-not $small) { Write-Host $line } } # times of small sizes mean nothing, so nobody sees them
function Save([string]$name) {
  if ($small) { Write-Host "${name}: checked"; $name = "small-$name"; $script:page.Insert(0, 'Small sizes: these times mean nothing.') }
  [IO.File]::WriteAllLines("$out\$name.md", $script:page)
  $script:page.Clear()
}

function Get-Program([string]$l, [string]$name) { if ($l -eq 'c#') { "$out\cs-$name\$name.exe" } else { "$out\$name-$l.exe" } }
function Build-CSharp([string]$from, [string]$name) { # its own folder, because a C# program is a project
  $folder = "$out\cs-$name"; $src = "$out\cs-src-$name"
  Remove-Item $folder, $src -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $src | Out-Null
  Copy-Item "$from.cs" "$src\Program.cs"
  $sdk = if ($name -eq 'web') { 'Microsoft.NET.Sdk.Web' } else { 'Microsoft.NET.Sdk' }
  $net = "net$((dotnet --version).Split('.')[0]).0"
  [IO.File]::WriteAllText("$src\$name.csproj", "<Project Sdk=`"$sdk`"><PropertyGroup><OutputType>Exe</OutputType><TargetFramework>$net</TargetFramework><Nullable>enable</Nullable><ImplicitUsings>enable</ImplicitUsings><InvariantGlobalization>true</InvariantGlobalization></PropertyGroup></Project>")
  cmd /c "dotnet build `"$src\$name.csproj`" -c Release -o `"$folder`" -v q 2>&1"
  $env:DOTNET_ROOT = Split-Path (Get-Command dotnet).Source
}
function Build([string]$from, [string]$name) { # makes $name.exe for each language that makes programs
  foreach ($l in $list) {
    $exe = Get-Program $l $name
    if ($l -in 'node', 'php', 'python') { continue }
    Remove-Item $exe -ErrorAction SilentlyContinue
    if ($l -eq 'asaan') { $text = cmd /c "build\asaan.exe build $from.an -o `"$exe`" 2>&1" }
    elseif ($l -eq 'rust' -and (Test-Path "$from.rs")) { $text = cmd /c "rustc -O -o `"$exe`" $from.rs 2>&1" }
    elseif ($l -eq 'c' -and (Test-Path "$from.c")) { $text = cmd /c "gcc -std=gnu23 -O2 -Wall -Wextra -Werror -o `"$exe`" $from.c 2>&1" }
    elseif ($l -eq 'c++' -and (Test-Path "$from.cpp")) { $text = cmd /c "g++ -std=c++23 -O2 -Wall -Wextra -Werror -static -o `"$exe`" $from.cpp 2>&1" }
    elseif ($l -eq 'c#') { $text = Build-CSharp $from $name }
    elseif ($l -eq 'go') { $text = cmd /c "go build -o `"$exe`" $from.go 2>&1" }
    else { continue }
    if (-not (Test-Path $exe)) { Write-Host ($text | Out-String); Fail "$l cannot build $from" | Write-Host }
  }
}
# How to start a program: the parts of its command. $l can also be php-jit.
function Get-Command-Of([string]$l, [string]$from, [string]$name) {
  switch ($l) {
    'node' { "`"$((Get-Command node).Source)`" $from.js" }
    'php' { "`"$((Get-Command php).Source)`" $from.php" }
    'php-jit' { "`"$((Get-Command php).Source)`" -d opcache.enable_cli=1 -d opcache.jit=tracing -d opcache.jit_buffer_size=64M $from.php" }
    'python' { "`"$((Get-Command python).Source)`" $from.py" }
    default { "`"$(Get-Program $l $name)`"" }
  }
}
function Measure-Program([string]$command) { # ms, processor ms, memory in MB, what it printed
  $n = (cmd /c "`"`"$out\measure.exe`" `"$out\answer.txt`" $command`"") -split ' '
  [pscustomobject]@{ Ms = Number $n[0]; Cpu = Number $n[1]; Memory = (Number $n[2]) / 1024; Code = $n[3]; Text = "$(Get-Content "$out\answer.txt" -Raw)".Trim() }
}

gcc -std=gnu23 -O2 -Wall -Wextra -Werror -o "$out\measure.exe" tests\speed\measure.c -lpsapi
if ($LASTEXITCODE) { Fail 'measure.c'; exit 1 }
gcc -std=gnu23 -O2 -Wall -Wextra -Werror -o "$out\load.exe" tests\speed\load.c -lws2_32
if ($LASTEXITCODE) { Fail 'load.c'; exit 1 }
$cpu = Get-CimInstance Win32_Processor
$versions = @(foreach ($l in $list) {
  switch ($l) { 'asaan' { "$(build\asaan.exe version)" } 'rust' { (rustc --version) -replace ' \(.*' } 'go' { (go version) -replace 'go version ' } 'node' { "node $(node --version)" } 'php' { (php -v)[0] -replace ' \(.*' } 'c' { "gcc $(gcc -dumpfullversion)" } 'c#' { ".NET $(dotnet --version)" } 'python' { python --version } }
}) -join ', '
$load = [int](Get-CimInstance Win32_PerfFormattedData_PerfOS_Processor -Filter "Name='_Total'").PercentProcessorTime
$about = "$($cpu.Name.Trim()), $($cpu.NumberOfCores) cores. $versions. Before the start, the PC was $load% busy."
function Say-Noise([double[]]$spread) {
  if ($spread.Count) { Say "Noise: half of the results have a middle value within $(Show (Get-Middle $spread))% of the best one, and the worst is $(Show ($spread | Measure-Object -Maximum).Maximum)% away. A difference smaller than that between two languages means nothing." }
}

# ---------- Start time, size and memory ----------
if ($Part -in 'all', 'start') {
  Build 'tests\speed\hello\hello' 'hello'
  $results = @{}
  foreach ($l in $list) { $null = Measure-Program (Get-Command-Of $l 'tests\speed\hello\hello' 'hello') } # not counted: Windows checks a new program the first time
  foreach ($round in 1..($Rounds * $(if ($small) { 1 } else { 4 }))) {
    foreach ($l in $list | Sort-Object { Get-Random }) {
      $m = Measure-Program (Get-Command-Of $l 'tests\speed\hello\hello' 'hello')
      if ($m.Text -cne 'Hello' -or $m.Code -ne '0') { Fail "$l hello: $($m.Text)" }
      $results[$l] = @($results[$l] | Where-Object { $_ }) + $m
    }
  }
  Say '## A program that prints one line'; Say ''; Say $about; Say ''
  Say '| Language | Best (ms) | Middle (ms) | Highest memory (MB) | Size of the program |'; Say '|---|---|---|---|---|'
  $spread = @()
  foreach ($l in $list) {
    $ms = @($results[$l].Ms); $best = ($ms | Measure-Object -Minimum).Minimum; $middle = Get-Middle $ms
    $spread += ($middle / $best - 1) * 100
    $bytes = if ($l -in 'node', 'php', 'python') { "needs $l on the PC" } elseif ($l -eq 'c#') { 'needs .NET on the PC' } else { "$([int]((Get-Item "$out\hello-$l.exe").Length / 1KB)) KB" }
    Say "| $l | $(Show $best) | $(Show $middle) | $(Show (Get-Middle @($results[$l].Memory))) | $bytes |"
  }
  Say ''; Say-Noise $spread; Say ''; Save 'start'
}

# ---------- Work without the web ----------
if ($Part -in 'all', 'work') {
  Build 'tests\speed\work\work' 'work'
  $sizes = [ordered]@{ primes = 500000, 2000; words = 1000000, 2000; sort = 1000000, 2000; objects = 40, 1; nbody = 200000, 100; json = 100000, 100 }
  $about_work = @{
    primes = 'whole numbers in two loops'; words = 'makes a long text, splits it and counts the words in a map'; sort = 'makes a list of numbers and sorts it'
    objects = 'makes trees of 32,767 small objects, counts them and frees them'; nbody = 'moves 5 planets: fractions in nested loops'; json = 'makes a list of objects, writes it as JSON and reads it back'
  }
  $languages = @($list) + $(if ($has.php) { 'php-jit' })
  if ($has.php) {
    $jit = php -d opcache.enable_cli=1 -d opcache.jit=tracing -d opcache.jit_buffer_size=64M -r 'echo (opcache_get_status(false)[''jit''][''on''] ?? false) ? 1 : 0;'
    if ("$jit" -ne '1') { Write-Host 'PHP has no JIT here, so it is only measured without'; $languages = $list }
  }
  $names = @($sizes.Keys | Where-Object { -not $Only -or $Only.Split(',') -contains $_ })
  $jobs = foreach ($name in $names) { foreach ($l in $languages) { if (-not ($name -eq 'json' -and $l -in 'rust', 'c', 'c++')) { [pscustomobject]@{ Name = $name; Language = $l; Runs = @() } } } }
  $answers = @{}
  $env:WORK = 'primes'; $env:N = 10
  foreach ($l in $languages) { $null = Measure-Program (Get-Command-Of $l 'tests\speed\work\work' 'work') } # not counted
  foreach ($round in 1..$Rounds) {
    foreach ($job in $jobs | Sort-Object { Get-Random }) {
      $env:WORK = $job.Name; $env:N = $sizes[$job.Name][[int]$small]
      $m = Measure-Program (Get-Command-Of $job.Language 'tests\speed\work\work' 'work')
      $job.Runs += $m
      if (-not $answers[$job.Name]) { $answers[$job.Name] = $m.Text }
      if ($m.Code -ne '0' -or $m.Text -notmatch '^-?\d[\d -]*$' -or $m.Text -cne $answers[$job.Name]) { Fail "$($job.Name) in $($job.Language) gives '$($m.Text)', and another language '$($answers[$job.Name])'" }
    }
  }
  Remove-Item env:WORK, env:N
  Say '## Work without the web'; Say ''; Say $about; Say ''
  Say 'Every program gives the same answer. The times are for the whole program, with its start. `Processor` is the time of all'
  Say 'cores together: when it is higher than the middle time, the language uses more than one core, for example to free memory.'
  Say 'Asaan checks every whole number calculation and stops when it does not fit, and it also stops when a fraction gets too big.'
  Say 'That costs time, and it is on here.'
  Say 'Rust (with -O), Go and C# let the number wrap around, and in C and C++ anything can happen. Node.js makes it a fraction that is not exact, and PHP'
  Say 'makes it a fraction too. Python makes the number longer, so it is always right.'
  Say 'C, C++ and Rust have no JSON built in, so they are left out there. C has no map either: its program brings a small one.'
  $spread = @()
  foreach ($name in $names) {
    Say ''; Say "### ${name}: $($about_work[$name])"; Say ''
    Say "Size $($sizes[$name][[int]$small]). Answer: ``$($answers[$name])``"; Say ''
    Say '| Language | Best (ms) | Middle (ms) | Processor (ms) | Highest memory (MB) |'; Say '|---|---|---|---|---|'
    foreach ($job in $jobs | Where-Object Name -eq $name) {
      $best = ($job.Runs.Ms | Measure-Object -Minimum).Minimum; $middle = Get-Middle @($job.Runs.Ms)
      $spread += ($middle / $best - 1) * 100
      Say "| $($job.Language) | $(Show $best) | $(Show $middle) | $(Show (Get-Middle @($job.Runs.Cpu))) | $(Show (Get-Middle @($job.Runs.Memory))) |"
    }
  }
  Say ''; Say-Noise $spread; Say ''; Save 'work'
}

# ---------- Web ----------
if ($Part -in 'all', 'web') {
  $web = @($list | Where-Object { $_ -notin 'rust', 'c', 'c++' })
  Build 'tests\speed\web\web' 'web'
  Remove-Item "$out\speed.db*", "$out\head.txt" -ErrorAction SilentlyContinue
  $env:DB = "$out\speed.db"; $env:DATABASE_URL = 'sqlite:build/speed/speed.db'; $env:HEAD_FILE = "$out\head.txt"; $env:HOST = '127.0.0.1'
  $servers = @{}; $ports = @{}
  $first = Get-Random -Minimum 21000 -Maximum 39000
  function Start-Server([string]$l, [string]$command, [string]$inputs) {
    $env:PORT = "$($ports[$l])"
    $a = @{ FilePath = $command; PassThru = $true; NoNewWindow = $true; RedirectStandardOutput = "$out\web-$l.out"; RedirectStandardError = "$out\web-$l.err" }
    if ($inputs) { $a.ArgumentList = $inputs }
    $p = Start-Process @a
    $null = $p.Handle
    $servers[$l] = $p
    for ($i = 0; $i -lt 100 -and -not $p.HasExited; $i++) {
      & curl.exe -s -o NUL --max-time 2 "http://127.0.0.1:$($ports[$l])/json"
      if (-not $LASTEXITCODE) { return }
      Start-Sleep -Milliseconds 100
    }
    Fail "$l does not start: $(Get-Content "$out\web-$l.err" -Raw)" | Write-Host
  }
  $paths = [ordered]@{ '/' = 'page'; '/json' = 'json'; '/rows' = 'rows' }
  $results = @{}
  try {
    for ($i = 0; $i -lt $web.Count; $i++) { $ports[$web[$i]] = $first + $i }
    Start-Server 'asaan' "$out\web-asaan.exe" ''
    # Asaan puts its own style in every page. The others send the same bytes, so that all have the same work.
    foreach ($path in $paths.Keys) { & curl.exe -s -o "$out\$($paths[$path]).txt" "http://127.0.0.1:$($ports.asaan)$path" }
    $whole = [IO.File]::ReadAllText("$out\page.txt"); $cut = $whole.IndexOf('<h1 class="an-heading">')
    if ($cut -lt 0) { throw "The page of Asaan is not right: $whole" }
    [IO.File]::WriteAllText("$out\head.txt", $whole.Substring(0, $cut))
    if ($has.node) { Start-Server 'node' (Get-Command node).Source 'tests\speed\web\web.js' }
    if ($has.php) { Start-Server 'php' (Get-Command php).Source "-q -S 127.0.0.1:$($ports.php) tests\speed\web\web.php" }
    if ($has.go) { Start-Server 'go' "$out\web-go.exe" '' }
    if ($has['c#']) { Start-Server 'c#' (Get-Program 'c#' 'web') '' }
    if ($has.python) { Start-Server 'python' (Get-Command python).Source 'tests\speed\web\web.py' }
    $visitors = 1, 10, 100
    $time = if ($small) { 50 } else { 700 }
    $jobs = foreach ($path in $paths.Keys) { foreach ($n in $visitors) { foreach ($l in $web) { if (-not ($l -in 'go', 'c#' -and $path -eq '/rows')) { "$path $n $l" } } } }
    # Every server first gets some visits that are not counted, because some languages become faster after a while.
    foreach ($l in $web) { foreach ($path in $paths.Keys) { if (-not ($l -in 'go', 'c#' -and $path -eq '/rows')) { $null = & "$out\load.exe" $ports[$l] $path 10 ($time * 2) 3000 "$out\$($paths[$path]).txt" } } }
    foreach ($round in 1..$Rounds) {
      foreach ($job in $jobs | Sort-Object { Get-Random }) {
        $path, $n, $l = $job -split ' '
        # PHP's own server gets fewer visits: when it closes every connection, Windows keeps the closed ones for a while.
        $most = if ($small) { 200 } elseif ($l -eq 'php') { 1000 } else { 1000000 }
        $text = (cmd /c "`"`"$out\load.exe`" $($ports[$l]) $path $n $time $most `"$out\$($paths[$path]).txt`" 2>&1`"" | Out-String).Trim()
        if ($text -notmatch '^[\d.]+ [\d.]+ [\d.]+ \d+ \d+$') { Fail "$job`: $text"; continue }
        $v = $text -split ' '
        $results[$job] = @($results[$job] | Where-Object { $_ }) + [pscustomobject]@{ Rate = Number $v[0]; P50 = Number $v[1]; P99 = Number $v[2]; Done = [int]$v[3]; Connections = [int]$v[4] }
      }
    }
    foreach ($l in $web) { if ($servers[$l].HasExited) { Fail "$l stopped: $(Get-Content "$out\web-$l.err" -Raw)" } }
    Say '## Web'; Say ''; Say $about; Say ''
    Say 'All servers send exactly the same bytes, and every answer is checked. The program that asks runs on the same PC and takes a'
    Say 'part of its cores. Visitors keep their connection open.'
    Say ''
    Say '- **PHP here is its own small test server. That is not how PHP runs on a real website** (there it runs behind nginx or Apache with'
    Say '  many processes). How often it closes the connection is in the last table.'
    Say '- **Python here is its own small server too.** Real websites use another one, with many processes.'
    Say '- Go and C# use all cores. Asaan and Node.js answer on one core.'
    Say '- C, C++ and Rust have no web server built in, so they are left out. Go and C# have no SQLite built in, so they have no page with rows.'
    Say '- Asaan also sends its safety headers and checks each request. The others send only what the program asks for.'
    $titles = @{ '/' = 'A small page'; '/json' = 'A JSON answer'; '/rows' = 'A page with 20 rows from SQLite' }
    $spread = @()
    foreach ($path in $paths.Keys) {
      Say ''; Say "### $($titles[$path]) ($((Get-Item "$out\$($paths[$path]).txt").Length) bytes)"; Say ''
      Say '| Language | Visitors | Requests per second, best | Middle | Half are faster than (ms) | 99% are faster than (ms) |'; Say '|---|---|---|---|---|---|'
      foreach ($n in $visitors) { foreach ($l in $web) {
        $r = $results["$path $n $l"]
        if (-not $r) { continue }
        $best = ($r.Rate | Measure-Object -Maximum).Maximum; $middle = Get-Middle @($r.Rate)
        $spread += ($best / $middle - 1) * 100
        Say "| $l | $n | $(Show $best) | $(Show $middle) | $(Show (Get-Middle @($r.P50))) | $(Show (Get-Middle @($r.P99))) |"
      } }
    }
    Say ''; Say '| Language | Highest memory of the server (MB) | Requests on one connection, 1 visitor |'; Say '|---|---|---|'
    foreach ($l in $web) { $servers[$l].Refresh(); Say "| $l | $(Show ($servers[$l].PeakWorkingSet64 / 1MB)) | $(($results["/json 1 $l"] | ForEach-Object { $_.Done / $_.Connections } | Measure-Object -Average).Average.ToString('#,0', $invariant)) |" }
    Say ''; Say-Noise $spread; Say ''; Save 'web'
  } finally { foreach ($p in $servers.Values) { if (-not $p.HasExited) { $p.Kill() } } }
  Remove-Item env:DB, env:DATABASE_URL, env:HEAD_FILE, env:HOST, env:PORT -ErrorAction SilentlyContinue
}
"speed: $script:bad failed"
exit [int]($script:bad -gt 0)
