# SonicPlayback 1.2.0

**New in this release:** optional application-controlled fade-in, fade-out and crossfade. See the [transition integration guide](TRANSITIONS.md) and the public headers for exact timing, ownership, examples and limitations. Existing module formats and original replay calculations are unchanged.

Embeddable, read-only Sonic Arranger playback library for C and C++ hosts. Derived from the SonicPlayer Native C++20 port of Pyrdacor's SonicArranger 1.11 / SonicArranger2026 replayer. See original MIT license and LH decoder notices. Not an official upstream release or an editor.

## Formats

Automatically identifies editable `SOARV1.0`, raw packed SA, supported 68000-player-prefixed packed SA, `@OARV1.0` LH compressed SOAR, and `SAULV1.0` Ultra Packed (raw LZMA1). All unpacking is internal. Prefix code is never executed. Module and PCM data are handled in memory, and original replay timing and synthesis calculations are unchanged; stereo output routing is configurable. Existing parser safety limits apply (64 MiB input, 32 MiB expansion for compressed containers, 64 rows per song header in the native reader); this is not a general-purpose archive decoder. Native support for arbitrary variants of 68000 player prefixes is not guaranteed.

## Build

A C++20 compiler and CMake >= 3.20 are needed. C++20 is internal; the public header is C-compatible. No third-party libraries, .NET or audio device APIs are needed by either library.

Linux/macOS (from this directory):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Windows / Visual Studio 2026 (CMake >= 4.2, MSVC v145, Windows SDK):

```powershell
cmake -S . -B build-vs -G "Visual Studio 18 2026" -A x64
cmake --build build-vs --config Release --parallel
ctest --test-dir build-vs -C Release --output-on-failure
```

Open the generated `build-vs/SonicPlayback.sln` in VS2026 (if the installed CMake version generates a solution file with a different extension, use the generated solution or open this folder directly as a CMake project). `-A ARM64` targets Windows ARM64; on macOS, `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` requests a universal binary. These targets are intended, not yet tested on those platforms.

| Target | Windows | Linux | macOS |
|---|---|---|---|
| `SonicPlayback::Static` | SonicPlayback.lib | libSonicPlayback.a | libSonicPlayback.a |
| `SonicPlayback::Shared` | SonicPlaybackDLL.dll + import lib | libSonicPlaybackDLL.so | libSonicPlaybackDLL.dylib |

The shared filename can include version suffixes. Default MSVC runtime is `/MT` Release, `/MTd` Debug, for both libraries and examples. Static libraries must match the host's runtime setting: set `SAP_STATIC_MSVC_RUNTIME=OFF` to build `/MD` or `/MDd` if needed. No separate VC++ Redistributable is intended for `/MT` Windows builds; the usual OS dependencies still apply. Unix builds use the normal toolchain's C/C++ runtime; they are not necessarily freestanding or fully static executables. Verify Windows binary imports after building. `SAP_BUILD_SHARED=OFF` omits the shared build. `SAP_BUILD_TESTS` and `SAP_BUILD_EXAMPLES` default to OFF when consumed as a subproject.

From the repository root, `./publish.ps1 -Target DesktopSDK -Platform x64` builds and installs the SDK into a local archive with headers, CMake package files and both license notices. Windows uses the explicit VS2026 generator and v145 toolset.

## Embed in another CMake project

Place the entire directory under `external/SonicPlayback` and use:

```cmake
set(SAP_BUILD_SHARED OFF CACHE BOOL "" FORCE)
add_subdirectory(external/SonicPlayback)
target_link_libraries(MyDemo PRIVATE SonicPlayback::Static)
```

The header directory is propagated by the target. For a manually managed VS solution, add the include directory and link the appropriate `.lib`, matching architecture, runtime and configuration. Do not separately compile the core files if also linking the library.

Alternatively install the library (`cmake --install build --prefix /path/to/sdk`, or add `--config Release` for VS) and use `find_package(SonicPlayback CONFIG REQUIRED)` and `target_link_libraries(MyDemo PRIVATE SonicPlayback::Static)` with `CMAKE_PREFIX_PATH` set to the installation prefix. For dynamic linking use `SonicPlayback::Shared` (the import macro is propagated automatically). For manual DLL linking define `SAP_USE_DLL`; do not define `SAP_BUILD_DLL` in consumers. Dynamic loaders may use the plain C export names.

## API

```cpp
#include <SonicPlayback.h>
#include <cstdint>
#include <memory>
#include <stdexcept>

// song_data and song_size are the host's embedded SA file bytes.
void play(const void* song_data, std::size_t song_size) {
    using Handle = std::unique_ptr<sap_player, decltype(&sap_close)>;
    Handle song(sap_open_memory(song_data, song_size), sap_close);
    if (!song) throw std::runtime_error(sap_last_error());
    if (sap_start(song.get(), 0, 48000, 2, SAP_PAL | SAP_FILTER) != SAP_OK)
        throw std::runtime_error(sap_last_error());
    std::int16_t pcm[1024 * 2];
    for (;;) {
        const auto frames = sap_render(song.get(), pcm, 1024);
        if (frames < 0) throw std::runtime_error(sap_last_error());
        if (frames == 0) break;
        // HOST: submit exactly 'frames' interleaved stereo PCM16 frames.
    }
}
```

