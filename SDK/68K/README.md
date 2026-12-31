# SonicPlayback Classic 68K — 0.1.30 experimental

**New in this release:** optional application-controlled fade-in, fade-out and crossfade. See the [transition integration guide](TRANSITIONS.md) and the public headers for exact timing, ownership, examples and limitations. Existing module formats and original replay calculations are unchanged.

**0.1.12:** optional `SC_COMPACT_INSTRUMENTS` (OFF standalone, ON demo). Immutable signed instrument fields use 16-bit storage; arithmetic still uses 32-bit int promotions. Dynamic voice state unchanged. Compile all internal users with the same layout. Public opaque-player API unchanged.


**0.1.11:** optional `SC_FAST_WAVE_COPY` (OFF standalone, ON demo). Aligned synth wave starts use four direct 68000 MOVE.L per DBRA, with memcpy fallback for odd alignment or unsupported size. No new buffers. Native audio semantics and DMA event ordering retained in host tests. Cached noise mixer remains independently configurable. Target assembly/timing not yet validated.


**0.1.10:** optional `SC_UNROLL_CACHED_NOISE` (OFF in standalone SDK, ON in demo) unrolls the prepared effect-16 mixer by eight with a scalar tail. The XOR is moved after byte rotation, using mask 20 in a register. Exact bytewise modulo addition and stream order are preserved. No additional cache allocation. Native fallback and producer unchanged. Target compilation and timing pending. Pointer caching is again OFF by default in the demo.


**0.1.9:** `SC_CACHE_INSTRUMENT_POINTERS` (CMake, default OFF in standalone SDK, ON in demo) caches a direct immutable instrument pointer per voice on selection instead of repeatedly calculating the instrument address. All effect math and register timing are unchanged. The pointer is cleared on instrument clear and player reset. This adds four pointer fields (16 bytes on 68000); internal structures are private. Target timing and listening validation pending. Native AMF is again the demo default.


**0.1.8:** Optional `sc_enable_prepared_amf(p,1)` (default OFF) generates signed AMF period deltas and next-position indexes for canonical envelopes while stopped. Original delay countdown and period arithmetic are preserved. Noncanonical envelopes keep the native path; inactive envelopes bypass it. The input module and decoded instrument bank must remain unchanged after preparation. Disable while stopped with `sc_enable_prepared_amf(p,0)`. This is not a change to the Laser AMF synth effect. 715,520 canonical transitions tested, plus 90,000 A/B ticks (60,000 original Pritacus ticks and 30,000 stress ticks). Target raster measurements and listening validation pending. Native ADSR remains the demo default after the V0.14 A/B test showed no peak improvement.

**0.1.7:** Optional `sc_enable_prepared_adsr(p,1)` (default OFF) generates one 16,640-byte table while stopped. Replaces only the two ADSR scaling multiplies, preserving separate truncations and the original signed fallback for out-of-range instrument volumes. Envelope timing, DMA, pitch, arpeggio, and non-ADSR volume paths are unchanged. Disable while stopped with `sc_enable_prepared_adsr(p,0)`. Pritacus host A/B 60,000 normal ticks plus 30,000 stress ticks matched exactly; target speed and listening validation pending. Prepared arpeggio remains optional (no measured peak improvement on Pritacus).

**0.1.6:** Optional `sc_enable_prepared_arpeggio(p,1)` (default OFF) builds immutable offset/next-position tables for the three instrument arpeggio selectors while stopped. Shared maximum reachable position includes switches between tables. Existing note-period lookup, simple 0xy pattern arpeggios and all waveform/ADSR/AMF/DMA behavior unchanged. Disable before start with `sc_enable_prepared_arpeggio(p,0)`. `sc_active_table_arpeggios(p)` is a diagnostic snapshot after a serialized tick, not an instruction profiler. Pritacus host parity: 60,000 ticks; no target timing claims.

**0.1.5:** Opt-in `sc_enable_prepared_vibrato(p,1)` before start. Exact signed 16-bit phase deltas are deduplicated by instrument vibrato level. All nonzero levels are included even if the initial delay disables vibrato (pattern command 4 can enable it). Allocation occurs while stopped; disable with `sc_enable_prepared_vibrato(p,0)`. Default OFF in the SDK. No change to ADSR, waveform, pattern or DMA logic. The demo enables it by default and supports an A/B switch. Host validation does not establish 68000 raster timing. The internal `SC_FIRST_TICK_TRACE` instrumentation is for the demo only and is not part of the SDK public interface.

