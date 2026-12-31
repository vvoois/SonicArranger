# SonicPlayer Native — C++20 / Visual Studio 2026

A standalone Windows player for editable SOAR and packed Sonic Arranger modules, based on the SonicArranger2026 CShift reader and replay engine by Pyrdacor, which itself derives from SonicArranger 1.11. See the original MIT copyright and license in `LICENSE`. This is a new port, not an official Pyrdacor release. No music files are bundled. Historical lh.library-compressed SOAR (`@OARV1.0`) is detected and expanded in memory before replay. See `LICENSES-LH.md` for the additional MIT and BSD-2-Clause notices; include this file with binary distributions.

Ultra Packed SA (`SAULV1.0`) is also automatically detected and decoded using the integrated C++20 raw LZMA1 decoder. It is an experimental lossless format (also supported by the Classic SDK); see `ULTRA_PACKED_FORMAT.md`. No external compression libraries are required.

## Build

Install Visual Studio 2026 with Desktop development with C++, MSVC v145 and a Windows 10/11 SDK. For ARM64 builds also install the ARM64 MSVC tools. Open `SonicPlayerNative.sln`, select `Release | x64` and set `SonicPlayer.Native` as startup project. Build solution. Alternatively, in PowerShell:

```powershell
.\Build-Native.ps1
```

Executables: `artifacts\x64\Release\SonicPlayer.exe` and `SonicNativeCheck.exe` (optional regression/CLI tool). ARM64 project configurations are included, but not tested.

All three projects use `/std:c++20`, `PlatformToolset=v145`, `RuntimeLibrary=MultiThreaded` (`/MT`) for Release and `MultiThreadedDebug` (`/MTd`) for Debug. No C# project, managed runtime, NuGet, CShift compiler, external audio library, or separately installed VC++ Redistributable is intended for the Release player. The player uses standard Windows system DLLs (Win32, WaveOut, Common Controls). `/fp:strict` is chosen to help deterministic replay. On Windows, confirm actual dependencies in a Developer Command Prompt:

```cmd
dumpbin /dependents artifacts\x64\Release\SonicPlayer.exe
```

There should be no `VCRUNTIME140*.dll`, `MSVCP140*.dll`, `hostfxr.dll` or `coreclr.dll` in the direct imports. Distribute the Release executable with both `LICENSE` and `LICENSES-LH.md`, not the Debug build. From the repository root, `./publish.ps1 -Target Native -Platform x64` calls the VS2026-only build script and packages the executables and both notices under `artifacts/publish/`. No Windows executable was built in the Linux development environment; its exact size and dependency list remain to be checked after MSVC compilation.

## Player

Open or drag a module onto the window. Play, Pause/Resume and Stop; F9 toggles Play/Stop. Select subsong, 22.05/44.1/48/96 kHz, mono or LRRL/RLLR/LRLR/RLRL stereo, PAL/NTSC, optional LED low-pass filtering, interpolation and repeat playback. The instrument list shows instrument number, type, volume, length/repeat and Wave FX name. The elapsed time uses the WaveOut device position. Playback converts signed PCM8 to signed PCM16; software gain applies to newly queued buffers, not to the render engine. Four 50 ms audio buffers are queued through WaveOut. The Win32 UI is intentionally a read-only player; it is not a port or replacement of Pyrdacor’s tracker/editor.

### Live playlist and transitions

- **Add files...** appends modules in dialog order, including during playback. Selecting a different playlist row while playing switches to that module through the configured crossfade. While stopped it loads the selection; Play or double-click starts it. Each list entry defaults to subsong 0, and a different subsong can be selected at any time. **Previous / Next** work from every tab. Adding files does not forcibly switch a standalone module into the playlist.
- **Repeat: None / Song / List**: None plays the remaining list once, Song repeats the active subsong from its start, and List wraps the last entry to the first. For a standalone module, List has no effect; Song repeats it. Manual Previous/Next override Repeat Song and wrap only in Repeat List mode.
- **Clear playlist** stops playback immediately (also while paused or crossfading), clears the list and pending transitions, and leaves the loaded module available as a standalone song.
- **Fade in** applies to a new playback start; **Fade out** to the final entry or single non-repeating module. **Crossfade** overlaps successive independent modules at their actual finite end or from the next rendered frame on a manual selection. Durations: Off, 1, 2, 3, 5 or 10 seconds. Off gives a direct join; default 2 seconds. Changing Crossfade, Fade out or Repeat replaces an unstarted automatic plan while retaining its pre-rendered PCM; a running automatic overlap keeps its length. Fade in changes apply on the next new playback start.
- Manual selection during an overlap or fade-stop starts a new crossfade from the old mixed output. The native mixer snapshots at most the selected duration of the old mix so rapid selections do not accumulate unlimited replay engines. This can temporarily increase render CPU cost and memory. Already submitted device buffers cannot be changed; typical latency is up to four 50 ms blocks. While paused, selecting a module or subsong replaces the paused stream and keeps it paused.
- **Fade stop** uses Fade out; Off or a paused stream stops immediately. A subsequent manual selection cancels the stop and starts the new transition. Stop is always immediate.
- Pattern playback and Instruments follow the promoted deck at the audible output boundary, not the render-ahead position. Sequence seeking works during list and single-song playback and cancels pending transitions, restarts the audible module at the selected pattern, and recalculates the automatic end overlap from real remaining PCM. If fewer seconds remain than requested, the overlap is shortened; seeking never forbids the last pattern. The display shows one module at a time.
- Rate, Mono/Stereo, PAL/NTSC, filter and interpolation can be changed while playing. Changing a device format or replay configuration restarts the audible module at its current pattern and preserves pause state; it does not reconstruct the previous notes/effect history. Stereo routing and Mix are live without restart, but PCM already generated by automatic lookahead retains the old routing.

