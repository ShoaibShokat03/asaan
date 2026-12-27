# Tests the files inside a setup without installing it: unpacks them to a folder with a space
# and uses only the C compiler that comes with them. Safe when Asaan is already installed.
param([Parameter(Mandatory)][string]$Version, [string]$Setup)
$ErrorActionPreference = 'Stop'
if (-not $Setup) { $Setup = "$(Split-Path $PSScriptRoot)\dist\AsaanSetup.exe" }
Add-Type -AssemblyName System.IO.Compression
$to = "$(Split-Path $PSScriptRoot)\build\test payload\John O'Neil"
if (Test-Path $to) { Remove-Item -LiteralPath $to -Recurse -Force }
New-Item -ItemType Directory -Force $to | Out-Null
# Loaded as bytes, so the setup file is not locked and does not run.
$stream = [Reflection.Assembly]::Load([IO.File]::ReadAllBytes($Setup)).GetManifestResourceStream('payload.bin')
$bytes = New-Object byte[] $stream.Length; [void]$stream.Read($bytes, 0, $bytes.Length)
Add-Type -Path "$PSScriptRoot\Small.cs"
$zip = New-Object IO.Compression.ZipArchive (New-Object IO.MemoryStream (, [Small]::Unpack($bytes)))
foreach ($e in $zip.Entries) {
  if (-not $e.Name) { continue }
  $file = Join-Path $to $e.FullName; New-Item -ItemType Directory -Force (Split-Path $file) | Out-Null
  $in = $e.Open(); $out = [IO.File]::Create($file); $in.CopyTo($out); $out.Close(); $in.Close()
}
$script:bad = 0
function Check([string]$name, [bool]$ok) { if ($ok) { "ok   $name" } else { "FAIL $name"; $script:bad++ } }
$env:Path = "$env:windir\System32;$env:windir"
[IO.File]::WriteAllText("$to\one line.an", 'print("hello")')
Check 'has no other C compiler' (-not (Get-Command gcc -ErrorAction SilentlyContinue))
Check "is version $Version" ((& "$to\asaan.exe" version) -eq "asaan $Version")
& "$to\asaan.exe" test "$to\samples\11-notes-website.an" | Out-Null; Check 'runs the tests of a website with a database' ($LASTEXITCODE -eq 0)
Check 'runs one line without main' ((& "$to\asaan.exe" run "$to\one line.an") -eq 'hello')
Check 'runs sample 1' (((& "$to\asaan.exe" run "$to\samples\01-hello.an") -join '|') -eq 'Hello Ali|Line 1|Line 2|Line 3')
& "$to\asaan.exe" build "$to\samples\02-functions.an" -o "$to\made app.exe" | Out-Null
Check 'builds a finished program' (@(& "$to\made app.exe")[0] -eq 'Total: 65.967')
# The website is ready in the setup, so nothing is built here.
$env:ASAAN_NO_BROWSER = '1'
$learn = Start-Process "$to\asaan.exe" -ArgumentList 'learn', '--port', '27396' -WorkingDirectory $env:windir -PassThru -WindowStyle Hidden
$page = ''
for ($i = 0; $i -lt 40 -and -not $page; $i++) { Start-Sleep -Milliseconds 250; try { $page = (New-Object Net.WebClient).DownloadString('http://localhost:27396/tutorials/16-windows-app') } catch { } }
if (-not $learn.HasExited) { Stop-Process -Id $learn.Id }
Check 'opens the website with asaan learn' ($page -match 'Your first Windows app')
Check 'has the licence' ((Test-Path -LiteralPath "$to\LICENSE") -and (Test-Path -LiteralPath "$to\LICENSE-PROGRAMS.md"))
Check 'has the guide' (Test-Path -LiteralPath "$to\GUIDE.md")
$links = @([regex]::Matches([IO.File]::ReadAllText("$to\GUIDE.md"), '\]\((?!https?:)([^)#]+)') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
$lost = @($links | Where-Object { -not (Test-Path -LiteralPath "$to\$_") })
Check "has every file that the guide links to ($($links.Count))" ($lost.Count -eq 0 -and (Test-Path -LiteralPath "$to\docs"))
$lost
if ($script:bad) { exit 1 }
'The files in the setup work'
