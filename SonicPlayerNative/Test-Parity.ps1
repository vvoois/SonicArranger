[CmdletBinding()]
param([Parameter(Mandatory)][string]$Editable,[Parameter(Mandatory)][string]$Packed,[Parameter(Mandatory)][string]$SonicConvert,[string]$NativeCheck=(Join-Path $PSScriptRoot 'artifacts\x64\Release\SonicNativeCheck.exe'),[string]$OutputFolder=(Join-Path $PSScriptRoot 'parity-results'))
$ErrorActionPreference='Stop'
$Editable=(Resolve-Path -LiteralPath $Editable).Path
$Packed=(Resolve-Path -LiteralPath $Packed).Path
$SonicConvert=(Resolve-Path -LiteralPath $SonicConvert).Path
$NativeCheck=(Resolve-Path -LiteralPath $NativeCheck).Path
$run=Join-Path $OutputFolder ([Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $run | Out-Null
$fail=0
foreach($mode in @('mono','stereo','quad')){
 $opts=@('-r48000'); if($mode -eq 'stereo'){$opts+= '-s'}elseif($mode -eq 'quad'){$opts+= '-q'}
 & $NativeCheck --compare $Editable $Packed @opts
 if($LASTEXITCODE -ne 0){$fail++}
 foreach($format in @('editable','packed')){
  $source=if($format -eq 'editable'){$Editable}else{$Packed}
  $a=Join-Path $run "$format-$mode-csharp.wav"; $b=Join-Path $run "$format-$mode-native.wav"
  & $SonicConvert $source $a @opts
  if($LASTEXITCODE -ne 0){throw "C# render failed: $format $mode"}
  & $NativeCheck --render $source $b @opts
  if($LASTEXITCODE -ne 0){throw "Native render failed: $format $mode"}
  $ha=(Get-FileHash -LiteralPath $a -Algorithm SHA256).Hash; $hb=(Get-FileHash -LiteralPath $b -Algorithm SHA256).Hash
  $equal=$ha -eq $hb; if(!$equal){$fail++}
  Write-Host "$format $mode : WAV SHA-256 equal = $equal"
 }
}
Write-Host "Results: $run"
if($fail -gt 0){throw "$fail parity comparisons differed; inspect WAV files and replay settings."}