C99 port of the integer tick/effect logic and module loaders from the existing SonicPlayback desktop SDK, intended for the Motorola MC68000 at approximately 7 MHz. Actual audio DMA is provided by physical Paula; there is no software Paula emulation, PCM mixer, resampler, floating-point processing, desktop filter, or C++ runtime. A C-compatible static archive is the build output. The code targets a 32-bit `int`; do not use `-mshort`.

**Validation status:** The owner cross-compiled Classic 0.1.0 for m68k:68000 and tested playback under WinUAE. Version 0.1.1 optimizes waveform load, vertical rotation, effect 16 (noise), and native bounded vibrato division. No change to public API or supported formats. Host reference tests passed (five formats, 18 synth effect fixtures, PCM, repeat, bounds, corruption, 576 ticks); Pritacus demo comparison to 0.1.0 passed for 30,000 ticks (register writes, DMA waits, synth buffer). The 0.1.1 target-specific native code still requires actual m68k compilation and timing validation. No precompiled Amiga library is supplied.

**0.1.4:** Optional exact noise lookahead, off by default in standalone SDK.
Call `sc_enable_prepared_noise(p,1)` before start, then call
`sc_prepare_noise(p)` from a single foreground producer between or interrupted
by serialized `sc_tick` calls on a single core. A block holds 128 bytes and
an exact PRNG checkpoint. The producer publishes complete blocks only; if
starved, the IRQ falls back to native synthesis without skipping values.
Do not call from multiple producers, or during concurrent stop/close.
This moves work out of the replay ISR; it does not eliminate the cost of
producing random values. `sc_noise_cache_misses` returns fallback byte count.
Native 68000 byte-add loop for effect 3. No change to module format.
Portable host tests with starvation and recovery passed; target assembly,
interrupt timing and peak reduction require WinUAE measurements.

**0.1.3:** Default register cache suppresses redundant AUDxPER/AUDxVOL writes
when the host exclusively owns the four Paula channels. Call
`sc_set_register_cache(p,0)` before `sc_start` to obtain the old full trace.
`sc_get_volumes(p,out)` copies four current volume values between serialized
ticks; when inactive returns zero. The native `sc_amiga_bus()` now allows
the replay to write MMIO directly without a register callback. Custom buses
remain supported. Native effect 16 uses a DBRA pointer loop; configure
`-DSC_NATIVE_NOISE_LOOP=OFF` to use the 0.1.2 loop. The demo supplies the
optional physical LED-filter callback; the standalone SDK still leaves CIA
ownership and restore to the host. All formats, PRNG sequence and DMA
restart timing remain unchanged. No Blitter in replay ISR, no Paula
attachment (it consumes a channel). Rebuild clients; no prebuilt Amiga
library is included. Host regression only; target assembly and timing need
WinUAE/hardware validation.

**0.1.2:** chunked pointer-based effect 16 PRNG, native 68000 byte rotate and word shift, and bounded word volume multiplications. Pritacus replay compared against 0.1.1 for 30,000 ticks with identical register writes and waveform bytes on host. Target assembly and target speed are not verified; no prebuilt Amiga library. Public API and formats unchanged.


## Formats

- Editable `SOARV1.0`
- Raw Packed SA and recognizable player-prefixed Packed SA (extract data; never execute the prefix)
- `@OARV1.0` historical LH compressed SOAR
- `SAULV1.0` Ultra Packed (raw LZMA1 and Adler-32)

Includes multi-song selection, synth effects 1–17, ADSR, AMF, arpeggio, sample instruments, song flow, sync and repeat. File input is a byte buffer; no filesystem dependency. Compressed inputs are expanded once at open; output is then parsed into the same table representation. Default input/expansion size limit: 512 KiB, configurable up to 32 MiB if memory permits. Instrument and table limits follow the Classic port's conservative bounds. Some nonstandard files are deliberately refused: non-V1.0 SOAR, synth lengths over 64 words, out-of-range wave-effect loop bounds, and PCM blocks requiring over 65,535 hardware words. Waveforms and PCM data are never modified in the borrowed source buffer. A DMA word contains two bytes; odd sample tails are not played.

