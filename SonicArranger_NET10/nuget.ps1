#Requires -Version 7.0
# Pack the .NET 10 fork under its own NuGet identity; no upload.
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot '../nuget.ps1') -Target Net10
