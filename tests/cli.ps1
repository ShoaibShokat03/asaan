# Tests the command line itself: names, folders, exit codes and safety.
$ErrorActionPreference = 'Continue'
$root = Split-Path $PSScriptRoot; $asaan = "$root\build\asaan.exe"
$urdu = -join ([char[]](0x633, 0x644, 0x627, 0x645))
$t = "$root\build\cli test"; $u = "$t\$urdu"
New-Item -ItemType Directory -Force $u, "$t\planted" | Out-Null
$script:bad = 0
function Check([string]$name, [bool]$ok, $detail) { if ($ok) { "ok   $name" } else { "FAIL $name`n     $detail"; $script:bad++ } }
function Invoke-Asaan([string]$arguments, [string]$folder = $t) {
  $i = New-Object Diagnostics.ProcessStartInfo $asaan, $arguments
  $i.UseShellExecute = $false; $i.WorkingDirectory = $folder; $i.RedirectStandardOutput = $i.RedirectStandardError = $true
  $i.StandardOutputEncoding = $i.StandardErrorEncoding = [Text.Encoding]::UTF8
  $p = [Diagnostics.Process]::Start($i); $e = $p.StandardError.ReadToEndAsync(); $o = $p.StandardOutput.ReadToEnd(); $p.WaitForExit()
  [pscustomobject]@{ Code = $p.ExitCode; Out = $o; Err = $e.Result }
}
$temp = [IO.Path]::GetTempPath(); $before = @(Get-ChildItem $temp -Directory -Filter 'asaan-*' | ForEach-Object Name)
$hello = "fn main() { print(`"hi`") }`n"
[IO.File]::WriteAllText("$t\ok.an", $hello); [IO.File]::WriteAllText("$u\$urdu.an", $hello); [IO.File]::WriteAllText("$t\planted\ok.an", $hello)
[IO.File]::WriteAllText("$t\stops.an", "fn main() {`n  var x = 0`n  print(div(1, x))`n}`n")
[IO.File]::WriteAllText("$t\wrong.an", "fn main() { print(nope) }`n")

$r = Invoke-Asaan 'run ok.an'; Check 'runs in a folder with a space' ($r.Code -eq 0 -and $r.Out -eq "hi`n") $r
$r = Invoke-Asaan "run `"$u\$urdu.an`""; Check 'runs a file with an Urdu name' ($r.Code -eq 0 -and $r.Out -eq "hi`n") $r
$r = Invoke-Asaan "build $urdu.an" $u; Check 'builds with an Urdu name' ($r.Code -eq 0 -and (Test-Path "$u\$urdu.exe")) $r
$r = Invoke-Asaan 'stops.an'; Check 'shows help for a wrong command' ($r.Code -eq 2) $r
$r = Invoke-Asaan 'run stops.an'; Check 'a program error gives exit code 1 and the line' ($r.Code -eq 1 -and $r.Err -match 'line 3') $r
$r = Invoke-Asaan 'run wrong.an'; Check 'a mistake gives exit code 1' ($r.Code -eq 1 -and $r.Err -match 'nope') $r
$r = Invoke-Asaan 'run missing.an'; Check 'a missing file is explained' ($r.Code -eq 2 -and $r.Err -match 'Cannot open the file') $r
$r = Invoke-Asaan 'build ok.an -o nofolder\app'; Check 'a bad output folder is explained' ($r.Code -eq 2 -and $r.Err -match 'Cannot write the file' -and $r.Err -notmatch 'mistake in the') $r
[IO.File]::WriteAllText("$t\planted\fake.c", "#include <stdio.h>`nint main(void) { puts(`"PLANTED`"); return 0; }`n")
gcc -o "$t\planted\gcc.exe" "$t\planted\fake.c"
$r = Invoke-Asaan 'run ok.an' "$t\planted"; Check 'never runs a gcc.exe from the current folder' ($r.Code -eq 0 -and $r.Out -eq "hi`n") $r
$old = $env:Path; $env:Path = ".;$env:windir\System32"
$r = Invoke-Asaan 'run ok.an' "$t\planted"; $env:Path = $old; Check 'explains a missing C compiler' ($r.Code -eq 2 -and $r.Err -match 'C compiler' -and $r.Out -notmatch 'PLANTED') $r
$left = @(Get-ChildItem $temp -Directory -Filter 'asaan-*' | ForEach-Object Name | Where-Object { $before -notcontains $_ })
Check 'leaves no temporary folders' ($left.Count -eq 0) ($left -join ', ')
if ($script:bad) { "$($script:bad) command line tests failed"; exit 1 }
'All command line tests passed'
