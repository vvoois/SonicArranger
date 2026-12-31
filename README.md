# SonicArranger

## Extended fork by Vincent Voois (Vv)

Independently maintained extensions of [Pyrdacor’s original SonicArranger](https://github.com/Pyrdacor/SonicArranger); not official upstream releases.

- [SonicPlayer Native](SonicPlayerNative/README.md): C++20, Visual Studio 2026, stereo mix, playlist and transitions.
- [SonicPlayback SDK](SDK/README.md): multiplatform C ABI and Classic 68K Paula replay, including fade and crossfade APIs.
- [.NET 10 port](SonicArranger_NET10/VS2026-BUILD.md): WAV and editable SOAR conversion, Windows listening player.
- Ultra Packed SA (LZMA) playback in the native player and SDK.

The fork retains the MIT license and original copyright. Third-party LH decoder notices are included in each native component. The C# converters no longer depend on MP3 encoders. NAudio.WinMM and NAudio.Core are used only by the .NET 10 listening player; their MIT notice is copied to build and publish output. See [Third-party notices](THIRD-PARTY-NOTICES.md).

## Build and package this fork

**Windows native C++ builds target Visual Studio 2026 (18.x), MSVC v145, C++20 and the Windows SDK.** Install the Desktop development with C++ workload; install the ARM64 compiler tools if targeting ARM64. The native Release projects use `/MT`. For the desktop SDK, use CMake 4.2 or newer and generator `Visual Studio 18 2026` (see [CMake documentation](https://cmake.org/cmake/help/v4.2/generator/Visual%20Studio%2018%202026.html)). No older Visual Studio generator is selected by the release script.

| Component | Toolchain | Output |
| --- | --- | --- |
| `SonicPlayerNative` | VS2026/v145, x64 or ARM64 | Native Windows player and CLI |
| `SDK/multi-C` | C++20; VS2026/v145 on Windows, GCC/Clang on Unix | Desktop C ABI SDK, static/shared libraries |
| `SDK/68K` | m68k-amigaos GCC, C99; separate CMake toolchain | Classic Amiga library |
| `SonicArranger_NET10` | .NET 10 SDK, optionally VS2026 | WAV/SOAR converter and Windows Forms player |
| `SonicArranger`, `SonicConvert` | .NET 6 (legacy, out of support) | Original C# compatibility branch |
| `SonicArranger2026` | CShift 0.38 | Original tracker and browser build |

From the repository root in PowerShell 7 or later:

```powershell
# Native Windows player (VS2026) and license-inclusive archive
.\publish.ps1 -Target Native -Platform x64
# Desktop SDK: build, test (when executable on host), install, archive
.\publish.ps1 -Target DesktopSDK -Platform x64
# .NET 10 converter and, on Windows, listening player
.\publish.ps1 -Target Net10 -Platform x64 -Standalone
# All current components above (not the legacy .NET 6 or Amiga toolchain)
.\publish.ps1 -Target All -Platform x64
# Local NuGet package, no publication
.\nuget.ps1 -Target Net10
```

Without `-Standalone`, managed archives require the corresponding installed .NET runtime. For Windows use x64 or ARM64; `-Platform x86` is available only for managed Windows targets. Linux/macOS packaging uses the local SDK/toolchain; Linux desktop SDK builds require a matching host architecture. For the legacy converter, explicitly select `-Target Legacy` (no .NET 6 support updates). Cross-target binaries need target-machine testing. Native player compilation can also be started directly with `./SonicPlayerNative/Build-Native.ps1 -Platform x64`.

The scripts write to `artifacts/publish/` and `artifacts/nuget/`, which are Git-ignored. Archives include the complete staged managed output (including project license and the applicable NAudio notice), or the native executable and both MIT/LH notices, or the installed desktop SDK. For self-contained .NET archives, also verify the applicable runtime redistribution notices before publishing. Do not distribute Debug binaries. The Amiga library is built separately following [its SDK instructions](SDK/68K/README.md). Local NuGet identities are `Vv.SonicArranger.Net10` and `Vv.SonicArranger.Net6`; the original assembly names and upstream notices are retained. The scripts do not upload packages or create GitHub releases.

### CI and publication

- GitHub Actions performs portable native/SDK and .NET 10 checks, plus the restored CShift tracker tests. The CShift CI may obtain Ambermoon modules temporarily for regression testing; the source repository and Pages output do not bundle that music.
- GitHub Pages is a manual, tracker-only deployment. Enable Pages with GitHub Actions in the fork settings before using it. Historical upstream player links below remain upstream links, not fork deployments.
- AppVeyor build/deployment and automatic upstream NuGet publishing are disabled; historical encrypted deployment settings are not carried forward. The fork uses local packaging and explicit publication by its maintainer.
- The Windows release script deliberately requires VS2026. Portable CI does not certify the VS2026 GUI, MSVC or Amiga hardware builds. Validate the Windows archives locally before publishing binaries.

The native player and SDK read Ultra Packed SAUL and historical LH containers. The C# converters still require editable SOAR or supported traditional Packed input; SAUL/LH decoding in C# is a separate pending extension. No MP3 encoding is included.

## Original upstream project

Cross-platform SonicArranger reader/converter

### Documentation

All the docs can be found [here](Docs).
- [General file format](Docs/NormalFileFormat.md)
- [Packed file format](Docs/PackedFileFormat.md)
- [Note commands](Docs/NoteCommands.md)
- *to be continued ...*


### SonicArranger2026

A tracker for Sonic Arranger modules for Windows, Linux and the browser, written in CShift: see [SonicArranger2026](SonicArranger2026).

The [Ambermoon player](SonicArranger2026/player) plays all Sonic Arranger songs of Ambermoon in the browser:
<https://pyrdacor.github.io/SonicArranger/player/>.

### SonicConvert

Converts SA files to WAV files or to module files which can be loaded and edited in SonicArranger.

Historical upstream downloads (not builds of this fork):

Version | Normal | Standalone
--- | --- | --- 
**1.10** (Windows 64bit) | [Download](https://github.com/Pyrdacor/SonicArranger/releases/download/v1.10/SonicConvert-Windows.zip) | [Download](https://github.com/Pyrdacor/SonicArranger/releases/download/v1.10/SonicConvert-Windows-Standalone.zip)
**1.10** (Linux 64bit) | [Download](https://github.com/Pyrdacor/SonicArranger/releases/download/v1.10/SonicConvert-Linux.tar.gz) | [Download](https://github.com/Pyrdacor/SonicArranger/releases/download/v1.10/SonicConvert-Linux-Standalone.tar.gz)
**1.10** (Windows 32bit) | [Download](https://github.com/Pyrdacor/SonicArranger/releases/download/v1.10/SonicConvert-Windows32Bit.zip) | [Download](https://github.com/Pyrdacor/SonicArranger/releases/download/v1.10/SonicConvert-Windows32Bit-Standalone.zip)

The standalone versions should work without .NET installed but are larger in size.

### SonicPlayer Native 1.0.0 – Windows x64

Standalone native C++20 player, built with Visual Studio 2026.

- [Download SonicPlayer Native (Windows 64bit)](https://github.com/vvoois/SonicArranger/releases/download/Native-v1.0.0/SonicPlayer-Native-Windows-x64.zip)
- [Release notes](https://github.com/vvoois/SonicArranger/releases/tag/Native-v1.0.0)
- [All releases](https://github.com/vvoois/SonicArranger/releases)

#### Upstream changelog

- 1.11: The replayer follows the Amiga replay routine of Sonic Arranger (SONIC_ARRANGER.S of Ambermoon): Paula emulation (the bytes are held for their period, period changes keep the position, latched sample loops), vibrato after its delay in every tick, the lowest period 113, master volume 63, the LED filter off at the start (and a working filter), the note commands 2, 4, 5, 6, 9, A, B and F, sustain with note 0x80, the effects as in the original (also Metamorph and Oscillator), the same noise on each run, stereo and 4 channel output work again; option -i interpolates the samples
- 1.10: When converting back to module files (SOAR), the sample names are taken from the instruments which use that sample
- 1.9: Added possibility to save back to module format, fixed module format loading, add convert to module option in SonicConvert
- 1.8: Fixed stream reset
- 1.7: Fixed issue with wrong periods which lead to wrong note output
- 1.6: 4 channel output support, fixed volume
- 1.5: Fixed loading of module format, added EDAT reading (editor data)
- 1.4: Fixed an issue with the effect index which lead to crashes in some cases, new hardware LPF emu
- 1.3: Library adjustments, no new features or bugfixes though
- 1.2: Fixed wrong instrument bug (and also an associated crash)
- 1.1: Fixed several effects (wave negator, vibrato with delay 0, etc)
- 1.0: First release
