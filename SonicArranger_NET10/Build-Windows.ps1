[CmdletBinding()]
param([switch]$Standalone, [ValidateSet('win-x64','win-x86','win-arm64')] [string]$Runtime='win-x64')
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
function Invoke-Dotnet {
    & dotnet @args
    if ($LASTEXITCODE -ne 0) { throw "dotnet failed (exit $LASTEXITCODE): $args" }
}
$selfContained = $Standalone.IsPresent.ToString().ToLowerInvariant()
Invoke-Dotnet --info
Invoke-Dotnet build SonicConvert/SonicConvert.csproj -c Release
Invoke-Dotnet run --project SonicConvert/SonicConvert.csproj -c Release --no-build -- --self-test
$suffix = if ($Standalone) {'standalone'} else {'framework-dependent'}
$out = Join-Path $PSScriptRoot "artifacts/$Runtime-$suffix"
Invoke-Dotnet publish SonicConvert/SonicConvert.csproj -c Release -r $Runtime --self-contained $selfContained -o $out
Write-Host "Output: $out"
