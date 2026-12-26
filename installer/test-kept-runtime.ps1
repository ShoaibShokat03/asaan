# The kept runtime with the C compiler that comes with Asaan, in a folder with a space, and its removal by Uninstall.
# It installs nothing.
$ErrorActionPreference = 'Continue'
$root = Split-Path $PSScriptRoot; $t = "$root\build\kept runtime"; $bad = 0
function Check([string]$name, [bool]$ok, $detail) { if ($ok) { "ok   $name" } else { "FAIL $name`: $detail"; $script:bad++ } }
if (Test-Path $t) { Remove-Item -LiteralPath $t -Recurse -Force }
New-Item -ItemType Directory -Force "$t\app", "$t\local" | Out-Null
& "$PSScriptRoot\bundle-gcc.ps1" -To "$t\app\gcc"
Copy-Item "$root\build\asaan.exe" "$t\app"
[IO.File]::WriteAllText("$t\file.an", 'print(await file.exists("none.txt"))')
$path = $env:Path; $local = $env:LOCALAPPDATA; $cc = $env:ASAAN_CC
$env:Path = "$env:windir\System32;$env:windir"; $env:LOCALAPPDATA = "$t\local"; $env:ASAAN_CC = $null
try {
  Check 'has no other C compiler' (-not (Get-Command gcc -ErrorAction SilentlyContinue))
  foreach ($time in 'first', 'second') {
    $out = & "$t\app\asaan.exe" run "$t\file.an" 2>&1 | Out-String
    Check "a program with files, $time run" ($out.Trim() -eq 'false') $out
  }
  # A test of a website with logins needs the crypto library of Windows, sockets and the database.
  $out = & "$t\app\asaan.exe" test "$root\samples\11-notes-website.an" 2>&1 | Out-String
  Check 'a website' ($LASTEXITCODE -eq 0) $out
  [IO.File]::WriteAllText("$t\login.an", [IO.File]::ReadAllText("$root\samples\12-private-notes.an") + "`ntest `"hash`" { expect(1 + 1 == 2) }`n")
  $env:DATABASE_URL = 'sqlite:' + "$t\login.db".Replace('\', '/')
  $out = & "$t\app\asaan.exe" test "$t\login.an" 2>&1 | Out-String
  Check 'a website with logins' ($LASTEXITCODE -eq 0) $out
  Remove-Item env:DATABASE_URL
  $kept = @(Get-ChildItem "$t\local\Asaan\runtime" -Directory)
  Check 'one kept runtime for each kind' ($kept.Count -eq 3 -and @($kept | Where-Object { (Test-Path "$($_.FullName)\runtime.h.gch") -and (Test-Path "$($_.FullName)\runtime.o") }).Count -eq 3) ($kept.Name -join ', ')
} finally { $env:Path = $path; $env:LOCALAPPDATA = $local; $env:ASAAN_CC = $cc }

Add-Type -Path "$PSScriptRoot\KeptRuntime.cs"
New-Item -ItemType Directory "$t\local\Asaan\runtime\mine" | Out-Null; [IO.File]::WriteAllText("$t\local\Asaan\runtime\mine\runtime.h", 'mine')
[KeptRuntime]::Remove("$t\local")
Check 'uninstall removes it, and nothing else' ((@(Get-ChildItem "$t\local" -Recurse).Name -join ',') -eq 'Asaan,runtime,mine,runtime.h') (@(Get-ChildItem "$t\local" -Recurse).Name -join ',')
Remove-Item "$t\local\Asaan\runtime\mine" -Recurse -Force; New-Item -ItemType Directory "$t\local\Asaan\runtime\0123456789abcdef-12" | Out-Null
[KeptRuntime]::Remove("$t\local"); [KeptRuntime]::Remove("$t\local"); [KeptRuntime]::Remove("$t\none"); [KeptRuntime]::Remove('')
Check 'and then its empty folders' (-not (Test-Path "$t\local\Asaan"))
if ($bad) { exit 1 }
'kept runtime: all good'
