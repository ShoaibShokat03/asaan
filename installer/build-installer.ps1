# Makes dist\AsaanSetup.exe. Needs gcc, and the C# compiler that is part of Windows.
# -Testing is only for test-installer.ps1: it allows updates from this PC itself.
param([string]$Version, [string]$Output, [string]$Settings, [switch]$Testing)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
if (-not $Output) { $Output = "$root\dist\AsaanSetup.exe" }
if (-not $Settings) { $Settings = "$PSScriptRoot\update-settings.txt" }
$csc = "$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$work = "$root\build\installer"; $payload = "$work\payload"
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem, System.Drawing

$normal = [regex]::Match([IO.File]::ReadAllText("$root\src\asaan.h"), 'LANG_VERSION "([0-9.]+)"').Groups[1].Value
if (-not $Version) { $Version = $normal }
if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "The version must look like 1.2.3, not '$Version'" }
$env:EXTRA_FLAGS = if ($Version -ne $normal) { "-DLANG_VERSION=\`"$Version\`"" } else { '' }
$env:NO_PAUSE = '1'
cmd /c "`"$root\build.bat`""
if ($LASTEXITCODE) { throw 'The compiler did not build' }
$env:EXTRA_FLAGS = ''

if (Test-Path $payload) { Remove-Item $payload -Recurse -Force }
New-Item -ItemType Directory -Force $payload, "$payload\samples", (Split-Path $Output) | Out-Null
Copy-Item "$root\build\asaan.exe" $payload
Copy-Item "$root\GUIDE.md", "$root\AI-GUIDE.md", "$root\RULES.md", "$root\LICENSE", "$root\LICENSE-PROGRAMS.md" $payload
Copy-Item "$root\docs" "$payload\docs" -Recurse
Copy-Item "$root\editor" "$payload\editor" -Recurse
# The website of Asaan, ready to run for `asaan learn`.
New-Item -ItemType Directory -Force "$payload\website" | Out-Null
cmd /c "`"$root\build\asaan.exe`" build `"$root\website\site.an`" -o `"$payload\website\learn.exe`""
if ($LASTEXITCODE) { throw 'The website did not build' }
# Only samples that this version can run.
foreach ($s in Get-ChildItem "$root\samples" -Filter *.an) {
  $old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
  cmd /c "`"$root\build\asaan.exe`" check `"$($s.FullName)`" >nul 2>&1"
  if ($LASTEXITCODE) { throw "The sample $($s.Name) does not pass asaan check" }
  Copy-Item $s.FullName "$payload\samples"
  $ErrorActionPreference = $old
}
# The package of sample 31.
Copy-Item "$root\samples\asaan.json" "$payload\samples"
Copy-Item "$root\samples\packages", "$root\samples\31-prices" "$payload\samples" -Recurse
if (Test-Path "$work\gcc") { Remove-Item "$work\gcc" -Recurse -Force }
& "$PSScriptRoot\bundle-gcc.ps1" -To "$work\gcc"
Copy-Item "$work\gcc" "$payload\gcc" -Recurse
if (Test-Path "$work\payload.zip") { Remove-Item "$work\payload.zip" }
[IO.Compression.ZipFile]::CreateFromDirectory($payload, "$work\payload.zip", 'NoCompression', $false)
Add-Type -Path "$PSScriptRoot\Small.cs"
[IO.File]::WriteAllBytes("$work\payload.bin", [Small]::Pack([IO.File]::ReadAllBytes("$work\payload.zip")))

$text = [IO.File]::ReadAllText($Settings)
$address = [regex]::Match($text, '(?m)^address=(.*)$').Groups[1].Value.Trim(); $key = [regex]::Match($text, '(?m)^key=(.*)$').Groups[1].Value.Trim()
if ("$address$key" -match '["\\\r\n]') { throw 'The update settings have characters that are not allowed' }
"static class Config { public const string Version = `"$Version`", UpdateAddress = `"$address`", UpdateKey = `"$key`"; }" | Out-File "$work\Config.cs" -Encoding utf8

$options = '/nologo', '/warn:4', '/optimize+', '/target:winexe', "/out:$Output", "/win32icon:$PSScriptRoot\icon\asaan.ico", "/win32manifest:$PSScriptRoot\setup.manifest",
  "/resource:$work\payload.bin,payload.bin", '/r:System.IO.Compression.dll', '/r:System.IO.Compression.FileSystem.dll'
if ($Testing) { $options += '/define:TESTING' }
& $csc $options "$PSScriptRoot\Setup.cs" "$PSScriptRoot\Small.cs" "$PSScriptRoot\KeptRuntime.cs" "$work\Config.cs"
if ($LASTEXITCODE) { throw 'The setup program did not build' }
"Made $Output, version $Version, $([Math]::Round((Get-Item $Output).Length / 1MB, 1)) MB"