## Build

Use an Amiga-targeted GNU m68k C toolchain, e.g. https://github.com/AmigaPorts/m68k-amigaos-gcc . Do not use a normal x86 Windows compiler for the Amiga library. Make `m68k-amigaos-gcc`, `m68k-amigaos-ar` and `m68k-amigaos-ranlib` available on PATH.

From `68K/`:

```sh
cmake -S . -B build-68000 -G Ninja "-DCMAKE_TOOLCHAIN_FILE:FILEPATH=cmake/m68k-amigaos.cmake" "-DCMAKE_BUILD_TYPE=MinSizeRel"
cmake --build build-68000
```

This selects `-m68000 -msoft-float -Os`. The archive is `build-68000/libSonicPlayback68k.a` (generator-dependent path). The host executable must be built and linked with the matching Amiga toolchain/runtime. GNU ld section garbage collection (`-Wl,--gc-sections`) can be enabled by the host if supported by its target linker. The build is source-only; it does not install a toolchain or ship a prebuilt executable.

CMake subproject:

```cmake
add_subdirectory(external/SonicPlayback/68K)
target_link_libraries(MyDemo PRIVATE SonicPlayback::Classic)
```

## Loading and playback

`sc_open` borrows the source byte buffer until `sc_close`. For compressed input, the decoded backing storage is owned by the player. Open/close use the C allocator, but no allocation takes place in `sc_tick`. The host must provide a working C runtime or compatible allocation/memory functions for a bare-metal project. The code does not perform operating-system resource takeover or install a CIA/VBlank handler.

```c
#include "SonicPlayback68k.h"

/* Must already own Paula, with audio DMA stopped. */
sc_player *p = sc_open(module_data, module_size, 0);
if (!p) { /* reject invalid input / out of memory */ }
/* If p is non-NULL: reserve sc_chip_bytes(p) in real, aligned Chip RAM.
   chip and chip_size here are supplied by the host. */
if (p && sc_start(p, 0, chip, chip_size,
        (uint32_t)(uintptr_t)chip, sc_amiga_bus(), 1) == SC_OK) {
    /* Schedule sc_tick(p) exactly sc_tick_hz(p, 0) times per second.
       Stop the scheduled callback before freeing p or the Chip RAM. */
}
```

For AmigaOS, allocate the required block with `AllocMem(..., MEMF_CHIP | MEMF_CLEAR)` (and free it after stopping), and obtain exclusive ownership of all four audio channels. A bare-metal demo must already have taken over the required hardware. The Chip RAM requirement is 514 bytes plus all PCM data rounded to even boundaries. The host must supply a real DMA-visible address corresponding to the CPU pointer; the library cannot determine whether a pointer belongs to Chip RAM. The four live synth waves are in Chip RAM so Paula sees mutations directly. `sc_start` and `sc_close` must not run inside or concurrently with the tick callback. One instance may own the four physical audio channels at a time.

For a PAL 50 Hz module, an existing 50 Hz VBlank handler can call `sc_tick` once per frame. For other rates use the host's CIA timer or equivalent accurate scheduler; read the actual rate from STBL with `sc_tick_hz`. `examples/HostVBlank.c` shows integration with an existing framework, not a standalone bootable demo. `SC_ENDED` is returned once non-repeating playback ends; it also stops audio DMA. Use `sc_sync` to obtain command 5xx's sync value. Calling `sc_stop` silences all channels, stops their DMA and waits for quiescence. Host code must restore the audio modulation, interrupt and filter state as appropriate and release resources.

### Paula and timing

