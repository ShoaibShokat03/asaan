# Runs every example in docs\words.md. They must all work.
Set-Location "$PSScriptRoot\.."
$text = [IO.File]::ReadAllText("$PWD\docs\words.md").Replace("`r", ''); $bad = 0; $n = 0
$work = "$PWD\build\words-doc"; New-Item -ItemType Directory -Force $work | Out-Null
$asaan = "$PWD\build\asaan.exe"; Push-Location $work
[IO.File]::WriteAllText("$work\answers.txt", "Ali`n30`n")
foreach ($m in [regex]::Matches($text, '(?s)```js(?: ask)?\n(.*?)```')) {
  $n++; [IO.File]::WriteAllText("$work\$n.an", $m.Groups[1].Value)
  "--- example $n"; cmd /c "`"$asaan`" run $n.an < answers.txt 2>&1"; if ($LASTEXITCODE) { "FAIL example $n"; $bad++ }
}
Pop-Location
"$n examples, $bad bad"; if ($bad -or -not $n) { exit 1 }
