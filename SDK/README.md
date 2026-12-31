# SonicPlayback — multiplatform SDK bundle

| Directory | Edition | Playback architecture |
|---|---|---|
| `multi-C/` | Desktop SDK 1.2.0 | C++20 with a C ABI, software Paula, mono/stereo/quad PCM, independent parallel deck transitions |
| `68K/` | Classic SDK 0.1.30 | C99, physical Paula, optional four-channel LR-pair transition controller |

Use the subdirectory's own `CMakeLists.txt`. These are separate libraries with distinct integration contracts. The Desktop SDK renders into a host-provided PCM buffer. Classic requires exclusive ownership of all four Paula audio channels, private Chip RAM and a host-provided tick clock. Neither SDK installs an audio device or an interrupt handler. No third-party decoder or .NET runtime is required.

On Windows the desktop SDK targets VS2026/v145 (CMake 4.2+); the Classic Amiga SDK uses its separate m68k-amigaos GCC toolchain. See the [root build and packaging instructions](../README.md#build-and-package-this-fork).

## Documentation

- [Transitions: integration and semantics](TRANSITIONS.md) — public API, examples, lifetime, timing, memory and limitations for both platforms.
- [Desktop build and API](multi-C/README.md).
- [Classic build, hardware contract and optimization flags](68K/README.md).
- `multi-C/include/SonicPlayback.h` and `68K/include/SonicPlayback68k.h`: existing playback API.
- `68K/include/SonicPlaybackTransitions68k.h`: optional Classic transition API.
- `multi-C/core/Transitions.hpp`: shared Desktop / SonicPlayer Native PCM mixer.
- `68K/src/transition.c`: Classic virtual-bus and channel handoff implementation.

Existing SOAR, Packed, LH and Ultra Packed module formats are unchanged. Fade/crossfade are application-controlled operations, not new pattern commands or new SA chunks. Expansion to 32/64 tracks and stereo instruments is deferred to a separate format and Renoise tooling project.

The original Pyrdacor MIT license and LH attribution notices remain in both editions. No user-supplied compositions or test recordings are redistributed. Source-only release; host tests are not evidence of real Amiga raster timing or a completed Windows GUI build.
