[CmdletBinding()]
param([switch]$Standalone,[ValidateSet('win-x64','win-arm64','win-x86')][string]$Runtime='win-x64')
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
$selfContained=$Standalone.IsPresent.ToString().ToLowerInvariant()
$suffix=if ($Standalone) {'standalone'} else {'framework-dependent'}
$out=Join-Path $PSScriptRoot "artifacts/player-$Runtime-$suffix"
& dotnet publish SonicPlayer/SonicPlayer.csproj -c Release -r $Runtime --self-contained $selfContained -o $out
if ($LASTEXITCODE -ne 0) { throw "Player publish failed (exit $LASTEXITCODE)" }
Write-Host "Player: $out\SonicPlayer.exe"
