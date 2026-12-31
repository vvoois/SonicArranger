# SonicPlayer — Windows listening / export verification build

An independent Windows Forms front end for the existing Pyrdacor SonicArranger C# 1.11 replay engine, migrated to .NET 10 in the accompanying solution. The original CShift tracker and Ambermoon player are kept unchanged. This is not a full port of the tracker, not a new replay implementation, and not an official upstream release.

## Build

- Visual Studio 2026 with .NET desktop development and .NET 10 SDK (10.0.100 or later feature band per global.json).
- Open SonicArranger.sln; select SonicPlayer as Startup Project and build/run. NuGet restores NAudio.WinMM 2.2.1 and its dependencies. No CShift compiler or MP3 encoder is required. The NAudio MIT notice is copied to the build and publish output under ThirdPartyLicenses/.
- Alternatively `dotnet build SonicPlayer/SonicPlayer.csproj -c Release`.
- For a self-contained win-x64 executable: `powershell -ExecutionPolicy Bypass -File .\Build-Player.ps1 -Standalone`. The result is `artifacts\player-win-x64-standalone\SonicPlayer.exe` (keep the entire folder).

## Use

Open editable SOAR or raw packed SA (or supported player-prefixed packed data). Select subsong, sample rate, Mono or Stereo LRRL, PAL/NTSC, Amiga low-pass filter and interpolation before playback. Defaults: 44.1 kHz, stereo LRRL, PAL, low-pass enabled, no interpolation, full volume. F9 plays/stops; Ctrl+O opens a module; drag-and-drop works when stopped. Pause/Resume does not reset playback. Repeat whole song starts a new replay at end, not the original SA repeat-position semantics. Playback uses the default Windows waveOut device. Source PCM is the engine's signed 8-bit output expanded to PCM16; no extra normalization or resampling is applied by the application. Windows may resample to its device format. Elapsed time is obtained from the audio device, not the render-ahead position.

The Instruments tab lists module instruments; Diagnostics logs details and full exceptions. There is deliberately no song editing or arbitrary seek in this first build.

## Compare exports

1. Open Pritacus_sa_compat.sa (editable), play and listen.
2. Open Pritacus_sa_compat_packed.sa and play using the same options.
3. With one stopped, select Compare PCM and choose the other. The app renders both from scratch (same C# engine, same settings, one pass) and compares the frame count and SHA-256 of signed PCM8. Identical PCM means that these files produce the same audio in this engine for the selected subsong/settings; it does not prove equivalence to original Amiga hardware. Different PCM is not automatically an export bug: compare the song settings and export decisions as well. Cancellation is checked per render chunk. Comparison stops at one hour of rendered audio.

For quad output and file conversion use SonicConvert. The player does not require the converter executable.

## Validation and licensing

The existing parser and replayer are unchanged relative to the accompanying .NET 10 migration. The original MIT copyright/license is in LICENSE. NAudio is a separate NuGet dependency (MIT); see package license. No third-party music is included by the player. Build and live audio testing require a real Windows environment with .NET 10. The player is an initial source build, not a tested Windows binary. It reports engine exceptions rather than automatically substituting silence.
