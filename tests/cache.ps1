# The kept runtime: several first runs at the same time, a broken file, and no folder to keep it in.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\.."
$top = "$PWD\build\cache-$(Get-Random)"; $bad = 0
New-Item -ItemType Directory -Force $top | Out-Null
[IO.File]::WriteAllText("$top\a.an", 'print(await file.exists("none.txt"))')
$old = $env:LOCALAPPDATA; $env:LOCALAPPDATA = $top
function Start-One([int]$n) { Start-Process build\asaan.exe "run `"$top\a.an`"" -PassThru -NoNewWindow -RedirectStandardOutput "$top\out$n" -RedirectStandardError "$top\err$n" }
function Test-One([int]$n, [string]$what) {
  $text = "$(Get-Content "$top\out$n" -Raw)$(Get-Content "$top\err$n" -Raw)".Trim()
  if ($text -ne 'false') { "FAIL cache: $what`: $text"; $script:bad++ }
}
$all = 1..3 | ForEach-Object { Start-One $_ }
$all | Wait-Process
1..3 | ForEach-Object { Test-One $_ 'three at the same time' }
$kept = @(Get-ChildItem "$top\Asaan\runtime")
if ($kept.Count -ne 1 -or -not (Test-Path "$($kept[0].FullName)\runtime.h.gch")) { "FAIL cache: wrong folders: $kept"; $bad++ }
$made = (Get-Item "$($kept[0].FullName)\runtime.h.gch").LastWriteTime
Start-One 4 | Wait-Process; Test-One 4 'used again'
if ((Get-Item "$($kept[0].FullName)\runtime.h.gch").LastWriteTime -ne $made) { 'FAIL cache: it was made again'; $bad++ }
[IO.File]::WriteAllText("$($kept[0].FullName)\runtime.h.gch", 'broken')
Start-One 5 | Wait-Process; Test-One 5 'a broken file'
$kept = @(Get-ChildItem "$top\Asaan\runtime")
if (-not (Test-Path "$($kept[0].FullName)\runtime.o")) { 'FAIL cache: the runtime is not made in advance'; $bad++ }
[IO.File]::WriteAllText("$($kept[0].FullName)\runtime.o", 'broken')
Start-One 7 | Wait-Process
if ("$(Get-Content "$top\out7" -Raw)".Trim() -ne 'false') { 'FAIL cache: a broken runtime.o'; $bad++ }
Remove-Item $kept[0].FullName -Recurse -Force
Start-One 5 | Wait-Process; Test-One 5 'made again after it'
$kept = @(Get-ChildItem "$top\Asaan\runtime")
# An old version is removed when a new one is made.
$ancient = "$top\Asaan\runtime\0000000000000000"
New-Item -ItemType Directory $ancient | Out-Null
[IO.File]::WriteAllText("$ancient\runtime.h", 'old'); (Get-Item "$ancient\runtime.h").LastWriteTime = (Get-Date).AddDays(-9)
Remove-Item $kept[0].FullName -Recurse -Force
Start-One 6 | Wait-Process; Test-One 6 'made again'
if (Test-Path $ancient) { 'FAIL cache: the old one is still there'; $bad++ }
# Only the newest 24 stay, but never one of the last hour is removed. Half-made ones count too, with what gcc left in them.
function Add-Old([string]$name, [int]$minutes, [string]$file = 'runtime.h') {
  $folder = New-Item -ItemType Directory "$top\Asaan\runtime\$name"
  [IO.File]::WriteAllText("$folder\$file", 'old'); (Get-Item "$folder\$file").LastWriteTime = (Get-Date).AddMinutes(-$minutes)
  $folder.LastWriteTime = (Get-Date).AddMinutes(-$minutes)
}
function Make-New([int]$n) {
  Get-ChildItem "$top\Asaan\runtime" | Where-Object { Test-Path "$($_.FullName)\runtime.o" } | Remove-Item -Recurse -Force
  Start-One $n | Wait-Process; Test-One $n 'made with many others'
  @(Get-ChildItem "$top\Asaan\runtime" | ForEach-Object Name | Where-Object { $_ -match '^(old|half|now)' } | Sort-Object)
}
1..30 | ForEach-Object { Add-Old ('old{0:d2}' -f $_) (100 + $_) }
Add-Old 'half-1' 500 'ccabc.s'
$left = Make-New 8
if ("$left" -ne "$(1..23 | ForEach-Object { 'old{0:d2}' -f $_ })") { "FAIL cache: these are left: $left"; $bad++ }
1..30 | ForEach-Object { Add-Old ('now{0:d2}' -f $_) 20 }
$left = Make-New 9
if ("$left" -ne "$(1..30 | ForEach-Object { 'now{0:d2}' -f $_ })") { "FAIL cache: these are left of the last hour: $left"; $bad++ }
$env:LOCALAPPDATA = "$top\missing\folder"
Start-One 7 | Wait-Process; Test-One 7 'no folder to keep it in'
$env:LOCALAPPDATA = $old
Remove-Item $top -Recurse -Force
if ($bad) { exit 1 }
'cache: all good'
