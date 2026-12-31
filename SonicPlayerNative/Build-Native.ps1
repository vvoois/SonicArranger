[CmdletBinding()]
param([ValidateSet('x64','ARM64')][string]$Platform='x64',[ValidateSet('Release','Debug')][string]$Configuration='Release')
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if(!(Test-Path $vswhere)){throw 'Visual Studio Installer / vswhere not found.'}
$required = @('Microsoft.Component.MSBuild','Microsoft.VisualStudio.Component.VC.Tools.x86.x64')
if ($Platform -eq 'ARM64') { $required += 'Microsoft.VisualStudio.Component.VC.Tools.ARM64' }
$msbuild = & $vswhere -latest -products '*' -version '[18.0,19.0)' -requires @required -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if(!$msbuild){throw 'Visual Studio 2026 C++ workload not found.'}
& $msbuild (Join-Path $root 'SonicPlayerNative.sln') /m /t:Build "/p:Configuration=$Configuration" "/p:Platform=$Platform"
if($LASTEXITCODE -ne 0){throw "MSBuild failed ($LASTEXITCODE)."}
$out=Join-Path $root "artifacts\$Platform\$Configuration"
Write-Host "Output: $out"
if($Platform -eq 'x64' -or [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString() -eq 'Arm64'){
 & (Join-Path $out 'SonicNativeCheck.exe') --self-test
 if($LASTEXITCODE -ne 0){throw 'Native self-test failed.'}
}
