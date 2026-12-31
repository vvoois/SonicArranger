[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Editable,
    [Parameter(Mandatory)][string]$Packed,
    [string]$OutputDirectory = 'artifacts/export-test',
    [ValidateRange(2000,200000)][int]$SampleRate = 44100
)
$ErrorActionPreference = 'Stop'
$Editable = (Resolve-Path -LiteralPath $Editable).Path
$Packed = (Resolve-Path -LiteralPath $Packed).Path
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
Set-Location $PSScriptRoot
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
& dotnet build SonicArranger.sln -c Release
if ($LASTEXITCODE -ne 0) { throw 'Build failed.' }
$dll = Join-Path $PSScriptRoot 'SonicConvert/bin/Release/net10.0/SonicConvert.dll'
function Convert-SA {
    & dotnet $dll @args
    if ($LASTEXITCODE -ne 0) { throw "Conversion failed (exit $LASTEXITCODE): $args" }
}
function Check-Wav([string]$Path, [int]$Channels) {
    $s = [IO.File]::OpenRead($Path)
    $r = [IO.BinaryReader]::new($s)
    try {
        if ([Text.Encoding]::ASCII.GetString($r.ReadBytes(4)) -ne 'RIFF') { throw 'Missing RIFF' }
        if ([long]$r.ReadUInt32() + 8 -ne $s.Length) { throw 'Incorrect RIFF size' }
        if ([Text.Encoding]::ASCII.GetString($r.ReadBytes(8)) -ne 'WAVEfmt ') { throw 'Missing WAVEfmt' }
        if ($r.ReadUInt32() -ne 16 -or $r.ReadUInt16() -ne 1 -or $r.ReadUInt16() -ne $Channels) { throw 'Incorrect PCM format' }
        if ($r.ReadUInt32() -ne $SampleRate -or $r.ReadUInt32() -ne ($SampleRate*$Channels) -or $r.ReadUInt16() -ne $Channels -or $r.ReadUInt16() -ne 8) { throw 'Incorrect WAV parameters' }
        if ([Text.Encoding]::ASCII.GetString($r.ReadBytes(4)) -ne 'data') { throw 'Missing data chunk' }
        $n = [long]$r.ReadUInt32()
        if ($n -le 0 -or $n % $Channels -ne 0 -or 44 + $n + ($n % 2) -ne $s.Length) { throw 'Incorrect data size' }
        $seconds = [math]::Round($n / ($SampleRate*$Channels), 3)
        [pscustomobject]@{File=$Path; Channels=$Channels; PCMBytes=$n; Seconds=$seconds}
    } finally { $r.Dispose(); $s.Dispose() }
}
Convert-SA --self-test
$decoded = Join-Path $OutputDirectory 'packed-decoded.soar'
Convert-SA dec $Packed $decoded
foreach ($channels in @(1,2,4)) {
    $extra = if ($channels -eq 2) {'-s'} elseif ($channels -eq 4) {'-q'}
    $opts = @("-r$SampleRate")
    if ($extra) { $opts += $extra }
    $outputs = @()
    foreach ($pair in @(@('editable',$Editable),@('packed',$Packed),@('decoded',$decoded))) {
        $out = Join-Path $OutputDirectory ("{0}-{1}ch.wav" -f $pair[0],$channels)
        Convert-SA $pair[1] $out @opts
        Check-Wav $out $channels | Format-Table -AutoSize
        $outputs += $out
    }
    $hashes = @($outputs | ForEach-Object { (Get-FileHash -LiteralPath $_ -Algorithm SHA256).Hash })
    if ($hashes[1] -ne $hashes[2]) { Write-Warning "Packed and decoded SOAR render differently in $channels channels." }
    if ($hashes[0] -eq $hashes[1]) { Write-Host "MATCH: original editable and packed, $channels channels" }
    else { Write-Warning "Original editable and packed render differently in $channels channels. The two exports may contain different data; compare audio and song settings." }
}
