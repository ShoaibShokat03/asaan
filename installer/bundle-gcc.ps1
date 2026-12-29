# Copies only the parts of gcc that Asaan uses. It asks gcc which files it opens, so the
# list is always right, and then follows the DLLs each program needs.
param([string]$To)
$ErrorActionPreference = 'Continue'
$root = Split-Path $PSScriptRoot
$gcc = (Resolve-Path (Join-Path (Split-Path (Get-Command gcc).Source) '..')).Path
# The gcc of an installed Asaan is already the small one, with its licences: take all of it.
if (-not (Get-Command objdump -ErrorAction SilentlyContinue)) {
  if (-not (Test-Path "$gcc\ABOUT.txt") -or -not (Test-Path "$gcc\licenses")) { throw 'A full gcc with ld and objdump is needed, or the one of an installed Asaan' }
  Copy-Item $gcc $To -Recurse
  "Bundled the gcc of the installed Asaan: $(@(Get-ChildItem $To -Recurse -File).Count) files"
  return
}
$machine = (gcc -dumpmachine); $version = (gcc -dumpfullversion)
$inner = "libexec\gcc\$machine\$version"

function Add-File([string]$path) {
  $full = [IO.Path]::GetFullPath($path)
  if (-not $full.StartsWith("$gcc\", 'OrdinalIgnoreCase')) { return }
  $target = Join-Path $To $full.Substring($gcc.Length + 1)
  if (Test-Path -LiteralPath $target) { return }
  New-Item -ItemType Directory -Force (Split-Path $target) | Out-Null
  Copy-Item -LiteralPath $full $target
}

# A test program that includes every part of the runtime.
$probe = "$root\build\probe.c"
$code = @()
# db.h includes the three database drivers itself.
foreach ($h in 'runtime', 'library', 'json', 'task', 'http', 'db', 'values', 'std', 'library_std', 'web', 'auth', 'login', 'client', 'keyboard', 'args', 'cache', 'email', 'image', 'pdf') { if (Test-Path "$root\runtime\$h.h") { $code += "#include `"../runtime/$h.h`"" } }
# And every header of Windows and C that some part of the runtime names, also in the parts that are not in the list above.
$named = Get-ChildItem "$root\runtime" -Recurse -Filter *.h | Select-String '^\s*#\s*include\s*<([\w./]+)>' | ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique
$code = @('#define SECURITY_WIN32') + $code # security.h asks for it
foreach ($h in $named) { $code += "#if __has_include(<$h>)", "#include <$h>", '#endif' }
$code += 'int main(void) { return 0; }'
[IO.File]::WriteAllLines($probe, $code)
$link = @(); if (Test-Path "$root\runtime\http.h") { $link += '-lws2_32' }
if (Test-Path "$root\runtime\std.h") { $link += '-lbcrypt' }
if (Test-Path "$root\runtime\fetch.h") { $link += '-lsecur32' }
$log = cmd /c "gcc -std=gnu11 -w -H -Wl,-t -Wl,--stack,67108864 -o `"$root\build\probe.exe`" `"$probe`" $link 2>&1"
if ($LASTEXITCODE) { $log; throw 'The test program did not compile' }
foreach ($line in $log) {
  $path = ($line -replace '^\.+ ', '').Trim()
  # gcc cannot find this optional file when the folder name has a space, so it is left out.
  if ($path -like '*default-manifest.o') { continue }
  if ($path -match '^[A-Za-z]:' -and (Test-Path -LiteralPath $path)) { Add-File $path }
}

$programs = "bin\gcc.exe", "$inner\cc1.exe", "$inner\collect2.exe", "$inner\lto-wrapper.exe", "$inner\liblto_plugin.dll", "$machine\bin\as.exe", "$machine\bin\ld.exe"
$queue = New-Object Collections.Queue
foreach ($p in $programs) { Add-File "$gcc\$p"; $queue.Enqueue("$To\$p") }
while ($queue.Count) {
  $file = $queue.Dequeue(); $folder = Split-Path $file
  foreach ($line in (objdump -p $file)) {
    if ($line -notmatch 'DLL Name: (.+)$') { continue }
    $dll = $Matches[1].Trim()
    if ((Test-Path "$folder\$dll") -or -not (Test-Path "$gcc\bin\$dll")) { continue }
    Copy-Item "$gcc\bin\$dll" $folder
    $queue.Enqueue("$folder\$dll")
  }
}
New-Item -ItemType Directory -Force "$To\licenses" | Out-Null
Copy-Item "$PSScriptRoot\licenses\*" "$To\licenses"
if (Test-Path "$gcc\version_info.txt") { Copy-Item "$gcc\version_info.txt" $To }
$binutils = ((ld --version)[0] -split ' ')[-1]
@"
This folder holds a small, unchanged part of GCC $version and binutils $binutils for Windows (MinGW-w64).
They are free software under the GNU GPL, version 3 or later. The texts are in the folder licenses.

Source code:
  GCC          https://ftp.gnu.org/gnu/gcc/gcc-$version/
  binutils     https://ftp.gnu.org/gnu/binutils/
  MinGW-w64    https://www.mingw-w64.org
  The other libraries (GMP, MPFR, MPC, ISL, zlib, zstd) and the builder are in version_info.txt.

The programs that you make with Asaan are yours: the GCC Runtime Library Exception allows that.
"@ | Out-File "$To\ABOUT.txt" -Encoding utf8
$size = [int]((Get-ChildItem $To -Recurse -File | Measure-Object Length -Sum).Sum / 1MB)
"Bundled gcc: $size MB in $(@(Get-ChildItem $To -Recurse -File).Count) files"
