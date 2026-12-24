# Really installs, updates, repairs and removes Asaan in a test folder, then checks that
# Windows is exactly as it was. It stops at once if Asaan is already installed.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot; $t = "$root\build\test setup"; $home1 = "$t\John O'Neil\Asaan"
$uninstall = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Asaan'
$link = Join-Path ([Environment]::GetFolderPath('Programs')) 'Asaan.lnk'
if ((Test-Path $uninstall) -or (Test-Path $link) -or (Test-Path 'HKCU:\Software\Classes\Asaan.File')) { throw 'Asaan is already installed for this user. Remove it before this test.' }
$script:bad = 0
function Check([string]$name, [bool]$ok) { if ($ok) { "ok   $name" } else { "FAIL $name"; $script:bad++ } }
function Get-UserPath { $k = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('Environment'); $v = $k.GetValue('Path', $null, 'DoNotExpandEnvironmentNames'); if ($null -eq $v) { '(none)' } else { "$($k.GetValueKind('Path')):$v" } }
function Invoke-Setup([string]$file, [string]$options) {
  $p = Start-Process $file -ArgumentList "$options /quiet `"/dir:$home1`"" -PassThru -Wait; $p.ExitCode }
function Wait-Until([scriptblock]$test) { for ($i = 0; $i -lt 120 -and -not (& $test); $i++) { Start-Sleep -Milliseconds 500 }; [bool](& $test) }
function Get-Version { if (Test-Path "$home1\version.txt") { (Get-Content "$home1\version.txt").Trim() } else { 'none' } }

New-Item -ItemType Directory -Force $t, "$t\local" | Out-Null; $env:LOCALAPPDATA = "$t\local" # not the kept files of an Asaan that is in use
$before = Get-UserPath; [IO.File]::WriteAllText("$t\path-before.txt", $before)
$hadEnding = Test-Path 'HKCU:\Software\Classes\.an'
$rsa = New-Object Security.Cryptography.RSACryptoServiceProvider 3072; $rsa.PersistKeyInCsp = $false
$port = 20000 + (Get-Random -Maximum 20000)
$settings = "$t\settings.txt"; [IO.File]::WriteAllText($settings, "address=http://127.0.0.1:$port/update.txt`nkey=$($rsa.ToXmlString($false))`n")
$one = "$t\one\AsaanSetup.exe"; $two = "$t\two\AsaanSetup.exe"
& "$PSScriptRoot\build-installer.ps1" -Output $one -Settings $settings -Testing -Version 0.2.0
& "$PSScriptRoot\build-installer.ps1" -Output $two -Settings $settings -Testing -Version 0.2.1

$server = $null
try {
  'Install'
  # The last run leaves this file, because uninstall must keep it.
  if (Test-Path "$home1\my-program.an") { Remove-Item "$home1\my-program.an" }
  New-Item -ItemType Directory -Force $home1 | Out-Null; [IO.File]::WriteAllText("$home1\other.txt", 'mine')
  Check 'does not install over a folder with other files' ((Invoke-Setup $one '/install') -eq 1 -and (Test-Path "$home1\other.txt") -and -not (Test-Path "$home1\asaan.exe"))
  Remove-Item "$home1\other.txt"
  Check 'installs' ((Invoke-Setup $one '/install') -eq 0 -and (Get-Version) -eq '0.2.0')
  Check 'is on PATH once' ((Get-UserPath).ToLower().Split(';').Where({ $_ -like "*$($home1.ToLower())" }).Count -eq 1)
  Check 'is in the Windows app list' ((Get-ItemProperty $uninstall).DisplayVersion -eq '0.2.0' -and (Test-Path $link))
  $clean = $env:Path; $env:Path = "$env:windir\System32;$env:windir"
  try {
    $noGcc = -not (Get-Command gcc -ErrorAction SilentlyContinue)
    $out = & "$home1\asaan.exe" run "$home1\samples\01-hello.an"
    Check 'runs a program with only its own C compiler' ($noGcc -and ($out -join '|') -eq 'Hello Ali|Line 1|Line 2|Line 3')
    & "$home1\asaan.exe" build "$home1\samples\02-functions.an" -o "$t\made app.exe" | Out-Null
    Check 'builds a finished program' (@(& "$t\made app.exe")[0] -eq 'Total: 65.967')
  } finally { $env:Path = $clean }

  'Update'
  [IO.File]::WriteAllText("$home1\my-program.an", 'fn main() { }')
  $site = "$t\site"; New-Item -ItemType Directory -Force $site | Out-Null; Copy-Item $two "$site\AsaanSetup.exe"
  $hash = (Get-FileHash "$site\AsaanSetup.exe").Hash
  function Publish([string]$h, [bool]$goodSignature) {
    $bytes = [Text.Encoding]::UTF8.GetBytes("version=0.2.1`nurl=http://127.0.0.1:$port/AsaanSetup.exe`nsha256=$h`n")
    $sig = $rsa.SignData($bytes, 'SHA256'); if (-not $goodSignature) { $sig[5] = $sig[5] -bxor 1 }
    [IO.File]::WriteAllBytes("$site\update.txt", $bytes); [IO.File]::WriteAllText("$site\update.txt.sig", [Convert]::ToBase64String($sig)) }
  $server = Start-Job { param($site, $port)
    $l = New-Object Net.Sockets.TcpListener ([Net.IPAddress]::Loopback), $port; $l.Start()
    while ($true) { $c = $l.AcceptTcpClient(); try { $s = $c.GetStream(); $r = New-Object IO.StreamReader $s
      $name = $r.ReadLine().Split(' ')[1].TrimStart('/'); while ($r.ReadLine()) { }
      $b = [IO.File]::ReadAllBytes("$site\$name"); $h = [Text.Encoding]::ASCII.GetBytes("HTTP/1.1 200 OK`r`nContent-Length: $($b.Length)`r`nConnection: close`r`n`r`n")
      $s.Write($h, 0, $h.Length); $s.Write($b, 0, $b.Length); $s.Flush() } catch { } finally { $c.Close() } } } -ArgumentList $site, $port
  Check 'the test update site is running' (Wait-Until { try { (New-Object Net.Sockets.TcpClient '127.0.0.1', $port).Close(); $true } catch { $false } })
  Publish $hash $false
  Check 'refuses an update with a wrong signature' ((Invoke-Setup $one '/check-update') -eq 1 -and (Get-Version) -eq '0.2.0')
  Publish ('0' * 64) $true
  Check 'refuses a changed setup file' ((Invoke-Setup $one '/check-update') -eq 1 -and (Get-Version) -eq '0.2.0')
  $busy = [IO.File]::Open("$home1\asaan.exe", 'Open', 'Read', 'Read')
  try { Check 'changes nothing while Asaan is in use' ((Invoke-Setup $two '/update') -eq 1 -and (Get-Version) -eq '0.2.0') } finally { $busy.Close() }
  Publish $hash $true
  Check 'updates online, from the installed setup' ((Invoke-Setup "$home1\AsaanSetup.exe" '/check-update') -eq 0 -and (Wait-Until { (Get-Version) -eq '0.2.1' -and (Get-ItemProperty $uninstall).DisplayVersion -eq '0.2.1' }))
  Check 'the new version runs' ((& "$home1\asaan.exe" version) -eq 'asaan 0.2.1')
  Check 'keeps files you added' (Test-Path "$home1\my-program.an")
  Check 'does not go back to an older version' ((Invoke-Setup $one '/install') -eq 1 -and (Get-Version) -eq '0.2.1')

  'Repair'
  Remove-Item "$home1\gcc\bin\gcc.exe"; [IO.File]::WriteAllText("$home1\asaan.exe", 'damaged')
  Check 'repairs damaged files' ((Invoke-Setup $two '/install') -eq 0 -and (& "$home1\asaan.exe" version) -eq 'asaan 0.2.1' -and (Test-Path "$home1\gcc\bin\gcc.exe"))

  'Uninstall'
  Check 'uninstalls, started from the installed folder' ((Invoke-Setup "$home1\AsaanSetup.exe" '/uninstall') -eq 0 -and (Wait-Until { -not (Test-Path $uninstall) -and -not (Test-Path "$home1\installed-files.txt") }))
  Check 'keeps only your own file' ((@(Get-ChildItem $home1 -Recurse -File).Name -join ',') -eq 'my-program.an')
  Check 'removes the shortcut and file type' (-not (Test-Path $link) -and -not (Test-Path 'HKCU:\Software\Classes\Asaan.File') -and ((Test-Path 'HKCU:\Software\Classes\.an') -eq $hadEnding))
  Check 'PATH is exactly as before' ((Get-UserPath) -ceq $before)
  $temp = [IO.Path]::GetTempPath()
  # Everything: with a read-only file, and a link to a folder that must stay.
  Remove-Item "$home1\my-program.an" -ErrorAction SilentlyContinue
  $away = "$t\not in asaan"; New-Item -ItemType Directory -Force $away | Out-Null; [IO.File]::WriteAllText("$away\stay.txt", 'mine')
  Check 'installs again' ((Invoke-Setup $two '/install') -eq 0)
  New-Item -ItemType Directory -Force "$home1\mine" | Out-Null; [IO.File]::WriteAllText("$home1\mine\a.an", 'x'); (Get-Item "$home1\mine\a.an").IsReadOnly = $true
  cmd /c mklink /j "$home1\mine\link" "$away" | Out-Null
  Check 'uninstalls with everything' ((Invoke-Setup $two '/uninstall /everything') -eq 0 -and -not (Test-Path $home1) -and -not (Test-Path $uninstall))
  Check 'does not follow a link' (Test-Path "$away\stay.txt")
  Check 'removes the data folder too' (-not (Test-Path "$env:LOCALAPPDATA\Asaan"))
  Check 'PATH is still as before' ((Get-UserPath) -ceq $before)
  Check 'cleans up its temporary copies' (Wait-Until { -not (Get-ChildItem $temp -Directory | Where-Object Name -match '^Asaan(Setup|Update)-[0-9a-f]{32}$') })
} finally {
  if ($server) { Stop-Job $server; Remove-Job $server }
  # Never leave the test copy installed, even when a check above stopped the script.
  if ((Test-Path $uninstall) -and (Get-ItemProperty $uninstall).InstallLocation.TrimEnd('\') -eq $home1) {
    "Removing the test copy: exit $(Invoke-Setup $two '/uninstall')"
  }
}
if ($script:bad) { "$($script:bad) checks failed"; exit 1 }
'All installer checks passed'