The native `core/Transitions.hpp` extends the SonicPlayback SDK 1.2.0 mixer with cancellable automatic plans and immediate retargeting. The SDK itself and original replay core are unchanged. Transitions operate on PCM16 after the original replay, not on the module format. Automatic overlap uses bounded lookahead and may increase startup/render CPU cost. The playlist is in memory only (no M3U import/export or persistent storage yet). Crossfades are linear, not beat-synchronized. The Windows GUI still requires a local VS2026 build and listening test.

### Tempo display and instrument annotations

- **Rows/beat** is a display-only choice (Auto or 1–64). STBL stores IRQ and ticks per row (speed), not musical meter or the original Renoise BPM/LPB. Auto picks an initial grid near 125 BPM; it is an estimate, not the original song's meter or the complete SA Studio import timing algorithm. For 50 Hz / speed 4 (Pritacus), Auto selects 6 LPB and displays 125.0 BPM, versus 187.5 BPM at 4 LPB. The status shows the physical milliseconds per row and live Fxx speed; BPM is recalculated at the chosen fixed LPB. This never changes replay, pitch, clock or PCM.
- The compact instrument list prefixes likely SA Studio export variants with `[V42]`, `[R03]` or `[VOL]`. The full list preserves original names and instrument IDs and shows the separate name-based variant label, actual vibrato Delay/Speed/Level and actual E1 control-wave reference (zero-based SYWT index). Vxx is a naming convention for approximating Renoise 0Vxx, Rxx for retrigger variants; `(vol)` for volume clones. Other modules may coincidentally use those suffixes. These are annotations only, not proof of compiler provenance or actual note usage. `[E1]` marks an instrument referencing a control wave when no variant tag is present; E1 wave banks themselves are not playable instruments. The green/yellow indicators remain the actual live playback/trigger indicators, not an all-song usage count.

### Stereo mix

Choose the stereo layout (AUD0 through AUD3) and set **Mix** to 0–100%. The value is the share of each nominal left/right pair routed to its own side; the complementary share goes to the opposite side. Default LRRL / 100% is the original output. At 80% both pairs retain 80% on their nominal side; 50% is dual mono; 20% is the reverse of 80%, and 0% swaps the selected layout. In mono the slider remains editable but has no audible effect. The slider and stereo layouts can be changed while playing, affecting newly rendered buffers without restarting the song (WaveOut buffers and automatic crossfade lookahead already contain PCM with the previous settings; no smoothing ramp). Switching between mono and stereo restarts playback at the current pattern. Pattern headers show each voice's nominal L/R allocation and current mix percentages. The meters remain the original Paula volume registers, not post-mix levels.

The CLI also supports `-s -lLRRL -p80` (layout and percentage). Omit those flags for the original LRRL/100 stereo. Mono and quad remain unchanged.

### Pattern playback monitor

- Default tab **Pattern playback** shows the currently heard position and row, live pattern length and speed, four independent Paula voices, raw note / decimal instrument number / arpeggio table reference (1–3) / hexadecimal effect command and parameter, and transpose-disable flags (N/I). The voice header shows the note-table address and note/instrument transposes. Rows scroll automatically. The Instruments tab retains the full instrument list.
- A vertical **sequence strip** sits to the left of the pattern viewer. It lists the active subsong positions from Start to Stop and marks the Repeat position. A linked vertical slider can be used to preview or jump forward/backward through the song. While dragging, auto-follow does not move the thumb. Releasing it commits a jump once, with the current render settings and paused state retained. Playback starts a fresh engine at the requested position, so carried notes, previous Fxx/9xx and other effect state from earlier positions are not reconstructed. The elapsed time restarts at zero on a jump. Stop selects the subsong start.
- Each voice has a ProTracker-inspired segmented vertical **Paula volume register** meter (0–64). This is a pre-mix register meter sampled at the replay interrupt, not a measured post-mix PCM peak or dBFS meter.
- The instrument list alongside the pattern shows the currently sounding instrument per voice (green), and recent note triggers (yellow, channel number followed by `*`, approximately 125 ms). The actual DMA data can lag a trigger until its next block; these are intentionally separate indicators. Pause freezes the visual playback position; Stop clears the activity indicators and returns to the selected subsong start.
- The optional monitoring snapshots are timestamped in output audio frames. The UI follows the WaveOut device cursor rather than the render-ahead cursor and refreshes about every 30 ms. The timer continues to refill audio as before. With monitoring disabled the console renderer uses the same original replay path. The original C# DLL and CShift editor are neither required nor changed.
- This is a playback/diagnostic expansion only: no pattern editing, instrument editing, SOAR writing or other competing tracker features are included.
 PCM comparisons and quad WAV rendering are in the separate CLI below.

