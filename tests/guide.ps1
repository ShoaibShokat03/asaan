# Runs every program in GUIDE.md and compares it with the output written under it. Then checks
# that each common mistake is really refused, and that the finished program works.
param([string]$Asaan, [string]$Guide)
$root = Split-Path $PSScriptRoot
if (-not $Asaan) { $Asaan = "$root\build\asaan.exe" }
if (-not $Guide) { $Guide = "$root\GUIDE.md" }
[Console]::OutputEncoding = New-Object Text.UTF8Encoding $false
$text = [IO.File]::ReadAllText($Guide).Replace("`r", ''); $bad = 0; $n = 0
$blocks = [regex]::Matches($text, '(?s)```js\n(.*?)```(?:\n\n```output\n(.*?)```)?')
foreach ($m in $blocks) {
  $n++; $file = "$root\build\guide-$n.an"; [IO.File]::WriteAllText($file, $m.Groups[1].Value)
  if (-not $m.Groups[2].Success) { "FAIL program $n has no output in the guide"; $bad++; continue }
  $out = @(& $Asaan run $file) -join "`n"
  if ($LASTEXITCODE -or $out -cne $m.Groups[2].Value.TrimEnd("`n")) { "FAIL program ${n}: $out"; $bad++ }
  if ($m.Groups[1].Value -match '(?m)^test ') { & $Asaan test $file | Out-Null; if ($LASTEXITCODE) { "FAIL tests in program $n"; $bad++ } }
}
foreach ($m in [regex]::Matches($text, '(?s)```js website\n(.*?)```')) {
  $sites++; $file = "$root\build\guide-site-$sites.an"; [IO.File]::WriteAllText($file, $m.Groups[1].Value)
  $out = & $Asaan test $file; if ($LASTEXITCODE) { "FAIL website ${sites}: $out"; $bad++ }
}
$readme = "$root\README.md"
if (Test-Path $readme) {
  [IO.File]::WriteAllText("$root\build\readme-site.an", [regex]::Match([IO.File]::ReadAllText($readme).Replace("`r", ''), '(?s)```js\n(.*?)```').Groups[1].Value)
  $out = & $Asaan check "$root\build\readme-site.an"; if ($LASTEXITCODE) { "FAIL the program in README.md: $out"; $bad++ }
}
if ($n -lt 5) { "FAIL only $n programs found"; $bad++ }
$ErrorActionPreference = 'Continue'
$wrong = 'echo "hi"', '$name = "Ali"', 'count = 5', "print('hi')", "let name = `"Ali`"`nprint(`"Hi `" + name)", "let a = 1`nprint(a === 1)", "var i = 1`ni++"
$i = 0
foreach ($w in $wrong) {
  $i++; $file = "$root\build\guide-wrong-$i.an"; [IO.File]::WriteAllText($file, "$w`n")
  $e = cmd /c "`"$Asaan`" check `"$file`" 2>&1"
  if ($LASTEXITCODE -ne 1) { "FAIL this mistake was not refused: $w"; $bad++ } elseif ($env:SHOW_MISTAKES) { $e }
}
if ($bad) { exit 1 }
"All $n programs and $sites websites in the guide work as written there, and all $i mistakes are refused"