`SAP_REPEAT` enables replay looping; `sap_set_repeat` changes it at runtime. `SAP_PAL`, `SAP_FILTER`, `SAP_INTERPOLATE` select the existing clock, Amiga LED filter and interpolation; omit PAL for NTSC. Subsong indices are zero-based. `sap_subsong_count` enumerates available subsongs; `sap_format` identifies the recognized container. `sap_start` restarts from that subsong's beginning. `sap_stop` releases the replay state, leaving the module loaded. Pause by ceasing to request samples (also pause/drain the host's audio queue as desired). `sap_open_memory` copies input, so resources may be freed after the call. `sap_open_file` takes a UTF-8 path. `sap_close` releases the handle. Call `sap_last_error()` immediately after failure, before another API call. C API version is `0x00010002` (major 1, minor 2; ABI and existing symbols preserved). No C++ exception crosses the C API.

### Stereo routing and crossfeed (API 1.1)

```c
/* Before sap_start, or between sap_render calls: */
if (sap_set_stereo_mix(player, SAP_LRRL, 80) != SAP_OK) {
    /* inspect sap_last_error() */
}
```

The layout describes the nominal sides of AUD0 through AUD3: `SAP_LRRL`, `SAP_RLLR`, `SAP_LRLR`, `SAP_RLRL`. The percentage is the share of **each pair sent to its nominal side**, not a master balance control. With nominal pair signals A (left) and B (right), output L = p*A + (1-p)*B and R = (1-p)*A + p*B, where p = percent/100. At 100 the selected layout is fully separated, 80 gives a symmetric 80/20 mix, 50 produces identical stereo channels, 20 reverses the 80/20 mix and 0 swaps the selected sides. Pair averaging and the existing per-pair LED filters are retained; the crossfeed is applied to those filtered pair values before 8-bit PCM quantization. No gain increase or normalization is added. Default LRRL/100 preserves the earlier output. Settings persist across `sap_stop`/`sap_start` on a handle. Mono and quad ignore them. Invalid settings are rejected. Calls on a handle must be serialized; live changes affect newly rendered frames (not queued audio) and are immediate, with no crossfade ramp. A live layout change can cause a short filter transient.

Output is signed, interleaved PCM16, the native signed PCM8 samples multiplied by 256. Sample rates 2000–200000 Hz; mono, configurable stereo or four independent channels in Paula order. Requests specify **frames**, not bytes or interleaved sample count. Allocate frames times channels samples. Partial buffers and end-of-stream are zero padded; use returned frame count for exact-duration output. Finite renders use the inherited replay rule: the first backward sequence transition ends playback unless repeat is enabled.

The library does not open audio hardware or create threads. All calls on a single handle must be serialized; independent handles may be used separately. Render performs internal allocations and is **not hard real-time safe**; render on a worker and feed a bounded host audio queue for low-latency playback. Not a dedicated 32 KiB intro replayer; executable footprint depends on linker and standard library.

## Example hosts

`SapRender <module.sa> <new-output.wav>`: portable C program rendering subsong 0 to 48 kHz stereo WAV (no OS audio device). Output must not exist. `SapPlay <module.sa> [subsong]`: optional Windows WaveOut example. For Linux, macOS, mobile or game engines, connect `sap_render` to the project's own audio backend; no audio backend or GUI is imposed on the library. Source-level integration with Android/iOS is possible in principle through the NDK/Xcode C++20 toolchains; those targets have not been built or tested.

## Validation / upstream

`SapTests` uses synthetic fixtures for all formats, tests PCM parity with the existing core, mono/stereo/quad, multiple subsongs, input ownership and invalid inputs. `SapCAbi` exercises the shared library from a C translation unit. Real supplied modules are used for local validation only and are not redistributed. The two codec specifications/licenses are included; the original Pyrdacor MIT license is preserved. Upstream: https://github.com/Pyrdacor/SonicArranger . No GUI or editing functions are included.

Validation for this package: Linux x86-64 GCC and Clang Release builds and CTest passed; Clang AddressSanitizer/UndefinedBehaviorSanitizer static-library synthetic tests passed. A standalone C consumer successfully loaded Ultra Packed via the installed static and shared targets and via `add_subdirectory`. Portable WAV output was validated. Supplied Nucleogenesis editable, historical LH and Ultra modules passed API-to-core PCM comparisons at 8 kHz in mono, stereo and quad. The four core files match the prior Ultra Packed native player byte-for-byte. The shared-library sanitizer build encountered a C-linker dependency on the C++ UBSan runtime; regular shared builds passed. Windows/MSVC, WaveOut example execution, macOS, ARM and mobile builds have not been independently executed here. No music, platform binaries or build caches are included.

### Stereo mix regression (this revision)

GCC Release tests passed for all four layouts, four isolated voices, 0/20/50/80/100%, LED filter on/off, and mono/quad invariance. The SDK C ABI, live changes and persistence across stop/start passed; GCC and Clang static/shared SDK builds and CTest passed on Linux x64. With the supplied Nucleogenesis 2 editable module at 48 kHz, the old and new LRRL/100 WAV files were byte-identical (5,345,280 frames, SHA-256 `fbda1bbd7ee3ae0541a9ee7ab652feeeef6083c18605d09b39c9942480b0d0ce`). LRLR 20% and 80% yielded exact left/right swaps and 50% identical stereo channels. The actual Windows UI/MSVC builds and other OS/architecture builds have not been tested for this revision.
