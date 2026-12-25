# Runs databases.an, a program with four databases: one is down, and the file of another one is missing.
$ErrorActionPreference = 'Continue'
Set-Location "$PSScriptRoot\..\.."
Remove-Item build\databases -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force build\databases | Out-Null
$bad = 0; $env:ASAAN_CHECK_MEMORY = '1'
function Check([string]$name, [string]$text, [string]$want) { if ($text.Trim().Replace("`r", '') -ne $want.Trim().Replace("`r", '')) { "FAIL databases: $name`n  wanted: $want`n  got: $text"; $script:bad++ } }
[IO.File]::WriteAllText("$PWD\build\databases\make.an", @'
async fn go() fails {
  try await db.run(sql"create table things (id integer primary key autoincrement, title text not null)")
  try await db.run(sql"insert into things (title) values ('one'), ('two')")
}
try await go()
'@)
$env:DATABASE_URL = 'sqlite:build/databases/old.db'
Check 'make' (cmd /c 'build\asaan.exe run build\databases\make.an 2>&1' | Out-String) ''
$env:DATABASE_URL = 'sqlite:build/databases/app.db'; $env:OLD_DB = 'sqlite:build/databases/old.db'
Check 'tests' (cmd /c 'build\asaan.exe test tests\store\databases.an 2>&1' | Select-Object -Last 1 | Out-String) '1 passed, 0 failed'
# The program becomes a website after its first part, so it runs in the background and is stopped at the end.
cmd /c 'build\asaan.exe build tests\store\databases.an -o build\databases\site.exe 2>&1' | Out-Null
$port = Get-Random -Minimum 20000 -Maximum 40000; $env:PORT = "$port"
$site = Start-Process build\databases\site.exe -PassThru -NoNewWindow -RedirectStandardOutput build\databases\out.txt -RedirectStandardError build\databases\err.txt
try {
  for ($i = 0; $i -lt 60; $i++) { if ((Get-Content build\databases\out.txt -Raw) -match 'website is ready') { break }; Start-Sleep -Milliseconds 300 }
  Check 'program' ((Get-Content build\databases\out.txt -Raw) -replace '(?s)Your website is ready.*') @'
in the block: 2
2 2
3
stop 3
Database `oldShop`: `oldShop` cannot be changed inside `db.transaction`, because that can only undo changes of `db`. Do it before or after the block. Reading is fine
An earlier command in this transaction failed, so nothing more can run in it
2 3
server: Database `oldShop`: SQLite: no such table: notes
noConnection: Database `lost`: Could not connect to MySQL on this computer, port 1. Is it running?
true SQLite :0 app.db  1 true 
true SQLite :0 old.db  1 true 
false MySQL 127.0.0.1:1 shop x 0 false Database `lost`: Could not connect to MySQL on this computer, port 1. Is it running?
false SQLite :0 missing.db  0 false Database `gone`: There is no SQLite file with this name, or it cannot be opened: build/databases/missing.db
SQLite MySQL false true
'@
  $web = New-Object Net.WebClient
  $all = 1..24 | ForEach-Object { $c = New-Object Net.WebClient; $c.Headers['Content-Type'] = 'application/json'; $c.UploadStringTaskAsync("http://localhost:$port/add", "{`"title`":`"t$_`"}") }
  foreach ($t in $all) { if (-not $t.Wait(20000)) { 'FAIL databases: a request did not end'; $bad++ } }
  Check 'many visitors' $web.DownloadString("http://localhost:$port/things") '{"things":27,"notes":2}'
} catch { "FAIL databases: $_"; $bad++ } finally { if (-not $site.HasExited) { $site.Kill() } }
if (Test-Path build\databases\missing.db) { 'FAIL databases: a missing file was made'; $bad++ }
Remove-Item env:DATABASE_URL, env:OLD_DB, env:PORT, env:ASAAN_CHECK_MEMORY
if ($bad) { exit 1 }
'Tests with several databases passed'
