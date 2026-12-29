# The fair speed test: the same small programs in C, C++, Rust, Go, C# and Asaan. See README.md.
#   run.ps1                          builds all, runs each program 5 times, and writes build\fair\result.md
#   run.ps1 -Only 'map|sort'         only the tests with such a name (a regex)
#   run.ps1 -Times 9 -Cores 2        9 runs each, and 2 cores in the test all-cores
#   run.ps1 -BuildOnly               only builds
# Only one program runs at a time. Close other programs first.
param([string]$Only = '', [ValidateRange(1, 1000)][int]$Times = 5, [ValidateRange(1, 64)][int]$Cores = 4, [switch]$BuildOnly)
$ErrorActionPreference = 'Continue'
$root = (Resolve-Path "$PSScriptRoot\..\..\..").Path
$out = "$root\build\fair"
New-Item -ItemType Directory -Force "$out\run" | Out-Null
$env:PATH = "$env:PATH;$env:USERPROFILE\.cargo\bin;$env:ProgramFiles\Go\bin;$root\build\langs\dotnet"
$env:GOTOOLCHAIN = 'local'; $env:GOCACHE = "$out\go-cache"; $env:GO111MODULE = 'off'; $env:GOTELEMETRY = 'off'; $env:GOAMD64 = 'v1'
$env:DOTNET_CLI_TELEMETRY_OPTOUT = $env:DOTNET_NOLOGO = $env:DOTNET_SKIP_FIRST_TIME_EXPERIENCE = $env:MSBUILDDISABLENODEREUSE = '1'
$env:DOTNET_GENERATE_ASPNET_CERTIFICATE = 'false'; $env:DOTNET_CLI_HOME = "$out\dotnet-home"; $env:NUGET_PACKAGES = "$out\nuget"
$invariant = [Globalization.CultureInfo]::InvariantCulture
$bad = New-Object Collections.Generic.List[string]

function Say-Bad([string]$text) { $bad.Add($text); Write-Host "FAIL $text" }
function Get-Middle([double[]]$values) { $s = @($values | Sort-Object); ($s[[Math]::Floor(($s.Count - 1) / 2)] + $s[[Math]::Floor($s.Count / 2)]) / 2 }
function Has([string]$program) { [bool](Get-Command $program -CommandType Application -ErrorAction SilentlyContinue) }

# Starts a program and waits for it. It runs in a "job" of Windows, so helper programs that it starts are counted too.
Add-Type -TypeDefinition @'
using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
public class FairRun {
  public double Ms, CpuMs, PeakMb, AllMb;
  public int Code;
  public string Text, Errors;
  [StructLayout(LayoutKind.Sequential)] struct Memory { public uint Size, Faults; public UIntPtr Peak, Now, A, B, C, D, E, F; }
  [StructLayout(LayoutKind.Sequential)] struct Used { public long User, Kernel, A, B; public uint Faults, Processes, Active, Ended; }
  [StructLayout(LayoutKind.Sequential)] struct Limits {
    public long A, B; public uint Flags; public UIntPtr C, D; public uint E; public UIntPtr F; public uint G, H;
    public ulong Io1, Io2, Io3, Io4, Io5, Io6; public UIntPtr ProcessLimit, JobLimit, ProcessPeak, JobPeak;
  }
  [DllImport("kernel32.dll")] static extern bool K32GetProcessMemoryInfo(IntPtr process, ref Memory m, uint size);
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr CreateJobObject(IntPtr security, string name);
  [DllImport("kernel32.dll")] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
  [DllImport("kernel32.dll")] static extern bool SetInformationJobObject(IntPtr job, int kind, ref Limits l, int size);
  [DllImport("kernel32.dll")] static extern bool QueryInformationJobObject(IntPtr job, int kind, ref Limits l, int size, IntPtr got);
  [DllImport("kernel32.dll")] static extern bool QueryInformationJobObject(IntPtr job, int kind, ref Used u, int size, IntPtr got);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);

  public static FairRun Start(string program, string words, string folder, int seconds) {
    var r = new FairRun();
    IntPtr job = CreateJobObject(IntPtr.Zero, null);
    var limits = new Limits();
    limits.Flags = 0x2200; // the job memory is counted, and everything ends with the job
    limits.JobLimit = (UIntPtr)(1UL << 40);
    int size = Marshal.SizeOf(typeof(Limits));
    if (!SetInformationJobObject(job, 9, ref limits, size)) throw new Exception("Windows cannot make a job");
    var info = new ProcessStartInfo(program, words);
    info.UseShellExecute = false; info.CreateNoWindow = true; info.WorkingDirectory = folder;
    info.RedirectStandardOutput = true; info.RedirectStandardError = true;
    using (var p = new Process()) {
      p.StartInfo = info;
      var watch = Stopwatch.StartNew();
      p.Start();
      bool inJob = AssignProcessToJobObject(job, p.Handle);
      var text = p.StandardOutput.ReadToEndAsync();
      var errors = p.StandardError.ReadToEndAsync();
      bool done = p.WaitForExit(seconds * 1000);
      r.Ms = watch.Elapsed.TotalMilliseconds;
      if (!done) { p.Kill(); p.WaitForExit(); }
      r.Code = done ? p.ExitCode : -1;
      var m = new Memory();
      m.Size = (uint)Marshal.SizeOf(typeof(Memory));
      if (K32GetProcessMemoryInfo(p.Handle, ref m, m.Size)) r.PeakMb = m.Peak.ToUInt64() / 1048576.0;
      r.CpuMs = p.TotalProcessorTime.TotalMilliseconds;
      var used = new Used();
      if (inJob && QueryInformationJobObject(job, 1, ref used, Marshal.SizeOf(typeof(Used)), IntPtr.Zero)) r.CpuMs = (used.User + used.Kernel) / 10000.0;
      if (inJob && QueryInformationJobObject(job, 9, ref limits, size, IntPtr.Zero)) r.AllMb = limits.JobPeak.ToUInt64() / 1048576.0;
      CloseHandle(job); // ends helpers that are still there, so that the texts below end too
      r.Text = text.Result.Trim();
      r.Errors = done ? errors.Result.Trim() : "It took more than " + seconds + " seconds";
    }
    return r;
  }
}
'@

