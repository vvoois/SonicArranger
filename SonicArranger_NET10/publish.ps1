#Requires -Version 7.0
# Local .NET 10 converter/player archives, with license files.
[CmdletBinding()]
param([switch]$Standalone, [ValidateSet('win-x64','win-arm64','win-x86')][string]$Runtime = 'win-x64')
$ErrorActionPreference = 'Stop'
if (!$IsWindows) { throw 'This wrapper is for Windows. Use the root publish.ps1 for other hosts.' }
$platform = if ($Runtime -eq 'win-arm64') {'ARM64'} elseif ($Runtime -eq 'win-x86') {'x86'} else {'x64'}
& (Join-Path $PSScriptRoot '../publish.ps1') -Target Net10 -Platform $platform -Standalone:$Standalone
