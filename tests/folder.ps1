# Things that need their own folder: the .env file, and imports that go through a link.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\.."
$exe = "$PWD\build\asaan.exe"; $bad = 0
$top = "$PWD\build\folder-$(Get-Random)"
New-Item -ItemType Directory -Force "$top\app\parts", "$top\other" | Out-Null
function Write-Text([string]$path, [string]$text) { [IO.File]::WriteAllText("$top\$path", $text) }
function Test-Program([string]$name, [string]$arguments, [string]$want) {
  $out = (cmd /c "`"$exe`" $arguments 2>&1" | Out-String)
  if (-not $out.Contains($want)) { "FAIL folder: $name. Wanted: $want"; $out; $script:bad++ }
}
Write-Text 'app\env.an' 'print(env("ASAAN_NAME") ?? "none")'
Write-Text 'app\file.an' "import { a } from `"./parts/a.an`"`nprint(a())"
Write-Text 'app\folder.an' "import { a } from `"./link/a.an`"`nprint(a())"
Write-Text 'app\parts\a.an' 'export fn a(): string { return "from a" }'
Write-Text 'other\a.an' 'export fn a(): string { return "from the other folder" }'
Set-Location "$top\app"
Test-Program 'no .env' 'run env.an' 'none'
Write-Text 'app\.env' "# a comment`nASAAN_NAME=`"from the file`"`n"
Test-Program '.env' 'run env.an' 'from the file'
$env:ASAAN_NAME = 'from the system'
Test-Program 'system first' 'run env.an' 'from the system'
Remove-Item env:ASAAN_NAME
Write-Text 'app\.env' "ASAAN_NAME"
Test-Program 'wrong .env' 'run env.an' '.env'
Test-Program 'import' 'run file.an' 'from a'
Test-Program 'import with a full path' "run `"$top\app\file.an`"" 'from a'
cmd /c "mklink /J link ..\other" | Out-Null
Test-Program 'import through a link' 'run folder.an' 'this is a link to another place'
# The settings of a website come from the same places.
Write-Text 'app\web.an' "class Note {`n  id: int`n}`ntable notes of Note {`n  id: auto`n}`napi GET `"/`" (): string allow public { return `"hi`" }"
Write-Text 'app\.env' "DATABASE_URL=sqlite:from-env.db`nPORT=abc"
Test-Program 'PORT from .env' 'run web.an' 'The setting PORT must be a number'
if (-not (Test-Path "$top\app\from-env.db")) { 'FAIL folder: DATABASE_URL from .env'; $bad++ }
Write-Text 'app\.env' "DATABASE_URL=sqlite:from-env.db`nPORT=21999`nHOST=1.2.3.4"
Test-Program 'HOST from .env' 'run web.an' 'could not start on port 21999'
$env:PORT = '70000'
Test-Program 'PORT from the system first' 'run web.an' 'The setting PORT must be a number'
Remove-Item env:PORT
Remove-Item "$top\app\.env"
Set-Location $top
Test-Program 'import from another folder' 'run app\file.an' 'from a'
cmd /c "mklink /J app2 app" | Out-Null
Test-Program 'main file in a linked folder' 'run app2\file.an' 'from a'
cmd /c "rmdir app\link & rmdir app2"
Set-Location "$PSScriptRoot\.."
Remove-Item $top -Recurse -Force
if ($bad) { exit 1 }
'folder: all good'
