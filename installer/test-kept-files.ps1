# Tests that an update and an uninstall keep the samples and docs that were changed.
# Works only in a temporary folder: it installs nothing, and calls only the parts of Setup.cs that copy files.
$ErrorActionPreference = 'Stop'
$work = Join-Path ([IO.Path]::GetTempPath()) "asaan-kept-$PID"
New-Item -ItemType Directory -Force $work | Out-Null
$script:bad = 0
function Check([string]$name, [bool]$ok) { if ($ok) { "ok   $name" } else { "FAIL $name"; $script:bad++ } }
function Put([string]$name, [string]$text) { $f = "$work\$name"; New-Item -ItemType Directory -Force (Split-Path $f) | Out-Null; [IO.File]::WriteAllText($f, $text) }
function Text([string]$name) { if (Test-Path -LiteralPath "$work\$name") { [IO.File]::ReadAllText("$work\$name") } else { '(none)' } }
try {
  Put 'Config.cs' 'static class Config { public const string Version = "9.9.9", UpdateAddress = "", UpdateKey = ""; }'
  $csc = "$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
  & $csc /nologo /target:library "/out:$work\setup.dll" /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll /r:System.Windows.Forms.dll /r:System.Drawing.dll "$PSScriptRoot\Setup.cs" "$PSScriptRoot\Small.cs" "$PSScriptRoot\KeptRuntime.cs" "$work\Config.cs"
  if ($LASTEXITCODE) { throw 'Setup.cs does not compile' }
  $type = [Reflection.Assembly]::Load([IO.File]::ReadAllBytes("$work\setup.dll")).GetType('Installation')
  function Call([string]$name, [object[]]$inputs) { [void]$type.GetMethod($name, [Reflection.BindingFlags]'Static,NonPublic').Invoke($null, $inputs) }
  function Lists([string]$folder, [string[]]$names) { Call 'WriteLists' @("$work\$folder", [Collections.Generic.List[string]]$names) }

  foreach ($f in 'old', 'plain') {
    Put "$f\asaan.exe" 'program 1'; Put "$f\samples\a.an" 'a1'; Put "$f\samples\b.an" 'b1'; Put "$f\samples\c.an" 'c1'; Put "$f\docs\gone.md" 'g1'
    Lists $f @('asaan.exe', 'samples\a.an', 'samples\b.an', 'samples\c.an', 'docs\gone.md')
    Put "$f\samples\a.an" 'my a'; Put "$f\samples\a.old.an" 'older a'; Put "$f\samples\new.an" 'my new'; Put "$f\mine.txt" 'mine'
  }
  Remove-Item "$work\plain\installed-hashes.txt" # as an Asaan from before the hashes
  foreach ($f in 'next', 'next2') {
    Put "$f\asaan.exe" 'program 2'; Put "$f\samples\a.an" 'a2'; Put "$f\samples\b.an" 'b2'; Put "$f\samples\c.an" 'c1'; Put "$f\samples\new.an" 'shipped new'
    Lists $f @('asaan.exe', 'samples\a.an', 'samples\b.an', 'samples\c.an', 'samples\new.an')
  }
  Call 'KeepOtherFiles' @("$work\old", "$work\next")
  Check 'update: the new files are in place' ((Text 'next\samples\a.an') -eq 'a2' -and (Text 'next\asaan.exe') -eq 'program 2')
  Check 'update: a changed sample is kept and overwrites nothing' ((Text 'next\samples\a.old2.an') -eq 'my a' -and (Text 'next\samples\a.old.an') -eq 'older a')
  Check 'update: an unchanged sample is not kept' (-not (Test-Path "$work\next\samples\b.old.an") -and -not (Test-Path "$work\next\docs\gone.md"))
  Check 'update: an own file with the name of a new one is kept' ((Text 'next\samples\new.old.an') -eq 'my new' -and (Text 'next\samples\new.an') -eq 'shipped new')
  Check 'update: other own files are kept' ((Text 'next\mine.txt') -eq 'mine')
  Check 'update: the program itself is not kept' (-not (Test-Path "$work\next\asaan.old.exe"))

  Call 'KeepOtherFiles' @("$work\plain", "$work\next2")
  Check 'old list: what differs from the new file is kept' ((Text 'next2\samples\a.old2.an') -eq 'my a' -and (Text 'next2\samples\b.old.an') -eq 'b1')
  Check 'old list: what is the same is not kept' (-not (Test-Path "$work\next2\samples\c.old.an"))

  Call 'KeepChangedFiles' @(, "$work\old")
  Check 'uninstall: a changed sample gets another name' ((Text 'old\samples\a.old2.an') -eq 'my a' -and -not (Test-Path "$work\old\samples\a.an"))
  Check 'uninstall: unchanged files stay in the list to remove' ((Text 'old\samples\b.an') -eq 'b1' -and -not (Test-Path "$work\old\samples\b.old.an"))
}
finally { Remove-Item -LiteralPath $work -Recurse -Force }
if ($script:bad) { exit 1 }
'Changed samples and docs are kept'
