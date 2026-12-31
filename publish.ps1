#Requires -Version 7.0
# Local, license-inclusive release archives and optional GitHub release notes.
# No GitHub/NuGet upload or tag creation.
# Requires PowerShell 7+, dotnet for managed targets, VS2026 for Windows C++.
[CmdletBinding()]
param(
    [ValidateSet('Net10','Legacy','Native','DesktopSDK','All')][string]$Target = 'Net10',
    [ValidateSet('x64','ARM64','x86')][string]$Platform = 'x64',
    [switch]$Standalone,
    # Optional release tag; this labels the package, not the compiled assembly version.
    [ValidatePattern('^[A-Za-z0-9][A-Za-z0-9._-]{0,78}[A-Za-z0-9]$')][string]$ReleaseTag,
    # Optional Markdown changelog, inserted into the generated release description.
    [string]$NotesFile
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$out = Join-Path $root 'artifacts/publish'
$assetOut = $out
$repository = 'https://github.com/vvoois/SonicArranger'
$sourceCommit = ''
$notesText = ''
$builtUtc = [DateTime]::UtcNow.ToString('yyyy-MM-ddTHH:mm:ssZ')
if ($NotesFile -and !$ReleaseTag) { throw '-NotesFile requires -ReleaseTag.' }
if ($NotesFile) { $notesText = Get-Content -LiteralPath $NotesFile -Raw -Encoding utf8 }
if ($ReleaseTag -and ($ReleaseTag.Contains('..') -or $ReleaseTag -match '^(?i:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\.|$)' -or $ReleaseTag.EndsWith('.lock', [StringComparison]::OrdinalIgnoreCase))) {
    throw 'Release tag is not safe as a directory or Git ref.'
}
# Run Git in the source checkout, independently of the caller's working directory.
function Get-GitText([string[]]$Arguments) {
    $result = & git -C $root @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Git failed ($LASTEXITCODE): $Arguments" }
    return ($result -join "`n").Trim()
}
function Assert-ReleaseSource {
    if (!$ReleaseTag) { return }
    if (Get-GitText @('status','--porcelain','--untracked-files=all')) {
        throw 'Release builds require a clean Git working tree. Commit intended changes first.'
    }
    if ((Get-GitText @('rev-parse','HEAD')) -ne $sourceCommit) {
        throw 'HEAD changed during the release build.'
    }
    $existingTag = Get-GitText @('tag','--list',$ReleaseTag)
    if ($existingTag -and (Get-GitText @('rev-parse',"refs/tags/${ReleaseTag}^{commit}")) -ne $sourceCommit) {
        throw "Local tag $ReleaseTag refers to a different commit. Choose a new tag or check out the correct commit."
    }
}
if ($ReleaseTag) {
    $sourceCommit = Get-GitText @('rev-parse','HEAD')
    Assert-ReleaseSource
    $assetOut = Join-Path $out "releases/$ReleaseTag"
    # Keep temporary build trees outside the upload directory.
    $out = Join-Path $out "work/$ReleaseTag"
    New-Item -ItemType Directory -Force -Path $assetOut | Out-Null
    $commitFile = Join-Path $assetOut 'BUILD-COMMIT.txt'
    if (Test-Path -LiteralPath $commitFile -PathType Leaf) {
        if ((Get-Content -LiteralPath $commitFile -Raw).Trim() -ne $sourceCommit) {
            throw "Release directory already contains a different source commit: $assetOut"
        }
    } else {
        if (@(Get-ChildItem -LiteralPath $assetOut -Force).Count -gt 0) {
            throw "Nonempty release directory has no source-commit record: $assetOut"
        }
        Set-Content -LiteralPath $commitFile -Value $sourceCommit -Encoding utf8NoBOM
    }
    # Invalidate old release metadata until this invocation succeeds completely.
    foreach ($metadata in @('RELEASE-NOTES.md','SHA256SUMS.txt')) {
        $old = Join-Path $assetOut $metadata
        if (Test-Path -LiteralPath $old) { Remove-Item -LiteralPath $old -Force }
    }
}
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
# Every distribution is self-describing, including untagged local builds.
function Write-PackageReadme([string]$Stage, [string]$Title, [string[]]$Instructions) {
    $tagLabel = if ($ReleaseTag) { $ReleaseTag } else { 'Local build (not tagged)' }
    $commitLabel = if ($sourceCommit) { $sourceCommit } else { 'Not recorded for an untagged build' }
    $lines = @(
        "# $Title", '',
        "Release: $tagLabel", '',
        "Source commit: $commitLabel", '',
        "Target: $rid / Release", '',
        'Independently maintained extension of Pyrdacor''s SonicArranger.', '',
        '## Getting started', ''
    ) + $Instructions + @(
        '', '## Project and support', '',
        "- Source: $repository", "- Releases: $repository/releases", "- Issues: $repository/issues", '',
        '## Licensing', '',
        'MIT; original copyright and applicable third-party notices are supplied with the package.',
        'Keep these notices with any redistribution.'
    )
    Set-Content -LiteralPath (Join-Path $Stage 'README.md') -Value $lines -Encoding utf8NoBOM
    Set-Content -LiteralPath (Join-Path $Stage 'BUILD-INFO.txt') -Value @(
        "release=$tagLabel", "commit=$commitLabel", "target=$rid", 'configuration=Release', "built_utc=$builtUtc"
    ) -Encoding utf8NoBOM
}
function Write-Archive([string]$Stage, [string]$Name, [string[]]$Required) {
    foreach ($file in ($Required + @('README.md','BUILD-INFO.txt'))) {
        if (!(Test-Path -LiteralPath (Join-Path $Stage $file) -PathType Leaf)) { throw "Distribution incomplete: $file" }
    }
    Assert-ReleaseSource
    # Build to a temporary file before replacing a previous local archive.
    # Unix tar preserves executable bits and shared-library symlinks.
    $extension = if ($IsWindows) { '.zip' } else { '.tar.gz' }
    $archive = Join-Path $assetOut "$Name$extension"
    $temporary = "$archive.partial"
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Force }
    try {
        if ($IsWindows) {
            [System.IO.Compression.ZipFile]::CreateFromDirectory($Stage, $temporary, [System.IO.Compression.CompressionLevel]::Optimal, $false)
            $zip = [System.IO.Compression.ZipFile]::OpenRead($temporary)
            try {
                foreach ($file in ($Required + @('README.md','BUILD-INFO.txt'))) {
                    if ($null -eq $zip.GetEntry($file.Replace('\','/')) -and $null -eq $zip.GetEntry($file.Replace('/','\'))) { throw "Archive missing: $file" }
                }
            } finally { $zip.Dispose() }
        } else {
            Invoke-Checked 'tar' @('-czf', $temporary, '-C', $Stage, '.')
            $entries = & tar -tzf $temporary
            if ($LASTEXITCODE -ne 0) { throw 'Archive listing failed.' }
            foreach ($file in ($Required + @('README.md','BUILD-INFO.txt'))) {
                if ("./$file" -cnotin $entries) { throw "Archive missing: $file" }
            }
        }
        [System.IO.File]::Move($temporary, $archive, $true)
    } finally {
        if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Force }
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
    $runtime = if ($Label -eq 'Net10') { '.NET 10' } else { '.NET 6 (legacy, out of support)' }
    $runtimeNote = if ($Standalone) { 'Self-contained: no separately installed .NET runtime is required; normal OS dependencies still apply.' } elseif ($Project -eq 'SonicPlayer') { "Requires the matching $runtime Windows Desktop Runtime ($arch)." } else { "Requires the matching $runtime Runtime ($arch)." }
    $launch = if ($IsWindows) { ".\$exe" } else { "./$exe" }
    $instructions = @('Extract all files into a directory.', $runtimeNote, '')
    if ($Project -eq 'SonicConvert') {
        $instructions += @(
            'Run from a terminal in the extracted directory:', '', '```text',
            "$launch input.sa output.wav -s", "$launch dec input.sa output.soar", '```', '',
            'Supports the C# reader formats: editable SOAR and supported traditional Packed SA.',
            'SAUL Ultra Packed and historical LH containers are not supported by this C# version. No MP3 export.'
        )
    } else {
        $instructions += @('Run SonicPlayer.exe, open an SA module and start playback.',
            'This is the managed Windows listening player, not SonicPlayer Native.',
            'SAUL Ultra Packed and historical LH containers are not supported.',
            'NAudio notice: ThirdPartyLicenses/NAudio-LICENSE.txt.')
    }
    if ($Standalone) {
        Write-Warning 'Verify applicable .NET runtime redistribution notices before publishing this self-contained package.'
        $instructions += @('', 'Runtime redistribution notices must be retained with self-contained builds.')
    }
    Write-PackageReadme $stage "$Project $Label" $instructions
    # Package full output; retain any runtime notices present in standalone builds.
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
    $docs = Join-Path $stage 'docs'
    New-Item -ItemType Directory -Path $docs | Out-Null
    foreach ($doc in @('README.md','TRANSITIONS.md','ULTRA_PACKED_FORMAT.md')) {
        Copy-Item -LiteralPath (Join-Path $root "SonicPlayerNative/$doc") -Destination $docs
    }
    # Preserve working relative license links in the full native documentation.
    foreach ($notice in @('LICENSE','LICENSES-LH.md')) {
        Copy-Item -LiteralPath (Join-Path $stage $notice) -Destination $docs
    }
    Write-PackageReadme $stage 'SonicPlayer Native' @(
        "Windows $Platform; extract the ZIP and run SonicPlayer.exe.", '',
        'Native C++20 Release build using Visual Studio 2026 / MSVC v145 (/MT).',
        'No separately installed .NET runtime is needed.', '',
        'Open or drag a Sonic Arranger module into the player.',
        'Editable SOAR, supported Packed SA, historical LH and Ultra Packed SAUL playback.',
        'Playlist navigation, live sequence seeking, repeat modes, fade and crossfade.',
        'SonicNativeCheck.exe is the optional diagnostic/CLI tool.',
        'See [full player documentation](docs/README.md) and [transition guide](docs/TRANSITIONS.md).', '',
        'No music files are bundled. This is a player, not a module editor.'
    )
    Write-Archive $stage $name @('SonicPlayer.exe','SonicNativeCheck.exe','LICENSE','LICENSES-LH.md','docs/README.md','docs/TRANSITIONS.md','docs/ULTRA_PACKED_FORMAT.md')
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
    foreach ($notice in @('LICENSE','LICENSES-LH.md')) {
        Copy-Item -LiteralPath (Join-Path $stage "share/SonicPlayback/$notice") -Destination $stage
    }
    $sdkRuntime = if ($IsWindows) { 'Windows libraries: VS2026 / v145, Release /MT. Match the consumer toolchain and runtime.' } else { 'Match the target architecture and the host C/C++ runtime.' }
    Write-PackageReadme $stage 'SonicPlayback Desktop SDK' @(
        'Extract into an SDK directory. Set CMAKE_PREFIX_PATH to that directory.', $sdkRuntime, '',
        '```cmake', 'find_package(SonicPlayback CONFIG REQUIRED)',
        'target_link_libraries(MyApp PRIVATE SonicPlayback::Static)', '```', '',
        'For dynamic linking use SonicPlayback::Shared and deploy the shared library.',
        'Public API: include/SonicPlayback.h.',
        'Full documentation: [SDK guide](share/SonicPlayback/README.md) and [transitions](share/SonicPlayback/TRANSITIONS.md).', '',
        'The Classic Amiga 68K SDK uses a separate build procedure and is not included.'
    )
    Write-Archive $stage $name @('include/SonicPlayback.h','LICENSE','LICENSES-LH.md','share/SonicPlayback/LICENSE','share/SonicPlayback/LICENSES-LH.md','share/SonicPlayback/README.md','share/SonicPlayback/TRANSITIONS.md')
}
if ($Target -in @('Net10','All')) {
    $dir = Join-Path $root 'SonicArranger_NET10'
    Publish-Managed $dir 'SonicConvert' 'Net10' $false
    if ($IsWindows) { Publish-Managed $dir 'SonicPlayer' 'Net10' $true }
}
if ($Target -eq 'Legacy') { Publish-Managed $root 'SonicConvert' 'Net6' $false }
if ($Target -eq 'Native' -or ($Target -eq 'All' -and $IsWindows)) { Publish-NativePlayer }
if ($Target -in @('DesktopSDK','All')) { Publish-DesktopSDK }

# A tagged release may collect multiple platforms/targets, but only from the
# same source commit. Rebuilds replace the corresponding local asset only.
if ($ReleaseTag) {
    Assert-ReleaseSource
    $assets = @(Get-ChildItem -LiteralPath $assetOut -File | Where-Object { $_.Name -match '\.(zip|tar\.gz)$' } | Sort-Object Name)
    if ($assets.Count -eq 0) { throw 'No release archives were created.' }
    $checksums = foreach ($asset in $assets) {
        $hash = (Get-FileHash -LiteralPath $asset.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
        "$hash  $($asset.Name)"
    }
    $notes = @(
        "# SonicArranger $ReleaseTag", '',
        'Independently maintained extensions of [Pyrdacor''s original SonicArranger](https://github.com/Pyrdacor/SonicArranger).', '',
        "Source commit: [$sourceCommit]($repository/commit/$sourceCommit)", ''
    )
    if ($notesText) { $notes += @('## Changes', '', $notesText.Trim(), '') }
    $notes += @('## Downloads', '', '| Package | Size (MiB) |', '| --- | ---: |')
    foreach ($asset in $assets) {
        $size = ($asset.Length / 1MB).ToString('0.00', [Globalization.CultureInfo]::InvariantCulture)
        $notes += "| [$($asset.Name)]($repository/releases/download/$ReleaseTag/$($asset.Name)) | $size |"
    }
    $notes += @(
        '', 'Extract the appropriate archive for your platform and read its README.md.', '',
        'Verify the archives using SHA256SUMS.txt. License notices are included in each package.', '',
        "[Source and documentation]($repository/tree/$sourceCommit) | [Report an issue]($repository/issues)", '',
        'These are independent fork builds, not official upstream releases.'
    )
    Set-Content -LiteralPath (Join-Path $assetOut 'SHA256SUMS.txt') -Value $checksums -Encoding utf8NoBOM
    Set-Content -LiteralPath (Join-Path $assetOut 'RELEASE-NOTES.md') -Value $notes -Encoding utf8NoBOM
    Write-Host "Release assets: $assetOut"
    Write-Host 'Paste RELEASE-NOTES.md into a GitHub draft release and upload only the archives and SHA256SUMS.txt.'
    Write-Host "Tag $ReleaseTag must reference $sourceCommit. No tag or GitHub release was created."
}
