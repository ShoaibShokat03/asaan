# Unpacks a finished setup into a temporary folder and compares every file with what was packed.
# It installs nothing.
param([string]$Setup)
$root = Split-Path $PSScriptRoot; if (-not $Setup) { $Setup = "$root\dist\AsaanSetup.exe" }
$to = "$root\build\unpacked"; if (Test-Path $to) { Remove-Item $to -Recurse -Force }
$type = [Reflection.Assembly]::LoadFile((Resolve-Path $Setup).Path).GetType('Installation')
$watch = [Diagnostics.Stopwatch]::StartNew()
[void]$type.GetMethod('Unpack', [Reflection.BindingFlags]'NonPublic,Static').Invoke($null, @($to, [Action[int, string]] { }))
$payload = (Resolve-Path "$root\build\installer\payload").Path; $bad = 0; $n = 0
foreach ($f in Get-ChildItem $payload -Recurse -File) {
  $n++; $other = $to + $f.FullName.Substring($payload.Length)
  if (-not (Test-Path -LiteralPath $other) -or (Get-FileHash -LiteralPath $other).Hash -ne (Get-FileHash -LiteralPath $f.FullName).Hash) { "FAIL $other"; $bad++ }
}
# Setup itself, its version, and its lists of files are not in the payload.
$own = 'AsaanSetup.exe', 'installed-files.txt', 'installed-hashes.txt', 'version.txt'
$extra = @(Get-ChildItem $to -Recurse -File | Where-Object { $name = $_.FullName.Substring($to.Length + 1); $own -notcontains $name -and -not (Test-Path -LiteralPath "$payload\$name") }).Count
$missing = @($own | Where-Object { -not (Test-Path "$to\$_") }).Count
if ($n -lt 100 -or $bad -or $extra -or $missing) { "FAIL $n files, $bad wrong, $extra extra, $missing missing"; exit 1 }
"All $n files in the setup are right (unpacked in $($watch.ElapsedMilliseconds) ms)"
