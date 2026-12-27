# Starts programs one after another on the same SQLite file, to test how tables change with their classes.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
Remove-Item build\store -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force build\store | Out-Null
$script:bad = 0; $script:count = 0
# A real server instead of SQLite: tests\servers\test.mjs sets its address, and makes the databases.
function Get-Base([string]$name) { if ($env:ASAAN_TEST_SERVER) { "$env:ASAAN_TEST_SERVER/store_$name" } else { "sqlite:build/store/$name.db" } }
$env:DATABASE_URL = Get-Base 'app'; $env:ASAAN_CHECK_MEMORY = '1'
function Save([string]$name, [string]$code) { [IO.File]::WriteAllText("$PWD\build\store\$name.an", $code) }
function Run([string]$name, [string]$code, [string]$want) {
  $script:count++; $name = $name.Replace(' ', '-')
  Save $name $code
  $text = (cmd /c "build\asaan.exe run build\store\$name.an 2>&1" | Out-String)
  if ($text -notmatch $want) { "FAIL store: $name"; "  wanted: $want"; "  got: $text"; $script:bad++ }
}
$people = "class Person {`n  id: int`n  name: string`n}`ntable people of Person { id: auto }`n"

function Notes([string]$fields, [string]$table) { "$people`nclass Note {`n  id: int`n$fields`n}`ntable notes of Note {`n  id: auto`n$table`n}`n" }
$main = { param($body) "`nasync fn go() fails {`n$body`n}`nawait go() catch err { print(err.message) }`n" }

