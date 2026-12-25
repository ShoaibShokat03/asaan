# Makes the three files of a release in the folder dist: AsaanSetup.exe, update.txt and update.txt.sig.
# Put all three in one GitHub release with the tag v1.2.3. It sends nothing by itself.
# -NoBuild signs the setup that is already in dist.
param([string]$Key = "$env:USERPROFILE\.asaan\release-key.xml", [string]$Settings = "$PSScriptRoot\update-settings.txt",
  [string]$Folder = "$(Split-Path $PSScriptRoot)\dist", [switch]$NoBuild)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path $Key)) { throw "There is no secret key at $Key. Copy it from the PC where make-key.ps1 made it." }
$text = [IO.File]::ReadAllText($Settings)
$address = [regex]::Match($text, '(?m)^address=(.*)$').Groups[1].Value.Trim(); $public = [regex]::Match($text, '(?m)^key=(.*)$').Groups[1].Value.Trim()
if ($address -notmatch '^https://github\.com/[^/]+/[^/]+/releases/latest/download/update\.txt$') { throw 'The address in update-settings.txt is not correct' }
$rsa = New-Object Security.Cryptography.RSACryptoServiceProvider; $rsa.PersistKeyInCsp = $false
$rsa.FromXmlString([IO.File]::ReadAllText($Key))
if ($rsa.PublicOnly -or $rsa.ToXmlString($false) -cne $public) { throw 'This secret key does not belong to the key in update-settings.txt, so nobody could use the update' }

$setup = "$Folder\AsaanSetup.exe"
if (-not $NoBuild) { & "$PSScriptRoot\build-installer.ps1" -Output $setup -Settings $Settings }
$version = (Get-Item $setup).VersionInfo.FileVersion
if ($version -notmatch '^(\d+\.\d+\.\d+)(\.0)?$') { throw "The version of the setup is not correct: '$version'" }
$version = $Matches[1]
$url = $address -replace '/latest/download/update\.txt$', "/download/v$version/AsaanSetup.exe"
$bytes = [Text.Encoding]::UTF8.GetBytes("version=$version`nurl=$url`nsha256=$((Get-FileHash $setup -Algorithm SHA256).Hash)`n")
[IO.File]::WriteAllBytes("$Folder\update.txt", $bytes)
[IO.File]::WriteAllText("$Folder\update.txt.sig", [Convert]::ToBase64String($rsa.SignData($bytes, 'SHA256')))
"Ready in ${Folder}: AsaanSetup.exe, update.txt and update.txt.sig"
"Put all three in one GitHub release with the tag v$version, and mark it as the latest release."
