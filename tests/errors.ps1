# Checks the error tests whose name starts like this: errors.ps1 live
param([string]$Name)
Set-Location "$PSScriptRoot\.."
foreach ($file in Get-ChildItem tests\errors -Filter "$Name*.an") {
  $want = (Get-Content $file.FullName -TotalCount 1) -replace '^// expect: ', ''
  $text = cmd /c "build\asaan.exe check `"$($file.FullName)`" 2>&1" | Out-String
  if (-not $text.Contains($want)) { "FAIL $($file.Name): wanted: $want"; $text }
}
