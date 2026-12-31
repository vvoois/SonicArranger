#Requires -Version 7.0
# Build local packages only; this script never publishes to a feed.
[CmdletBinding()]
param([ValidateSet('Net10','Legacy','Both')][string]$Target = 'Net10')
$ErrorActionPreference = 'Stop'
$out = Join-Path $PSScriptRoot 'artifacts/nuget'
New-Item -ItemType Directory -Force -Path $out | Out-Null
function Pack-Library([string]$Directory) {
    Push-Location $Directory
    try {
        & dotnet pack 'SonicArranger/SonicArranger.csproj' -c Release -o $out
        if ($LASTEXITCODE -ne 0) { throw "dotnet pack failed ($LASTEXITCODE)" }
    } finally { Pop-Location }
}
if ($Target -in @('Net10','Both')) { Pack-Library (Join-Path $PSScriptRoot 'SonicArranger_NET10') }
if ($Target -in @('Legacy','Both')) { Pack-Library $PSScriptRoot }
Write-Host "Local packages: $out (no upload performed)"
