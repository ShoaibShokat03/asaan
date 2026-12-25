# Tests make-key.ps1, make-release.ps1 and the online update of Setup.cs together.
# Works only in a temporary folder, with its own key: it installs nothing, and visits only this PC.
$ErrorActionPreference = 'Stop'
$work = Join-Path ([IO.Path]::GetTempPath()) "asaan-update-test-$PID"; $site = "$work\site"
New-Item -ItemType Directory -Force $site | Out-Null
$script:bad = 0; $server = $null
function Check([string]$name, [bool]$ok) { if ($ok) { "ok   $name" } else { "FAIL $name"; $script:bad++ } }
function Get-Problem([scriptblock]$code) { try { & $code | Out-Null; '(none)' } catch { $e = $_.Exception; while ($e.InnerException) { $e = $e.InnerException }; $e.Message } }
try {
  $settings = "$work\settings.txt"; $key = "$work\secret\key.xml"
  [IO.File]::WriteAllText($settings, "address=https://github.com/someone/asaan/releases/latest/download/update.txt`r`nkey=`r`n")
  & "$PSScriptRoot\make-key.ps1" -Key $key -Settings $settings | Out-Null
  $public = [regex]::Match([IO.File]::ReadAllText($settings), '(?m)^key=(.*)$').Groups[1].Value.Trim()
  Check 'the settings get only the public half' ($public -like '<RSAKeyValue>*' -and $public -notmatch '<D>|<P>' -and [IO.File]::ReadAllText($key) -match '<D>')
  Check 'only this user can read the secret key' (@((Get-Acl $key).Access).Count -eq 1)
  Check 'a key is never replaced' ((Get-Problem { & "$PSScriptRoot\make-key.ps1" -Key $key -Settings $settings }) -like 'There is already a key*' -and (Get-Problem { & "$PSScriptRoot\make-key.ps1" -Key "$work\other.xml" -Settings $settings }) -like '*already has a key*')

  $port = 20000 + (Get-Random -Maximum 20000); $csc = "$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
  [IO.File]::WriteAllText("$work\Config.cs", "static class Config { public const string Version = `"9.9.9`", UpdateAddress = `"http://127.0.0.1:$port/update.txt`", UpdateKey = `"$public`"; }")
  $sources = "$PSScriptRoot\Setup.cs", "$PSScriptRoot\Small.cs", "$PSScriptRoot\KeptRuntime.cs", "$work\Config.cs"
  & $csc /nologo /define:TESTING /target:winexe "/out:$site\AsaanSetup.exe" /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll $sources
  if ($LASTEXITCODE) { throw 'Setup.cs does not compile' }
  $all = [Reflection.Assembly]::Load([IO.File]::ReadAllBytes("$site\AsaanSetup.exe")); $updates = $all.GetType('Updates'); $any = [Reflection.BindingFlags]'Static,Public,NonPublic'
  function Find-Update([string]$installed) { $updates.GetMethod('Check', $any).Invoke($null, @([Version]$installed)) }
  function Save-Update($found) { $updates.GetMethod('DownloadSetup', $any).Invoke($null, @($found, $null)) }

  & "$PSScriptRoot\make-release.ps1" -Key $key -Settings $settings -Folder $site -NoBuild | Out-Null
  $server = Start-Job { param($site, $port)
    $l = New-Object Net.Sockets.TcpListener ([Net.IPAddress]::Loopback), $port; $l.Start()
    while ($true) { $c = $l.AcceptTcpClient(); try { $s = $c.GetStream(); $r = New-Object IO.StreamReader $s
      $name = $r.ReadLine().Split(' ')[1].TrimStart('/'); if ($name -eq 'stop') { break }; while ($r.ReadLine()) { }
      $b = [IO.File]::ReadAllBytes("$site\$name"); $h = [Text.Encoding]::ASCII.GetBytes("HTTP/1.1 200 OK`r`nContent-Length: $($b.Length)`r`nConnection: close`r`n`r`n")
      $s.Write($h, 0, $h.Length); $s.Write($b, 0, $b.Length); $s.Flush() } catch { } finally { $c.Close() } } } -ArgumentList $site, $port
  for ($i = 0; $i -lt 100; $i++) { try { (New-Object Net.Sockets.TcpClient '127.0.0.1', $port).Close(); break } catch { Start-Sleep -Milliseconds 300 } }

  $found = Find-Update '9.9.8'
  Check 'finds the newer version of the release' ($found -and "$($found.Version)" -eq '9.9.9' -and $found.Url -ceq 'https://github.com/someone/asaan/releases/download/v9.9.9/AsaanSetup.exe')
  Check 'the newest version has no update' ($null -eq (Find-Update '9.9.9'))
  $found.Url = "http://127.0.0.1:$port/AsaanSetup.exe"
  $file = Save-Update $found
  Check 'downloads the setup' ((Get-FileHash $file).Hash -eq (Get-FileHash "$site\AsaanSetup.exe").Hash)
  Remove-Item $file; Remove-Item (Split-Path $file)
  [IO.File]::AppendAllText("$site\AsaanSetup.exe", 'x')
  Check 'refuses a changed setup' ((Get-Problem { Save-Update $found }) -like '*is damaged*')
  [IO.File]::WriteAllText("$site\update.txt", [IO.File]::ReadAllText("$site\update.txt").Replace('9.9.9', '9.9.10'))
  Check 'refuses changed update information' ((Get-Problem { Find-Update '9.9.8' }) -like '*not signed by the Asaan project*')
  & "$PSScriptRoot\make-key.ps1" -Key "$work\wrong.xml" -Settings (New-Item "$work\wrong.txt" -Value "address=`r`nkey=`r`n").FullName | Out-Null
  Check 'a wrong secret key makes no release' ((Get-Problem { & "$PSScriptRoot\make-release.ps1" -Key "$work\wrong.xml" -Settings $settings -Folder $site -NoBuild }) -like '*does not belong*')
} finally {
  if ($server) { try { (New-Object Net.WebClient).DownloadString("http://127.0.0.1:$port/stop") } catch { }; $server | Wait-Job -Timeout 10 | Out-Null; Remove-Job $server -Force }
  Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
}
if ($script:bad) { "$($script:bad) checks failed"; exit 1 }
'All update checks passed'