Run 'first' ((Notes "  personId: int`n  text: string`n  old: int = 7" '  personId: references people') + (& $main @'
  let ali = try await db.insert<Person>(name: "Ali")
  for i in 1..3 { try await db.insert<Note>(personId: ali.id, text: "note {i}") }
  try await db.delete<Note>(3)
  print("made {try await db.count<Note>()}")
'@)) '^made 2'
$list = & $main '  for note in try await db.all<Note>() { print(json.text(note)) }'
Run 'same' ((Notes "  personId: int`n  text: string`n  old: int = 7" '  personId: references people') + $list) '"text":"note 1"'
# New fields: with a default value, with ?, and filled by itself. New rules, and an index.
Run 'add' ((Notes "  personId: int`n  text: string`n  old: int = 7`n  price: decimal = 2.5`n  label: string?`n  mood: string? = `"it's`"`n  tags: [string] = [`"a`"]`n  createdAt: string" "  personId: references people`n  text: unique, max 20`n  createdAt: now, index, max 30") + $list) '"text":"note 1","old":7,"price":"2.5","label":null,"mood":"it''s","tags":\["a"\],"createdAt":"20'
Run 'ids are not used again' ((Notes "  personId: int`n  text: string`n  old: int = 7`n  price: decimal = 2.5" "  personId: references people`n  label: removed`n  mood: removed`n  tags: removed`n  createdAt: removed") + (& $main '  print("id {(try await db.insert<Note>(personId: 1, text: "note 4")).id}")')) '^id 4'
# Dangerous changes stop, and leave everything as it was.
Run 'no value' ((Notes "  personId: int`n  text: string`n  old: int = 7`n  price: decimal = 2.5`n  size: int" '  personId: references people') + $list) 'has rows, but they have no value for the new column `size`'
Run 'lost field' ((Notes "  personId: int`n  text: string`n  old: int = 7" '  personId: references people') + $list) 'has the column `price`, but the class has no such field. Nothing was deleted[\s\S]*price: removed'
Run 'other type' ((Notes "  personId: int`n  text: int`n  old: int = 7`n  price: decimal = 2.5" '  personId: references people') + $list) 'column `text` of table `notes` has another type now'
Run 'other type in decimal' ((Notes "  personId: int`n  text: decimal`n  old: int = 7`n  price: decimal = 2.5" '  personId: references people') + $list) 'was a `string` before|has another type now'
Run 'too long' ((Notes "  personId: int`n  text: string`n  old: int = 7`n  price: decimal = 2.5" "  personId: references people`n  text: max 3") + $list) 'do not fit the new rules of its class, so nothing was changed'
Run 'wrong reference' ((Notes "  personId: int`n  text: string`n  old: int = 7`n  price: decimal = 2.5" "  personId: references people`n  old: references people") + $list) 'point to missing rows, so nothing was changed'
Run 'not unique' ((Notes "  personId: int`n  text: string`n  old: int = 7`n  price: decimal = 2.5" "  personId: references people`n  unique(personId, old)") + $list) 'already has rows with the same values'
Run 'still there' ((Notes "  personId: int`n  text: string`n  old: int = 7`n  price: decimal = 2.5" '  personId: references people') + $list) '"text":"note 1","old":7,"price":"2.5"\}[\s\S]*note 2[\s\S]*note 4'
# A new name, and a column that may go.
Run 'rename' ((Notes "  personId: int`n  body: string`n  price: decimal = 2.5" "  personId: references people`n  body: was text`n  old: removed") + $list) '\{"id":1,"personId":1,"body":"note 1","price":"2.5"\}'
Run 'people are still there' ((Notes "  personId: int`n  body: string`n  price: decimal = 2.5" "  personId: references people`n  body: was text`n  old: removed") + (& $main '  print("{try await db.count<Person>()} {try await db.count<Note>()}")  await db.delete<Person>(1) catch err { print(err.message) }'.Replace('  await', "`n  await"))) '^1 3\s+This row points'
# Changes run once, in order, before the tables are compared.
$changes = "change `"1 bigger`" { try await db.run(sql`"update notes set price = price * 2 where 1 = 1`") }`nchange `"2 longer`" {`n  let n = try await db.count<Note>()`n  try await db.run(sql`"update notes set body = body || {`"!{n}`"} where 1 = 1`")`n}`n"
$body = Notes "  personId: int`n  body: string`n  price: float = 2.5" "  personId: references people"
Run 'change of another type' ($body + $list) 'another type'
$body = Notes "  personId: int`n  body: string`n  price: decimal = 2.5" "  personId: references people"
Run 'changes' ($body + $changes.Replace('price * 2', "{decimal(9)}") + $list) '"body":"note 1!3","price":"9"'
Run 'changes only once' ($body + $changes.Replace('price * 2', "{decimal(9)}") + $list) '"body":"note 1!3","price":"9"'
Run 'a change that fails' ($body + "change `"3 good`" { try await db.run(sql`"update notes set body = 'x' where 1 = 1`") }`nchange `"4 bad`" {`n  try await db.run(sql`"update notes set price = 1 where 1 = 1`")`n  try await db.run(sql`"update missing set a = 1 where 1 = 1`")`n}`n" + $list) 'The change "4 bad" did not work: (SQLite: no such table: missing|PostgreSQL: relation "missing" does not exist|MySQL: Table .*missing. doesn.t exist)'
# In MySQL every step is saved alone, so the good one stays. The bad one leaves nothing behind.
$my = $env:ASAAN_TEST_SERVER -like 'mysql*'
Run 'the good one was undone too' ($body + $list) $(if ($my) { '"body":"x","price":"9"' } else { '"body":"note 1!3","price":"9"' })
if ($my) { Run 'back again' ($body + "change `"5 back`" {`n  try await db.run(sql`"update notes set body = {`"note 1!3`"} where id = 1`")`n}`n" + $list) '"body":"note 1!3"' }
Run 'a change that waits' ($body + "async fn touch() fails {`n  await sleep(5)`n  try await db.run(sql`"update notes set body = body where 1 = 1`")`n}`nchange `"4 waits`" {`n  try await all(touch(), touch())`n  print(`"waited`")`n}`n" + $list) 'waited[\s\S]*"body":"note 1!3"'
# A new database is made in its last form, so changes are skipped.
$env:DATABASE_URL = Get-Base 'new'
Run 'new database' ($body + $changes + (& $main '  print("new {try await db.count<Note>()}")')) '^new 0'
# A copy while the program works. It never overwrites.
$env:DATABASE_URL = Get-Base 'app'
if (-not $env:ASAAN_TEST_SERVER) { # only a file can be copied
Run 'backup' ($body + (& $main "  try await db.backup(`"build/store/copy.db`")`n  print(`"copied`")`n  try await db.backup(`"build/store/copy.db`")")) '^copied\s+The file for the backup already exists'
$env:DATABASE_URL = 'sqlite:build/store/copy.db'
Run 'the copy works' ($body + $list) '"body":"note 1!3"'
}

# A time was milliseconds in an `int` before. A new field with `now` is filled for old rows.
$env:DATABASE_URL = Get-Base 'time'
$day = { param($type, $more) "class Day {`n  id: int`n  at: $type`n$more`n}`ntable days of Day {`n  id: auto`n  at: now`n$(if ($more) { '  madeAt: now' })`n}`n" }
Run 'int with now' ((& $day int '') + (& $main '  try await db.insert<Day>(at: 1767225600000)  print("saved")'.Replace('  print', "`n  print"))) '^saved'
Run 'int becomes time' ((& $day time '  madeAt: time') + (& $main '  for d in try await db.all<Day>() { print("{d.at.year()} {d.madeAt > d.at} {json.text(d.at)}") }')) '^2026 true "2026-01-01T00:00:00'
Run 'time becomes text' ((& $day string '') + (& $main '  print("no")')) 'has another type now'

# New rules for old columns: they really work, and go away again.
$env:DATABASE_URL = Get-Base 'rules'
$add = { param($text, $id) "  await db.insert<Note>(personId: $id, text: $text) catch err { print(err.kind) }" }
$long = '"x".repeat(900)'
Run 'no rules' ((Notes "  personId: int`n  text: string" '') + (& $main "  try await db.insert<Person>(name: `"Ali`")`n$(& $add '"a"' 1)`n$(& $add '"b"' 1)`n  print(`"{try await db.count<Note>()}`")")) '^2\s*$'
Run 'three new rules' ((Notes "  personId: int`n  text: string" "  personId: references people`n  text: unique, max 5") + (& $main "$(& $add '"a"' 1)`n$(& $add '"c"' 77)`n  await db.run(sql`"update notes set text = {`"123456`"} where id = 1`") catch err { print(err.kind) }`n  print(`"{try await db.count<Note>()}`")")) '^duplicate\s+reference\s+refused\s+2\s*$'
Run 'the same rules again' ((Notes "  personId: int`n  text: string" "  personId: references people`n  text: unique, max 5") + (& $main "$(& $add '"a"' 1)")) '^duplicate\s*$'
Run 'a longer max' ((Notes "  personId: int`n  text: string" "  personId: references people`n  text: unique, max 700") + (& $main "$(& $add '"123456"' 1)`n$(& $add '"a"' 1)")) '^duplicate\s*$'
Run 'a max above 768' ((Notes "  personId: int`n  text: string" "  personId: references people`n  text: max 800") + (& $main "$(& $add '"a"' 1)`n  print(`"{try await db.count<Note>()}`")")) '^4\s*$'
Run 'an even longer max' ((Notes "  personId: int`n  text: string" "  personId: references people`n  text: max 1000") + (& $main "$(& $add $long 1)`n  print(`"{try await db.count<Note>()}`")")) '^5\s*$'
Run 'no rules any more' ((Notes "  personId: int`n  text: string" '') + (& $main "$(& $add '"x".repeat(5000)' 77)`n$(& $add '"a"' 1)`n  print(`"{try await db.count<Note>()}`")")) '^7\s*$'
Run 'rows that do not fit unique' ((Notes "  personId: int`n  text: string" '  personId: unique') + $list) 'same values|already exists'

# Four programs start at the same time on an old database. The change runs once, and every row is there.
$env:DATABASE_URL = if ($env:ASAAN_TEST_SERVER) { Get-Base 'app' } else { 'sqlite:build/store/copy.db' }
Save 'race' ((Notes "  personId: int`n  body: string`n  price: decimal = 2.5`n  extra: int = 3" "  personId: references people") + "change `"5 once`" { try await db.run(sql`"update notes set body = body || '+' where 1 = 1`") }`n" + (& $main '  for i in 1..50 { try await db.transaction { try await db.insert<Person>(name: "p{i}") } }'))
cmd /c 'build\asaan.exe build build\store\race.an 2>&1' | Out-Null
$exe = Get-ChildItem . -Recurse -Filter race.exe | Select-Object -First 1
$all = 1..4 | ForEach-Object { $p = Start-Process $exe.FullName -PassThru -NoNewWindow -RedirectStandardOutput "build\store\out$_.txt" -RedirectStandardError "build\store\err$_.txt"; $null = $p.Handle; $p }
$all | ForEach-Object { $_.WaitForExit() }
$script:count++
$text = (Get-Content build\store\out?.txt, build\store\err?.txt -Raw) -join ''
if ($text.Trim() -or ($all | Where-Object ExitCode)) { "FAIL store: four at the same time: $text"; $script:bad++ }
Run 'after the race' ((Notes "  personId: int`n  body: string`n  price: decimal = 2.5`n  extra: int = 3" "  personId: references people") + (& $main '  print("{try await db.count<Person>()} {(try await db.one<Note>(1))?.body ?? ""}")')) '^201 note 1!3\+\s'
if ($exe) { Remove-Item $exe.FullName }
if (-not $env:ASAAN_TEST_SERVER) { # quick questions of SQLite, see tests\store\direct.an
  $env:DATABASE_URL = Get-Base 'direct'
  Run 'direct' ([IO.File]::ReadAllText("$PWD\tests\store\direct.an")) '^small 5500\s+heavy 45000150000\s+mixed 4000107975\s+together 200 200 200 60 125000250000\s+inside last\s+count 121\s*$'
}
$env:DATABASE_URL = Get-Base 'conditions'
Run 'conditions' ([IO.File]::ReadAllText("$PWD\tests\store\conditions.an")) '^1 .+lpha\s+2 beta_100%\s+2\s+1\s+1\s+2\s+0\s+1\s+2\s+Gamma\s+false\s+true\s+38.25 2.25 12.5 6 7.5\s+2\s+1\s*$'
foreach ($name in 'related', 'save') { # the whole answer is in a file
  $env:DATABASE_URL = Get-Base $name; $script:count++
  $want = [IO.File]::ReadAllText("$PWD\tests\store\$name.out").Replace("`r", '').Trim()
  $got = (cmd /c "build\asaan.exe run tests\store\$name.an 2>&1" | Out-String).Replace("`r", '').Trim()
  if ($got -ne $want) { "FAIL store: $name"; "  wanted: $want"; "  got: $got"; $script:bad++ }
}
$env:DATABASE_URL = if ($env:ASAAN_TEST_SERVER) { Get-Base 'fuzz' } else { 'sqlite::memory:' }
$text = (cmd /c "node tests\store\where-fuzz.mjs 5 3 2>&1" | Out-String); $script:count++
if ($LASTEXITCODE) { "FAIL store: where-fuzz: $text"; $script:bad++ }
"$($script:count - $script:bad) of $script:count store tests passed"
Remove-Item env:DATABASE_URL, env:ASAAN_CHECK_MEMORY
foreach ($part in 'owner', 'together', 'databases' | Where-Object { -not $env:ASAAN_TEST_SERVER -or $_ -ne 'databases' }) { # databases.ps1 needs files
  powershell -NoProfile -ExecutionPolicy Bypass -File "tests\store\$part.ps1"
  if ($LASTEXITCODE) { $script:bad++ }
}
if ($script:bad) { exit 1 }
