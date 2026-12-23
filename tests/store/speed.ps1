# Prints the times for 10,000 inserts and 10,000 reads, without the time to start.
Set-Location "$PSScriptRoot\..\.."
New-Item -ItemType Directory -Force build\speed | Out-Null
Remove-Item build\speed\* -Force
$env:DATABASE_URL = 'sqlite:build/speed/app.db'; $env:ASAAN_CHECK_MEMORY = $null
cmd /c 'build\asaan.exe build tests\store\speed.an -o build\speed\speed.exe 2>&1'
foreach ($part in 'none', 'none', 'fill', 'look', 'look') {
  $env:PART = $part
  $t = Measure-Command { $script:out = & .\build\speed\speed.exe }
  "{0}: {1:n0} ms {2}" -f $part, $t.TotalMilliseconds, $out
}
