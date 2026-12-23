# Can the compiler that we ship build programs with tasks, http.get and logins? Uses only that gcc.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
$to = "$PWD\build\bundle"
Remove-Item $to -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $to | Out-Null
& installer\bundle-gcc.ps1 -To "$to\gcc"
Copy-Item build\asaan.exe $to
$env:PATH = "$env:windir\System32"
$bad = 0
foreach ($file in 'tests\run\together.an', 'tests\async\users.an', 'samples\07-async.an', 'samples\12-private-notes.an') {
  & "$to\asaan.exe" build $file -o "$to\program.exe"
  if ($LASTEXITCODE) { "FAIL bundle: $file"; $bad++ }
}
"bundle: $bad failed"
exit $bad