## Native validation and WAV output

```powershell
$check = '.\artifacts\x64\Release\SonicNativeCheck.exe'
& $check --self-test
& $check --compare 'Pritacus_sa_compat.sa' 'Pritacus_sa_compat_packed.sa' -s -r48000
& $check --render 'Pritacus_sa_compat_packed.sa' 'Pritacus_native.wav' -s -r48000
```

`-q` renders four independent channels; no flag means mono. Other options: `-n` NTSC, `-d` disable LED filter, `-i` interpolate, `-t0` select subsong. Render refuses an existing output file; failure removes the incomplete output. Compare checks the exact PCM stream and reports the first different byte/frame; exit codes 0 match, 2 mismatch, 1 error. This tool is not needed to run the Windows player.

To compare against the previously tested C# 1.11 SonicConvert (with the corrected WAV writer):

```powershell
.\Test-Parity.ps1 -Editable 'Pritacus_sa_compat.sa' -Packed 'Pritacus_sa_compat_packed.sa' -SonicConvert 'C:\path\SonicConvert.exe'
```

This runs direct native comparisons and renders both formats through both engines at 48 kHz, in mono/stereo/quad, with identical filter/interpolation/clock settings; it checks SHA-256 of the resulting WAV files and keeps them for diagnosis. A difference may be in the WAV header or in PCM and must be investigated, not hidden. Identical audio across native formats does not establish parity with the C# engine or original Amiga hardware.

## Source / test status

- `core`: C++ module data, bounds-checked big-endian SOAR and packed reader, and CShift-derived replay (Paula, effects, arpeggios, deterministic noise). Shared synth buffers retain live mutation semantics. Finite renders stop at the first backward sequence transition, following the source implementation. Replay uses bounded output chunks rather than the original two-second prefetch.
- `player`: Windows UI and audio buffering.
- `tools`: native fixture tests, bytewise PCM comparison and 8-bit PCM WAV rendering.
- Source and original license are supplied, not a binary. Original upstream: https://github.com/Pyrdacor/SonicArranger

Linux GCC C++20 build and CTest passed: 36 combinations comparing editable/packed PCM, chunk sizes, three channel modes, PCM and synth fixtures (including Wave Negator and Noise Generator 2); dedicated RE=02 duet period test, player-prefixed packed parser, rejection of four truncated inputs, and comparison of PCM with optional monitoring enabled/disabled in all 36 combinations. Added telemetry checks for audio-frame synchronization, Bxx position jump, 9xx runtime length, hold/cut/retrigger, and selected subsong start. Additional tests cover initial and Fxx BPM, explicit 4/6 LPB, variant naming, the seven E1 wave-bank effects, and initial monitor position after a jump. Native tests are original synthetic data. Real Pritacus SOAR/Packed files were not included in the provided repository ZIP, so their playback and direct C# PCM parity are not verified here. Windows GUI, audio output, MSVC and ARM64 compilation have not been run. This port is suitable for the next local build and listening regression tests, not yet a certified replacement for the reference engine.

Portable core test on Linux/macOS (C++20 compiler and CMake):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

LH regression: Nucleogenesis 2 compressed source expanded to 6,956 bytes in the Lua decoder; the independent C++ decoder produced identical stereo PCM to that expanded SOAR (5,345,280 frames at 48 kHz). This is not a comparison with an independently supplied original SOAR. No historical music file is included.

Ultra Packed regression: independent liblzma synthetic fixture (three PCM modes and six malformed containers), plus user-supplied Nucleogenesis 2 ordinary SOAR (6,780 bytes) versus SA Studio Ultra (1,728 bytes): 5,345,280 identical audio frames at 48 kHz in mono, stereo and quad. Core GCC/CTest tests passed. Windows GUI/MSVC not run for this revision.

### Stereo mix regression (this revision)

GCC Release tests passed for all four layouts, four isolated voices, 0/20/50/80/100%, LED filter on/off, and mono/quad invariance. The SDK C ABI, live changes and persistence across stop/start passed; GCC and Clang static/shared SDK builds and CTest passed on Linux x64. With the supplied Nucleogenesis 2 editable module at 48 kHz, the old and new LRRL/100 WAV files were byte-identical (5,345,280 frames, SHA-256 `fbda1bbd7ee3ae0541a9ee7ab652feeeef6083c18605d09b39c9942480b0d0ce`). LRLR 20% and 80% yielded exact left/right swaps and 50% identical stereo channels. The actual Windows UI/MSVC builds and other OS/architecture builds have not been tested for this revision.

Live navigation regression: GCC C++20 Release / NativeSelfTest passed. Tests cover exact PCM continuity when replacing an automatic lookahead plan, retargeting during an existing crossfade or fade-stop, live pre-overlap duration changes, zero-length transitions, actual shortened end overlap, and repeat/list boundary policies. Windows UI/device interaction remains a local VS2026 test.
