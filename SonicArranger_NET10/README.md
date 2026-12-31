> Local VS2026 / .NET 10 source port: see [VS2026 build and tests](VS2026-BUILD.md). Original upstream download links below still refer to version 1.10.

# SonicArranger

For the fork-wide release process, package identities and VS2026 C++ requirements, see the [repository build and packaging instructions](../README.md#build-and-package-this-fork). This port uses the .NET 10 SDK; its local `publish.ps1` produces license-inclusive converter/player archives, and `nuget.ps1` packs only `Vv.SonicArranger.Net10`. Neither uploads anything.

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

Version | Normal | Standalone
--- | --- | ---
**1.10** (Windows 64bit) | [Download](https://github.com/Pyrdacor/SonicArranger/releases/download/v1.10/SonicConvert-Windows.zip) | [Download](https://github.com/Pyrdacor/SonicArranger/releases/download/v1.10/SonicConvert-Windows-Standalone.zip)
**1.10** (Linux 64bit) | [Download](https://github.com/Pyrdacor/SonicArranger/releases/download/v1.10/SonicConvert-Linux.tar.gz) | [Download](https://github.com/Pyrdacor/SonicArranger/releases/download/v1.10/SonicConvert-Linux-Standalone.tar.gz)
**1.10** (Windows 32bit) | [Download](https://github.com/Pyrdacor/SonicArranger/releases/download/v1.10/SonicConvert-Windows32Bit.zip) | [Download](https://github.com/Pyrdacor/SonicArranger/releases/download/v1.10/SonicConvert-Windows32Bit-Standalone.zip)

The standalone versions should work without .NET installed but are larger in size.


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