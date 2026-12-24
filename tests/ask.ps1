# input(...): answers from a file, from another program, and from a real console, and the end of the input.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\.."
$dir = "$PWD\build\ask"; New-Item -ItemType Directory -Force $dir | Out-Null
$env:ASAAN_CHECK_MEMORY = '1'
$script:bad = 0; $utf8 = New-Object Text.UTF8Encoding $false
function Check([string]$name, [bool]$ok, $detail) { if (-not $ok) { "FAIL ask: $name`n$detail"; $script:bad++ } }
$name = -join [char[]](0x639, 0x644, 0x6CC, 0x20, 0xD83D, 0xDE00)
$program = "let name = input(`"Your name? `")`nlet age = try int.parse(input(`"Age? `"))`nprint(`"{name.length} {name} {age + 1}`")`n"
[IO.File]::WriteAllText("$dir\two.an", $program)
[IO.File]::WriteAllText("$dir\tasks.an", $program + "await sleep(1)`nvar n = 0`nfor i in 1..5000 { n += i }`nprint(n)`n")
[IO.File]::WriteAllText("$dir\hidden.an", "fn who(): string { return input(`"Who? `") }`napi GET `"/`" () allow public { who() }`ntest `"t`" { print(who()) }`n")
foreach ($p in 'two', 'tasks') { cmd /c "build\asaan.exe build $dir\$p.an -o $dir\$p.exe 2>&1" | Out-Null; if ($LASTEXITCODE) { "FAIL ask: $p does not build"; exit 1 } }
function Run([string]$program, [string]$text, [byte[]]$bytes) {
  if (-not $bytes) { $bytes = $utf8.GetBytes($text) }
  [IO.File]::WriteAllBytes("$dir\in.txt", $bytes)
  cmd /c "$program < $dir\in.txt > $dir\out.txt 2>&1"
  $script:code = $LASTEXITCODE
  [IO.File]::ReadAllText("$dir\out.txt").Replace("`r", '')
}
$right = "Your name? Age? 5 $name 42`n"
$r = Run "$dir\two.exe" "$name`r`n41`r`n"; Check 'a file with Windows lines' ($r -ceq $right) $r
$r = Run "$dir\two.exe" "$([char]0xFEFF)$name`n41"; Check 'a mark at the start, and no line end at the end' ($r -ceq $right) $r
$r = Run 'build\asaan.exe run build\ask\two.an' "$name`n41`n"; Check 'through asaan run' ($r -ceq $right) $r
$r = Run "$dir\tasks.exe" "$name`n41`n"; Check 'in a program with tasks' ($r -ceq "$($right)12502500`n") $r
$r = Run "$dir\two.exe" "`n7`n"; Check 'an empty answer' ($r -ceq "Your name? Age? 0  8`n") $r
$r = Run "$dir\two.exe" "$('x' * 100000)`n1`n"; Check 'a long answer' ($r.Length -gt 100000 -and $r.Contains('100000 xxx')) $r.Length
$r = Run "$dir\two.exe" "Ali`n"; Check 'the end of the input' ($code -eq 1 -and $r.Contains('The input has ended, so `input` gets no answer') -and $r.Contains('line 2')) $r
$r = Run "$dir\two.exe" '' ([byte[]](0xFF, 0xE9, 10)); Check 'not UTF-8' ($code -eq 1 -and $r.Contains('This input is not UTF-8 text')) $r
$r = Run "build\asaan.exe test $dir\hidden.an" "Ali`n"; Check 'in a function that a test uses' ($code -eq 1 -and $r.Contains('`input` cannot be used in a test')) $r
gcc -Wall -Wextra -o "$dir\type.exe" tests\ask.c
if ($LASTEXITCODE) { 'FAIL ask: ask.c does not build'; exit 1 }
foreach ($p in 'two', 'tasks') {
  Start-Process "$dir\type.exe" "$dir\$p.exe $dir\console.txt" -Wait -WindowStyle Hidden
  $r = [IO.File]::ReadAllText("$dir\console.txt").Replace("`r", ''); Check "a real console, $p" ($r.StartsWith("Your name? Age? 5 $name 5`n")) $r
}
Start-Process "$dir\type.exe" "$dir\two.exe $dir\console.txt end" -Wait -WindowStyle Hidden
$r = [IO.File]::ReadAllText("$dir\console.txt"); Check 'Ctrl+Z in a console' ($r.Contains('The input has ended')) $r
# One mistake must give one message.
$r = cmd /c "build\asaan.exe check tests\errors\void-result.an 2>&1" | Out-String; Check 'void gives one message' (([regex]::Matches($r, 'Error:')).Count -eq 1) $r
if ($script:bad) { exit 1 }
'ask: all good'
