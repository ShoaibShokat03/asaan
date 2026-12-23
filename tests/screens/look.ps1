# Runs a program, and shows a page of it with its JavaScript: look.ps1 file.an [path]
param([string]$File, [string]$Path = '/', [int]$Port = 21700)
Set-Location "$PSScriptRoot\..\.."
& build\asaan.exe build $File -o build\look.exe
if ($LASTEXITCODE) { exit 1 }
$env:PORT = $Port; $env:ASAAN_CHECK_MEMORY = 1
$p = Start-Process build\look.exe -PassThru -NoNewWindow
Start-Sleep -Milliseconds 700
node -e "(async()=>{const at='http://127.0.0.1:$Port',h=await(await fetch(at+'$Path')).text();console.log(h);const a=/src=.([^ ]*app.js)/.exec(h);if(a)console.log(await(await fetch(at+a[1])).text());await fetch(at+'/-stop').catch(()=>{})})()"
if (-not $p.WaitForExit(3000)) { $p.Kill() }