# ---------- Languages ----------
$asaan = if (Test-Path "$root\build\asaan.exe") { "$root\build\asaan.exe" } elseif (Has 'asaan') { (Get-Command asaan -CommandType Application)[0].Source } else { '' }
$languages = @(
  [pscustomobject]@{ Name = 'C'; File = 'main.c'; Needs = 'gcc'; Has = (Has 'gcc'); Settings = 'gcc -std=gnu17 -O3' }
  [pscustomobject]@{ Name = 'C++'; File = 'main.cpp'; Needs = 'g++'; Has = (Has 'g++'); Settings = 'g++ -std=c++20 -O3 -static' }
  [pscustomobject]@{ Name = 'Rust'; File = 'main.rs'; Needs = 'rustc'; Has = (Has 'rustc'); Settings = 'rustc -C opt-level=3' }
  [pscustomobject]@{ Name = 'Go'; File = 'main.go'; Needs = 'go'; Has = (Has 'go'); Settings = 'go build' }
  [pscustomobject]@{ Name = 'C#'; File = 'Main.cs'; Needs = 'dotnet, with its SDK'; Has = ((Has 'dotnet') -and [bool](dotnet --list-sdks)); Settings = 'dotnet build -c Release' }
  [pscustomobject]@{ Name = 'Asaan'; File = 'main.an'; Needs = 'build\asaan.exe'; Has = [bool]$asaan; Settings = 'asaan build' }
)
foreach ($l in $languages) { if (-not $l.Has) { Write-Host "$($l.Name) is left out: $($l.Needs) is not on this PC" } }
$missing = @($languages | Where-Object { -not $_.Has } | ForEach-Object { $_.Name })
$languages = @($languages | Where-Object Has)
$tests = @(Get-ChildItem $PSScriptRoot -Directory | Where-Object { -not $Only -or $_.Name -match $Only } | Sort-Object Name | ForEach-Object { $_.Name })
if (-not $languages.Count -or -not $tests.Count) { Write-Host 'Nothing to do: no compiler, or no test with such a name'; exit 1 }

function Get-Version([string]$name) {
  switch ($name) {
    'C' { "gcc $(gcc -dumpfullversion)" }
    'C++' { "g++ $(g++ -dumpfullversion)" }
    'Rust' { "$(rustc --version)" }
    'Go' { "$(go version)" }
    'C#' { ".NET $(dotnet --version)" }
    'Asaan' { "$(& $asaan version)" }
  }
}
function Get-Exe([string]$test, [string]$name) {
  if ($name -eq 'C#') { "$out\$test-cs\main.exe" } else { "$out\$test-$($name.ToLower().Replace('+', 'p')).exe" }
}

