#Requires -Version 7.0
# Local, license-inclusive release archives. No GitHub/NuGet upload.
# Requires PowerShell 7+, dotnet for managed targets, VS2026 for Windows C++.
[CmdletBinding()]
param(
    [ValidateSet('Net10','Legacy','Native','DesktopSDK','All')][string]$Target = 'Net10',
    [ValidateSet('x64','ARM64','x86')][string]$Platform = 'x64',
    [switch]$Standalone
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$out = Join-Path $root 'artifacts/publish'
New-Item -ItemType Directory -Force -Path $out | Out-Null
if ($Platform -eq 'x86' -and (!$IsWindows -or $Target -in @('Native','DesktopSDK','All'))) { throw 'x86 is supported only for Windows managed targets; native packages use x64 or ARM64.' }
$arch = $Platform.ToLowerInvariant()
$rid = if ($IsWindows) { "win-$arch" } elseif ($IsLinux) { "linux-$arch" } elseif ($IsMacOS) { "osx-$arch" } else { throw 'Unsupported host OS' }
# Invoke external tools with checked exit codes (also on older PowerShell 7).
function Invoke-Checked([string]$Command, [string[]]$Arguments) {
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Command failed ($LASTEXITCODE): $Arguments" }
}
function New-Stage([string]$Name) {
    $path = Join-Path $out "$Name-stage"
    # Only remove the dedicated staging directory; never touch source/bin trees.
    if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Recurse -Force }
    New-Item -ItemType Directory -Path $path | Out-Null
    return $path
}
function Write-Archive([string]$Stage, [string]$Name, [string[]]$Required) {
    foreach ($file in $Required) {
        if (!(Test-Path -LiteralPath (Join-Path $Stage $file) -PathType Leaf)) { throw "Distribution incomplete: $file" }
    }
    # On Unix tar preserves executable bits; Windows ZIP includes entire staged tree.
    if ($IsWindows) {
        $archive = Join-Path $out "$Name.zip"
        if (Test-Path -LiteralPath $archive) { Remove-Item -LiteralPath $archive -Force }
        [System.IO.Compression.ZipFile]::CreateFromDirectory($Stage, $archive)
    } else {
        $archive = Join-Path $out "$Name.tar.gz"
        Invoke-Checked 'tar' @('-czf', $archive, '-C', $Stage, '.')
    }
    Write-Host "Created $archive"
}
function Publish-Managed([string]$Directory, [string]$Project, [string]$Label, [bool]$NAudio) {
    $mode = if ($Standalone) {'standalone'} else {'framework-dependent'}
    $name = "$Project-$Label-$rid-$mode"
    $stage = New-Stage $name
    Push-Location $Directory
    try {
        Invoke-Checked 'dotnet' @('publish', "$Project/$Project.csproj", '-c', 'Release', '-r', $rid, '--self-contained', $Standalone.IsPresent.ToString().ToLowerInvariant(), '-o', $stage)
    } finally { Pop-Location }
    $exe = if ($IsWindows) { "$Project.exe" } else { $Project }
    $required = @($exe, 'LICENSE.txt')
    if ($NAudio) { $required += 'ThirdPartyLicenses/NAudio-LICENSE.txt' }
    # Package full output, including runtime notices for standalone builds.
    Write-Archive $stage $name $required
}
function Publish-NativePlayer {
    if (!$IsWindows) { throw 'SonicPlayer Native GUI requires Windows / Visual Studio 2026.' }
    & (Join-Path $root 'SonicPlayerNative/Build-Native.ps1') -Platform $Platform -Configuration Release
    $name = "SonicPlayer-Native-$arch-vs2026"
    $stage = New-Stage $name
    $bin = Join-Path $root "SonicPlayerNative/artifacts/$Platform/Release"
    foreach ($file in @('SonicPlayer.exe','SonicNativeCheck.exe','LICENSE','LICENSES-LH.md')) {
        Copy-Item -LiteralPath (Join-Path $bin $file) -Destination $stage
    }
    Write-Archive $stage $name @('SonicPlayer.exe','SonicNativeCheck.exe','LICENSE','LICENSES-LH.md')
}
function Publish-DesktopSDK {
    $name = "SonicPlayback-Desktop-$rid"
    if ($IsWindows) { $name += '-vs2026' }
    $stage = New-Stage $name
    $build = Join-Path $out "$name-build"
    $source = Join-Path $root 'SDK/multi-C'
    $cmakeArgs = @('-S',$source,'-B',$build,'-DSAP_BUILD_TESTS=ON','-DSAP_BUILD_SHARED=ON','-DSAP_STATIC_MSVC_RUNTIME=ON')
    if ($IsWindows) { $cmakeArgs += @('-G','Visual Studio 18 2026','-A',$Platform,'-T','v145') }
    elseif ($IsMacOS) {
        $macArch = if ($Platform -eq 'ARM64') {'arm64'} else {'x86_64'}
        $cmakeArgs += @('-DCMAKE_BUILD_TYPE=Release',"-DCMAKE_OSX_ARCHITECTURES=$macArch")
    } else {
        $machine = & uname -m
        if (($Platform -eq 'ARM64' -and $machine -ne 'aarch64') -or ($Platform -eq 'x64' -and $machine -ne 'x86_64')) { throw 'For Linux SDK cross-compilation use a CMake toolchain; this packaging script expects a matching host.' }
        $cmakeArgs += '-DCMAKE_BUILD_TYPE=Release'
    }
    Invoke-Checked 'cmake' $cmakeArgs
    Invoke-Checked 'cmake' @('--build',$build,'--config','Release','--parallel')
    $hostArch = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
    if ($hostArch -ieq $Platform -or ($IsWindows -and $hostArch -eq 'Arm64' -and $Platform -eq 'x64')) {
        Invoke-Checked 'ctest' @('--test-dir',$build,'-C','Release','--output-on-failure')
    } else { Write-Warning 'Cross-target SDK: executable tests skipped; run on target hardware before distribution.' }
    Invoke-Checked 'cmake' @('--install',$build,'--config','Release','--prefix',$stage)
    Write-Archive $stage $name @('include/SonicPlayback.h','share/SonicPlayback/LICENSE','share/SonicPlayback/LICENSES-LH.md')
}
if ($Target -in @('Net10','All')) {
    $dir = Join-Path $root 'SonicArranger_NET10'
    Publish-Managed $dir 'SonicConvert' 'Net10' $false
    if ($IsWindows) { Publish-Managed $dir 'SonicPlayer' 'Net10' $true }
}
if ($Target -eq 'Legacy') { Publish-Managed $root 'SonicConvert' 'Net6' $false }
if ($Target -eq 'Native' -or ($Target -eq 'All' -and $IsWindows)) { Publish-NativePlayer }
if ($Target -in @('DesktopSDK','All')) { Publish-DesktopSDK }