`sc_amiga_bus()` uses volatile 16-bit writes to the actual custom registers at `$DFF000`. The code uses AUDxLC/AUDxLEN/AUDxPER/AUDxVOL and audio bits of DMACON. It disables audio modulation/interrupts for owned channels. It does not change graphics or disk DMA bits. On sample retrigger, audio DMA is disabled, an actual raster-line delay allows the prior DMA to stop, and the new address/length is latched before restarting. Very low periods in frequency (large period registers) require longer waits; those waits and cycle cost still need target profiling. Hardware behavior can differ from the desktop PCM emulator, particularly when restarting short PCM samples. Real Paula has fixed LRRL routing, so desktop crossfeed/stereo mix and virtual mono/quad options are not provided. An optional host `filter` callback receives E00/Exx changes; the default direct bus deliberately does not touch the CIA port or physical LED filter. If the host installs such a callback, it must preserve all unrelated CIA bits and restore the original filter state.

Reference: Amiga Hardware Reference Manual, [DMA control](https://amigadev.elowar.com/read/ADCD_2.1/Hardware_Manual_guide/node0170.html), [audio DMA stop](https://amigadev.elowar.com/read/ADCD_2.1/Hardware_Manual_guide/node00E1.html), [audio registers](https://amigadev.elowar.com/read/ADCD_2.1/Hardware_Manual_guide/node00DB.html).

## Smaller demo builds

All formats and PCM are ON by default. To omit LH, raw/prefixed Packed and PCM support, while retaining Ultra and its internal SOAR parser:

```sh
cmake -S . -B build-mini -DCMAKE_TOOLCHAIN_FILE=cmake/m68k-amigaos.cmake -DCMAKE_BUILD_TYPE=MinSizeRel -DSC_ENABLE_LH=OFF -DSC_ENABLE_PACKED=OFF -DSC_ENABLE_PCM=OFF
cmake --build build-mini
```

`SC_ENABLE_ULTRA=OFF` excludes Ultra instead. `SC_ENABLE_PCM=OFF` rejects PCM banks/instruments, even unused ones, rather than silently losing sounds. SOAR support remains because Ultra expands to SOAR. No effect-specific stripping is implemented yet. The C runtime, allocator, program header, graphics code and module all count toward a final 32 KiB intro budget. The native code sizes below are not 68k executable sizes.

## Tests

```sh
cmake -S . -B build-host -DSC_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build-host
ctest --test-dir build-host --output-on-failure
# Optional user-provided modules (not distributed):
./build-host/ClassicTests path/to/song.sa
```

Host tests require C++20 only to compare against the original `multi-C/core/Replay.hpp`; the shipping Classic library itself is C99. They cover all five formats, 18 synth effect fixtures (0–17), sample playback, multisong, stop/restart/repeat, corrupt/truncated containers, DMA address bounds and stop/wait/start ordering, sequence/period/volume/synth/sample block parity. Real Nucleogenesis SOAR, historical LH and Ultra data were additionally tested (5,568 ticks each). Overall 17,280 matched reference ticks. GCC and Clang builds passed. ASan/UBSan passed. Ten long LZMA byte-comparisons and two historical/new LH byte-comparisons passed against their expanded reference data. Desktop SDK tests still pass and all 17 original files are byte-identical.

The host MinSizeRel GNU x86-64 build measured approximately 15.8 KiB total text+data in module/codec/replay objects (not including a linked runtime or the m68k-only bus). The reduced configuration measured approximately 11.3 KiB. These are development indicators only, not a claim that a 32K Amiga demo fits or runs at 7 MHz.

## Licenses

Derived from Pyrdacor's original MIT code and the existing SonicPlayback ports. The original LICENSE and historical LH notices are included, and `ULTRA_PACKED_FORMAT.md` specifies the unchanged Ultra container. The new C99 replay and reader are a source port, not a new executable format.

## Host scheduling: replay first

Do not call sc_tick from a render loop that can exceed the tick interval. On
PAL, a 50 Hz VBlank interrupt or a correctly configured CIA timer should invoke
sc_tick independently, with serialized calls and no other concurrent access
to the active player. Do not mask interrupts for graphics. Start and stop
outside the interrupt, remove the interrupt before releasing Chip RAM or the
player, and snapshot any music synchronization values for graphics. The V0.4
demo contains an experimental Exec VBlank integration; it is not a validated
7 MHz benchmark. The SDK core is unchanged.

## V0.1.14: Compact raw notes (experimental)

`SC_COMPACT_NOTES=ON` stores raw note, instrument, flags and parameter as four unsigned bytes rather than four 32-bit integers. Transposition and effect arithmetic remain signed int. This saves 12 bytes per Voice (48 bytes for four voices), before any ABI padding; no public ABI or module-format changes. Prepared Pattern from experimental V0.1.13 is deliberately removed: target measurements regressed.

## V0.1.15: Lazy previous-note pitch (experimental)

`SC_LAZY_PORTAMENTO=ON` postpones the previous-note period lookup and previous-note arpeggio adjustment until a glide actually needs to initialize its period. Once the glide has a stored period, that lookup is unnecessary too. Current-note pitch, both arpeggio forms (including table low-byte wrapping), glide steps and stopping conditions are unchanged. No new runtime buffer or public API.

## V0.1.16: Row-local instrument pointer (experimental)

`SC_ROW_INSTRUMENT=ON` reuses a local immutable instrument pointer through note reset and sample/wave startup. No persistent cache or API change. Default OFF in standalone SDK.

## V0.1.18: Vertical waveform rotation kernel

Restores the V0.1.16 looped replay (full channel expansion regressed on A500). `SC_FAST_VERTICAL_ROTATE=ON` is an opt-in eight-byte unroll of effect 3 only. Preserves byte wrapping, valid ranges, generic fallback, timing and all other effects. Standalone default OFF.

## V0.1.19: Compile-time native-only table paths

`SC_EXPERIMENTAL_TABLES=OFF` excludes only optional prepared ADSR/AMF/instrument-arpeggio implementations and per-tick dispatch checks. All native effects remain available. Standalone default ON preserves API behavior. Disabled backends explicitly return SC_INVALID on enable, SC_OK on disable while stopped, SC_STATE while active or on null player. No public ABI layout changes. Prepared vibrato and noise remain available.

## V0.1.20: SWAR prepared noise mixer

Optional `SC_SWAR_NOISE=ON` requires `SC_UNROLL_CACHED_NOISE=ON`. Reverses physical PRNG block storage and uses independent bytewise rotate/XOR/modular-add on four bytes at once. Odd/mismatched alignments and tails use scalar code; native PRNG fallback is unchanged. No extra cache storage, ABI or module-format changes. Exact end-of-tick waveform and register-event parity does not guarantee identical intra-tick Paula DMA reads; target listening and timing validation required.

SWAR alignment: the reverse-order waveform and cache cursors are checked for matching parity. If both are odd, peel one byte before the longword path. Different parities, the tail and block boundaries use the original scalar mixer. No speculative read beyond a published 128-byte cache block. The 68000 path uses explicit word-aligned MOVE.L instructions rather than C pointer casts. Host tests instrument both actual addresses at every word operation.

## V0.1.21: isolated experimental SWAR

V0.29 SWAR regressed on the cycle-exact A500 (76 to 87 raster lines). SWAR remains OFF by default. When enabled with `SC_SWAR_NOISE=ON` and `SC_UNROLL_CACHED_NOISE=ON`, GCC/Clang now keep the complete cached-noise mixer out of the caller using `noinline`. Arithmetic, cache storage, boundaries and fallback remain unchanged. No claim of target speedup.

## V0.1.22: exact DMA wait arithmetic

`SC_FAST_DMA_WAIT=ON` replaces the compiler's constant-division expansion in `wait_for_period()` with one native 68000 unsigned word division (`DIVU.W`, 32-bit numerator). All 65,536 possible clamped old periods retain exactly `2 + (2*period+226)/227` scanlines. The maximum numerator is 131296; the quotient fits 16 bits. DMA stop/start, callbacks, register order, audio data and cache policies are unchanged. SWAR stays disabled by default. SDK option defaults OFF pending A500 timing validation; non-m68k uses portable C. `tests/dma_wait_test.c` can also be cross-compiled standalone with the option ON and executed on Amiga to verify actual target arithmetic. No new runtime storage.

## V0.1.23: batched exact DMA wait

`SC_BATCH_DMA_WAIT=ON` collects the highest old period of the channels in the tick stop mask, then clamps and computes the exact V0.1.22 wait once before processing voices. The original maximum of individual waits is identical because both the clamp and wait are monotone. No change to DMA writes, callback order or wait argument. No persistent storage or ABI change. `sc_stop()` remains unchanged to isolate the playback optimization. SDK default OFF pending target validation.

## V0.1.24: direct Paula flush

`SC_DIRECT_FLUSH=ON` selects one direct hardware branch per `flush_channel`, with one AUDx register base. The alternate bus remains callback-based. Register order, register cache, period and volume clipping, dirty state and DMA sequencing are unchanged. Only 68000 builds use the new path. SDK default OFF pending target validation. `paula_flush_test` exercises the ordered stores and cache state with simulated MMIO.

### V0.1.25 — Experimental prepared stream

Enable `-DSC_ENABLE_STREAM=ON` and include `SonicPlaybackStream68k.h`.
The default SDK and replay API are unchanged. This optional layer borrows a
stopped `sc_player`, supports repeating synth-only modules (514 chip bytes), and
splits replay into foreground `sc_stream_produce` and IRQ `sc_stream_consume`.
`sc_stream_start` takes the actual chip pointer/address and bus. It starts the
original replay against private memory and a capturing bus. Prime with seven
successful `sc_stream_produce` calls before attaching the interrupt. Afterwards
produce opportunistically until 0 (full), consume exactly at the song tick rate.
A negative producer result or non-OK consumer result is fatal; disconnect IRQ,
stop/close the stream, and only then close the player or free chip memory.
Do not call the ordinary replay APIs on the borrowed player while streaming.

The stream publishes aligned word indices with compiler barriers on single-core
GCC/Clang targets; it is not a multi-threaded/multi-core queue. Only the producer
accesses the private replay state. The consumer owns the real bus. Synchronize
visuals to `sc_stream_played`, `sc_stream_sync` and consumed volume snapshots,
not the producer. Query/snapshot IRQ-written counters with the IRQ briefly
masked on a host that needs a consistent multi-field snapshot. `sc_stream_memory`
reports the heap footprint (excluding allocator overhead). No runtime allocations
are made by either producer or consumer after open. DMA wait events are retained,
not shortened or performed in the producer. Normal PCM and nonrepeating playback
remain available via the original SDK, not this experimental stream interface.

A FIFO moves work off the interrupt but does not inherently reduce total CPU
work. Host trace parity is not cycle-accurate audio parity; waveform copy order
and register timing can differ while Paula is reading Chip RAM. Validate on
actual hardware or cycle-exact emulation before using in a production demo.

### V0.1.26 — FIFO waveform equality
Optional `SC_FAST_STREAM_COMPARE=ON` replaces the 128-byte equality check with aligned CMPM.L/DBNE on m68k. Odd addresses fall back to memcmp. No packet, replay or hardware timing changes intended. Default OFF in standalone SDK. Target timing not yet measured.

### V0.1.27 — conservative FIFO waveform write-intent tracking

Optional `SC_STREAM_DIRTY_WAVES=ON` (standalone OFF, demo ON), effective with `SC_ENABLE_STREAM=ON`. Four private flags mark synth initialization and due waveform-writing effects. The producer clears flags immediately before replay, skips comparisons for untouched waves, and still compares marked waves to retain exactly the same changed-wave packets. Effects 10 and 17 do not write waveform bytes. Existing stream consumer and public API unchanged; four private bytes plus potential structure tail padding. Native-only builds do not compile marking instructions. The caller must continue to respect the stream's exclusive ownership of replay state. Host equivalence and intent checks passed; target compilation, raster time and listening remain unverified.

### V0.1.28 — optional power-of-two voice/channel strides

`-DSC_PADDED_CHANNELS=ON -DSC_COMPACT_NOTES=ON` adds three private 32-bit words to each Voice and two to each Channel. Target compile-time checks require 128/32-byte strides on m68k. Adds 80 bytes on the 68000, no public API changes. Instrument pointer caching is independent and remains disabled by default. All translation units using internal.h must agree on layout. Default OFF; no hardware speed claim.

### V0.1.29 — bounded voice fields
Optional `SC_COMPACT_VOICE=ON` narrows bounded voice state and modulo-65536 delay counters; wide envelope positions, sustain, synth positions, volume level and portamento remain unchanged. Do not combine with `SC_PADDED_CHANNELS`. Public API unchanged. Target timing not established.