# ---------- Build ----------
function Build-CSharp([string]$source, [string]$folder) { # a C# program is a project, so it gets its own folder
  $project = "$folder-source"
  Remove-Item $folder, $project -Recurse -Force -ErrorAction SilentlyContinue
  New-Item -ItemType Directory -Force $project | Out-Null
  Copy-Item $source "$project\Main.cs"
  $net = "net$((dotnet --version).Split('.')[0]).0"
  [IO.File]::WriteAllText("$project\main.csproj", "<Project Sdk=`"Microsoft.NET.Sdk`"><PropertyGroup><OutputType>Exe</OutputType><TargetFramework>$net</TargetFramework><Nullable>enable</Nullable><ImplicitUsings>enable</ImplicitUsings><InvariantGlobalization>true</InvariantGlobalization></PropertyGroup></Project>")
  cmd /c "dotnet build `"$project\main.csproj`" -c Release -o `"$folder`" -v q -p:UseSharedCompilation=false 2>&1"
}
function Build([string]$test, $language) { # true when it worked
  $source = "$PSScriptRoot\$test\$($language.File)"; $exe = Get-Exe $test $language.Name
  Remove-Item $exe -ErrorAction SilentlyContinue
  $text = switch ($language.Name) {
    'C' { cmd /c "gcc -std=gnu17 -O3 -o `"$exe`" `"$source`" 2>&1" }
    'C++' { cmd /c "g++ -std=c++20 -O3 -static -o `"$exe`" `"$source`" 2>&1" }
    'Rust' { cmd /c "rustc -C opt-level=3 -o `"$exe`" `"$source`" 2>&1" }
    'Go' { cmd /c "go build -o `"$exe`" `"$source`" 2>&1" }
    'C#' { Build-CSharp $source (Split-Path $exe) }
    'Asaan' { cmd /c "`"`"$asaan`" build `"$source`" -o `"$exe`" 2>&1`"" }
  }
  if (Test-Path $exe) { return $true }
  Write-Host ($text | Out-String)
  Say-Bad "$test in $($language.Name) cannot be built"
  return $false
}

$script:step = 0
$steps = $tests.Count * $languages.Count
function Show-Step([string]$text) {
  $script:step++
  Write-Host ('[{0,3}%] {1}' -f [int][Math]::Floor(100 * $script:step / $steps), $text)
}
if ($languages.Name -contains 'C#') { $env:DOTNET_ROOT = Split-Path (Get-Command dotnet -CommandType Application)[0].Source }
Push-Location $root
Write-Host "Building $steps programs"
$jobs = @(foreach ($test in $tests) {
  foreach ($l in $languages) {
    $good = Build $test $l
    Show-Step "built $test in $($l.Name)"
    if ($good) { [pscustomobject]@{ Test = $test; Language = $l.Name; Exe = (Get-Exe $test $l.Name); Runs = @(); IsBad = $false } }
  }
})
if ($BuildOnly) { Pop-Location; Write-Host "$($bad.Count) failed"; exit [int]($bad.Count -gt 0) }

# ---------- Run ----------
# Round 0 is not counted: Windows checks a new program the first time. In each round, the languages come in a new order.
$answers = @{}
foreach ($test in $tests) {
  $file = "$PSScriptRoot\$test\answer.txt"
  if (Test-Path $file) { $answers[$test] = @{ Text = (Get-Content $file -Raw).Trim(); From = 'answer.txt' } }
}
Write-Host 'Looking how busy the PC is'
$busy = try { "$((Get-CimInstance Win32_PerfFormattedData_PerfOS_Processor -Filter "Name='_Total'" -OperationTimeoutSec 60 -ErrorAction Stop).PercentProcessorTime)%" } catch { 'an unknown part' } # the first question can take long
$script:step = 0
$steps = $jobs.Count * ($Times + 1)
Write-Host "Running $($jobs.Count) programs, $Times times each, and once before that"
foreach ($round in 0..$Times) {
  foreach ($test in $tests) {
    foreach ($job in @($jobs | Where-Object Test -eq $test | Sort-Object { Get-Random })) {
      if ($job.IsBad) { Show-Step "$test in $($job.Language) is left out"; continue }
      $words = if ($test -eq 'all-cores') { "$Cores" } else { '' }
      try { $r = [FairRun]::Start($job.Exe, $words, "$out\run", 120) }
      catch { $job.IsBad = $true; Say-Bad "$test in $($job.Language) cannot start: $($_.Exception.Message)"; Show-Step "$test in $($job.Language)"; continue }
      if ($r.Code -ne 0 -or -not $r.Text) { $job.IsBad = $true; Say-Bad "$test in $($job.Language) stopped with code $($r.Code): $($r.Text) $($r.Errors)" }
      elseif (-not $answers[$test]) { $answers[$test] = @{ Text = $r.Text; From = $job.Language } }
      elseif ($r.Text -cne $answers[$test].Text) { $job.IsBad = $true; Say-Bad "$test in $($job.Language) gives '$($r.Text)', but $($answers[$test].From) gives '$($answers[$test].Text)'" }
      if ($round) { $job.Runs += $r }
      Show-Step ('{0}, {1} in {2}: {3} ms' -f $(if ($round) { "round $round of $Times" } else { 'first run' }), $test, $job.Language, [int]$r.Ms)
    }
  }
}
Remove-Item "$out\run\fair-data.txt" -ErrorAction SilentlyContinue
Pop-Location

# ---------- Result ----------
$page = New-Object Collections.Generic.List[string]
function Add-Table([string]$title, [string]$about, [string]$field) {
  $page.Add(''); $page.Add("## $title"); $page.Add(''); $page.Add($about); $page.Add('')
  $page.Add("| Test | $($languages.Name -join ' | ') |")
  $page.Add("|---|$('---|' * $languages.Count)")
  foreach ($test in $tests) {
    $cells = foreach ($l in $languages) {
      $job = $jobs | Where-Object { $_.Test -eq $test -and $_.Language -eq $l.Name }
      if (-not $job -or $job.IsBad) { 'failed' } else { (Get-Middle @($job.Runs | ForEach-Object { $_.$field })).ToString('#,0', $invariant) }
    }
    $page.Add("| $test | $($cells -join ' | ') |")
  }
}
$cpu = @(Get-CimInstance Win32_Processor)[0]
$memory = [Math]::Round((Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory / 1GB)
$page.Add('# Fair speed test'); $page.Add('')
$page.Add("$(Get-Date -Format 'yyyy-MM-dd HH:mm'). $($cpu.Name.Trim()), $($cpu.NumberOfCores) cores, $memory GB. Before the first run, $busy of the processor was busy.")
$page.Add("Each number is the middle one of $Times runs. The time is for the whole program, with its start. Less is better.")
$page.Add(''); $page.Add('| Language | Version | Settings |'); $page.Add('|---|---|---|')
foreach ($l in $languages) { $page.Add("| $($l.Name) | $(Get-Version $l.Name) | ``$($l.Settings)`` |") }
if ($missing.Count) { $page.Add(''); $page.Add("Not on this PC, so left out: $($missing -join ', ').") }
Add-Table 'Time (ms)' "The test all-cores uses $Cores threads or helpers. All other programs do their work on one core." 'Ms'
Add-Table 'Highest memory of the process (MB)' 'What the program itself had in real memory. Helpers of Asaan in all-cores are not in this table, but in the last one.' 'PeakMb'
Add-Table 'Processor time (ms)' 'All cores and helpers together. When it is higher than the time, more than one core worked, for example to free memory.' 'CpuMs'
Add-Table 'Highest memory asked from Windows (MB)' 'The program with all its helpers. This also counts memory that was asked for but never used.' 'AllMb'
$spread = @(foreach ($job in $jobs) { if (-not $job.IsBad) { ((Get-Middle @($job.Runs.Ms)) / ($job.Runs.Ms | Measure-Object -Minimum).Minimum - 1) * 100 } })
$page.Add('')
if ($spread.Count) { $page.Add("Noise: half of the middle times are within $((Get-Middle $spread).ToString('0.0', $invariant))% of the best time. The worst is $((($spread | Measure-Object -Maximum).Maximum).ToString('0.0', $invariant))% away.") }
$page.Add('Asaan stops when a whole number or a fraction gets too big. The others do not check that. More about this is in tests/speed/fair/README.md.')
if ($bad.Count) { $page.Add(''); $page.Add('## Failed'); $page.Add(''); foreach ($line in $bad) { $page.Add("- $($line -replace '\s+', ' ')") } }
[IO.File]::WriteAllLines("$out\result.md", $page)
Write-Host ''
$page | ForEach-Object { Write-Host $_ }
Write-Host ''
Write-Host "Saved in $out\result.md. $($bad.Count) failed"
exit [int]($bad.Count -gt 0)
