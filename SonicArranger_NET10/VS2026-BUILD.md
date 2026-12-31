# SonicArranger / SonicConvert 1.11.0 — local VS2026 / .NET 10 port

This source snapshot is a local derivative of Pyrdacor's supplied repository, not an official upstream release. The original MIT LICENSE remains intact. The CShift tracker and player sources remain in the tree and are not part of the Visual Studio build. The original C# replay is reused.

## Build

Use Visual Studio 2026 with the .NET 10 SDK (Desktop development with .NET workload), or the .NET 10 SDK CLI. `global.json` selects the latest installed stable .NET 10 feature band starting with 10.0.100. Open `SonicArranger.sln`, select `SonicConvert` as startup project, and build Release/Any CPU. Launch profiles are available for help and the self-test. The converter alone has no third-party NuGet dependencies; building the entire solution also restores the listening player’s NAudio dependencies.

From the repository root in PowerShell:

```powershell
dotnet --list-sdks
dotnet build SonicArranger.sln -c Release
dotnet run --project SonicConvert/SonicConvert.csproj -c Release --no-build -- --self-test
.\Build-Windows.ps1 -Standalone
```

The last command builds, runs the self-test and publishes a self-contained win-x64 deployment under `artifacts/win-x64-standalone`. Keep the whole directory together. Omit `-Standalone` for a smaller deployment requiring the .NET 10 runtime. MP3 encoding has been removed. WAV and SOAR decoding need no third-party NuGet packages. Batch WAV export is available using the `wavs` command.

## Use

```powershell
$exe = '.\artifacts\win-x64-standalone\SonicConvert.exe'
& $exe --version
& $exe 'D:\Music\Pritacus_sa_compat.sa' '.\pritacus-editable.wav' -s
& $exe 'D:\Music\Pritacus_sa_compat_packed.sa' '.\pritacus-packed.wav' -s
& $exe 'D:\Music\Pritacus_sa_compat_packed.sa' '.\pritacus-quad.wav' -q
& $exe dec 'D:\Music\Pritacus_sa_compat_packed.sa' '.\pritacus-decoded.soar'
```

`-s` is stereo (LRRL); `-q` is four channels. If both are used, the last wins and a warning is printed, preserving upstream argument semantics. `dec` saves editable SOAR, not packed data. The upstream C# packed writer is unimplemented; this port does not implement a new encoder. Both raw packed and editable input are supported by the reader.

A conversion failure now prints the processing stage, exception type, message and stack trace. Output is written to a temporary file beside the requested destination and replaces it only on success. Existing output is not truncated when replay fails. Input and output must be different paths. Conversion to WAV writes unsigned 8-bit PCM directly, streaming rather than allocating all audio in memory. RIFF size, data size, frame alignment and odd-byte padding are checked. PCM8 is retained to make comparisons against upstream replay meaningful. No automatic effect or sound-engine correction is applied. The parser normalizes zero-sample banks to empty arrays and the editable writer tolerates unused samples without instrument names.

## Test real exported files

```powershell
.\Test-Exports.ps1 -Editable 'D:\Music\Pritacus_sa_compat.sa' -Packed 'D:\Music\Pritacus_sa_compat_packed.sa'
```

This builds, executes the synthetic self-test, decodes the packed file, renders all three inputs in mono/stereo/quad, verifies WAV headers and compares SHA-256 hashes. The original editable and packed render need not match if the two files were exported with different decisions. Packed and decoded SOAR should ideally match; mismatches are reported, not silently corrected.

## Validation and limitations

The supplied archive had .NET 6 targets, stale machine-specific obj/bin files, old paths in release scripts, an unimplemented packed writer, a WAV header that counted interleaved channel bytes twice, and catches that discarded exception details. The local port removes generated files, disables upstream CI deployment, migrates C# project targets, replaces the converter CLI and adds self-tests. The old CShift WAV comparison in its test script compares PCM payload against the corrected C# output; the CShift writer itself has not been modified. The CShift UI has not been ported to C#.

No .NET SDK, Windows runtime, or CShift compiler was available in the preparation environment, and network access to the SDK download host failed. This is a source delivery, not a verified binary build. The included self-tests and actual Pritacus comparisons still need to run locally; the actual exported SA files were not in the supplied archive. The exact cause of the old v1.10 error is therefore not established. Source inspected and archive, project XML, JSON and shell script validated; no claim of successful C# compilation or runtime execution is made.

## Windows listening player

The solution now includes `SonicPlayer` (Windows Forms, net10.0-windows). Building the full solution restores its NAudio.WinMM dependency. For the dependency-free CLI alone, build `SonicConvert/SonicConvert.csproj` or run `Build-Windows.ps1`. See `PLAYER-VS2026.md` for playback and PCM comparison.
