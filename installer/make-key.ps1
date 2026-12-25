# Makes the secret key that signs updates, once for the whole project, and writes its public half in update-settings.txt.
# Keep the secret file outside the repository, and keep a copy. Without it, no installed Asaan accepts an update any more.
param([string]$Key = "$env:USERPROFILE\.asaan\release-key.xml", [string]$Settings = "$PSScriptRoot\update-settings.txt")
$ErrorActionPreference = 'Stop'
$Key = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Key)
if ($Key.StartsWith((Split-Path $PSScriptRoot) + '\', 'OrdinalIgnoreCase')) { throw 'Keep the secret key outside the repository' }
if (Test-Path $Key) { throw "There is already a key: $Key" }
$text = [IO.File]::ReadAllText($Settings)
if ($text -match '(?m)^key=\S') { throw 'update-settings.txt already has a key. Copy its secret file from the PC where it was made. With another key, installed programs refuse all updates.' }
New-Item -ItemType Directory -Force (Split-Path $Key) | Out-Null
$rsa = New-Object Security.Cryptography.RSACryptoServiceProvider 3072; $rsa.PersistKeyInCsp = $false
[IO.File]::WriteAllText($Key, '')
icacls $Key /inheritance:r /grant:r "*$([Security.Principal.WindowsIdentity]::GetCurrent().User.Value):F" | Out-Null # only for this Windows user
if ($LASTEXITCODE) { Remove-Item $Key; throw 'The key file could not be protected' }
[IO.File]::WriteAllText($Key, $rsa.ToXmlString($true))
[IO.File]::WriteAllText($Settings, [regex]::Replace($text, '(?m)^key=[ \t]*', "key=$($rsa.ToXmlString($false))"))
"Made the secret key: $Key"
'Copy it to a safe place, such as a USB stick. Never send it to anybody, and never put it in Git.'
