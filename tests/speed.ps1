# How long do the steps take? Best of 5, in milliseconds.
Set-Location "$PSScriptRoot\.."
$dir = "$PWD\build\speed"; New-Item -ItemType Directory -Force $dir | Out-Null
$b = New-Object Text.StringBuilder
for ($i = 0; $i -lt 416; $i++) {
  [void]$b.Append(@"
class Item$i {
  name: string
  var price: decimal = 9.99
  fn total(count: int): decimal { return this.price * decimal(count) }
}
fn work$i(n: int, names: [string]): string {
  let item = Item$i("item {n}")
  if n > 5 { item.price += 1.5 }
  for name in names { if name == item.name { return "{name} {item.total(n)}" } }
  return names.map((x) => "{x}-{n}").join(", ")
}
print(work$i($i, ["a", "b"]))

"@)
}
[IO.File]::WriteAllText("$dir\big.an", $b.ToString())
[IO.File]::WriteAllText("$dir\small.an", 'print("hi")')
[IO.File]::WriteAllText("$dir\web.an", "page `"/`" () allow public { text(`"hi`") }`nfail `"stop`"")
function Measure-Best([string]$name, [string]$arguments) {
  $best = 1..5 | ForEach-Object { (Measure-Command { cmd /c "build\asaan.exe $arguments >nul 2>&1" }).TotalMilliseconds } | Measure-Object -Minimum
  "{0,-28} {1,6:0} ms" -f $name, $best.Minimum
}
"lines: $((Get-Content $dir\big.an).Count)"
Measure-Best 'check, 5000 lines' "check $dir\big.an"
foreach ($no in '1', '') {
  $env:ASAAN_NO_CACHE = $no
  $label = if ($no) { 'runtime read again' } else { 'kept runtime' }
  foreach ($p in 'small', 'web', 'big') { Measure-Best "$p, $label" "run $dir\$p.an" }
}
