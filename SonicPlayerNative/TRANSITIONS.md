# Playback transitions — SDK 1.2.0 / Classic 0.1.30

## Scope and compatibility

This release adds application-level transitions without changing the existing four-voice SA format, file loader, pattern commands, instrument effects, ADSR, AMF, arpeggio or pitch logic. The old Classic `sc_start` / `sc_tick` interface remains available; applications that do not reference the transition object need not link it. Desktop ABI major version remains 1; `sap_api_version()` returns `0x00010002`.

| Feature | Desktop (`multi-C`) | Classic (`68K`) |
|---|---|---|
| Fade-in/out | Linear PCM16 gain after replay | Linear post-envelope Paula volume |
| Crossfade | Two independent four-voice replay states mixed into the same output | LR-pair handoff using four physical voices |
| Unit | Output sample frames | Replay ticks |
| Unity | 65536 (Q16) | 64 (Paula) |
| Start | Immediate or actual end of outgoing playback | Explicit host request |
| Allocations | During open, start, queue and render | Controller allocation and module setup outside tick |

The 32/64-track format and stereo instruments are deliberately not introduced here.

## Desktop C API

Include `SonicPlayback.h` and link `SonicPlayback::Static` or `SonicPlayback::Shared`. A frame is one sample per output channel (not a byte count); multiply seconds by sample rate. All calls on a given handle must be serialized. `sap_last_error()` supplies thread-local error text after a failed call; read it before another API call. Functions return `SAP_OK`/`SAP_ERROR` unless otherwise documented.

| Function | Contract |
|---|---|
| `sap_fade(p, gain, frames)` | Retarget master gain from its current audible value to 0..65536 over `frames`; zero frames applies immediately. Reaching zero does not stop replay. |
| `sap_fade_at_end(p, frames)` | Schedule fade-out across actual final frames; disables repeat. |
| `sap_fade_stop(p, frames)` | Fade audible output to zero and end rendering; cancels a queued overlap, but preserves an already active mix until silence. |
| `sap_crossfade(p, source, subsong, frames, automatic)` | Queue an independent replay of source's originally loaded module; `automatic=0` starts on next render, `1` at actual outgoing end. One transition at a time, repeat disabled. |
| `sap_render(p, output, frames)` | Return actual rendered frame count, 0 at EOF or -1 on error; unwritten output is zero-filled. |

`source` need not be started and may be closed after a successful queue call. Both decks use the destination's rate, output channels, PAL/NTSC/filter/interpolation and stereo mix settings. Mono, stereo and four-channel output remain available. Quad is four mixed output channels, not eight output channels. `sap_format` and `sap_subsong_count` still describe the destination's originally loaded module; `sap_start` restarts that module. A caller implementing a playlist should maintain its own list/metadata. `sap_stop` discards both active/queued decks immediately. A zero-frame automatic crossfade produces a gapless join. Zero-frame manual crossfade changes decks immediately.

### Example: start muted, fade in, then crossfade at the real end

```c
#include "SonicPlayback.h"

/* The caller opens a and b with sap_open_file() or sap_open_memory(), checks
   return values and writes each returned frame block to its audio device. */
int prepare_playlist_pair(sap_player *a, sap_player *b) {
    const uint32_t rate = 48000;
    if (sap_start(a, 0, rate, 2, SAP_PAL) != SAP_OK) return SAP_ERROR;
    if (sap_fade(a, 0, 0) != SAP_OK) return SAP_ERROR;
    if (sap_fade(a, 65536, rate) != SAP_OK) return SAP_ERROR;
    return sap_crossfade(a, b, 0, 2 * rate, 1);
}

/* Call repeatedly on a serialized render thread. 'out' holds 512 stereo frames. */
int32_t pull(sap_player *a, int16_t out[512 * 2]) {
    return sap_render(a, out, 512);
}
```

A successful queue owns the necessary module data, so `sap_close(b)` is safe immediately afterwards. After the last deck, rendering returns 0. For a separate single-track fade-out, call `sap_fade_at_end(a, 2 * rate)` instead of queuing an incoming deck. For an interactive stop, call `sap_fade_stop(a, rate)` and keep pulling output until 0.

### Implementation and latency

`core/Transitions.hpp` contains the shared mixer. It promotes native signed PCM8 samples to PCM16 (`sample * 256`), then applies linear complementary weights per frame. The master ramp acts on the result; neither deck's tracker state is altered. The 64-bit intermediates prevent overflow. With unity gain and no crossfade, output samples match the old PCM16 conversion exactly.

Automatic mode retains a sliding tail of PCM frames until replay detects its actual finite end. This handles tempo changes and jumps without estimating track length; it uses the inherited finite-playback rule (first backward sequence transition ends playback). The requested overlap is bounded at 30 seconds; actual overlap is shortened if the outgoing song is shorter. If the incoming song ends early, it contributes silence during the remainder of the overlap. Transitions are linear, not equal-power. They do not synchronize beats, time-stretch or normalize loudness. A manual transition may fade against silence if the outgoing song ends before the specified interval.

Lookahead memory is roughly `seconds * sample_rate * channels * 2` bytes of PCM plus container and replay overhead. Example: two seconds, 48 kHz stereo = 384,000 bytes. It also incurs initial render-ahead CPU cost. The API can allocate during rendering; do not call it from an allocation-free hard-real-time audio callback. Already rendered/queued samples are not modified by later control changes. Source and target must be valid modules, and one transition must complete before queuing another.

The native player uses a compatible extension of this mixer. Its `cancelScheduled()` retains the outgoing PCM tail while replacing an unstarted automatic plan, and `setScheduledDuration()` changes a not-yet-started transition. `queueImmediate()` starts a user-directed transition at the next render frame even during another overlap or fade-stop. In that case, it renders a bounded PCM snapshot of the existing mixed signal, restores the absolute output cursor, suppresses superseded promotion events, and crossfades that snapshot into the new deck. It must be called after collecting existing switch events. This permits retargeting without nesting unbounded replay engines, at the cost of synchronous rendering of up to the requested overlap duration. The SDK's public C API retains its original one-transition-at-a-time contract; these new methods are native-player-only.

The optional `stopAtSwitch` render boundary lets the playlist enqueue the next entry before the promoted track is consumed further; audible UI updates follow absolute emitted-frame offsets. The host associates each switch with the actual module path, list index and subsong instead of assuming sequential playlist indices.

## Classic C99 API

Include `SonicPlaybackTransitions68k.h` and link `SonicPlayback::Classic`. Keep each input byte buffer alive until `sc_close`; decoded data belongs to its player. The caller allocates separate, word-aligned, DMA-visible Chip RAM for each player using `sc_chip_bytes()`. `bus_address` must be the actual corresponding physical address (not an arbitrary virtual pointer). Keep source buffers and players alive through handoff. The controller borrows them; it does not close players or free their Chip RAM. Do not mix direct `sc_tick`/`sc_stop` calls on attached players with the controller.

| Function | Contract |
|---|---|
| `sc_transition_create(bus)` | Allocate controller and two register shadows. Does not acquire hardware resources. NULL on failure. |
| `sc_transition_start(t, source)` | Start first inactive player on all four channels; unity gain. |
| `sc_transition_fade(t, gain, ticks)` | Linear master gain 0..64 over 0..65535 ticks. Zero ticks applies immediately; zero gain does not stop playback. |
| `sc_transition_crossfade(t, source, phase_ticks)` | Prepare a second inactive player, then schedule three equal-length phases (1..65535 ticks each). |
| `sc_transition_tick(t)` | Call exactly at the active module tick rate; returns SC_OK, SC_ENDED or an error. No allocation in tick. |
| `sc_transition_phase(t)` | 0 = idle/single deck, 1..3 = crossfade phases. After return to 0 the outgoing player is detached. |
| `sc_transition_stop(t)` / `sc_transition_destroy(t)` | Stop owned DMA and detach both decks; destroy also frees controller. |

Start/queue/stop/destroy must run outside the tick interrupt; serialize all calls, including fades and phase queries, against the tick handler. The host owns the four Paula channels, resource arbitration, clock, interrupt setup and restoration of hardware state. Both subsongs must have the same tick frequency. The wrapper rejects the same player object or overlapping Chip RAM regions, including overlapping bus addresses.

### Three-phase LR-pair handoff

The physical routing is Paula AUD0=left, AUD1=right, AUD2=right, AUD3=left. The same channel indices are preserved in both logical players.

| Phase | AUD0 + AUD1 | AUD2 + AUD3 |
|---|---|---|
| Start | A full | A full |
| 1 | A 64→0; transfer at end | A full |
| 2 | B 0→64 | A 64→0; transfer at end |
| 3 | B full | B 0→64 |
| Complete | B full | B full |

For example, `phase_ticks=25` at 50 Hz gives three half-second phases (1.5 s total). B starts advancing at phase 2, not while A alone fades in phase 1. Both replay engines advance their full logical states during phase 2. At each transfer, the controller mutes the outgoing channels, disables their DMA, waits the required raster interval, restores incoming address/length/period/volume latches and enables only the incoming owned DMA. Unowned register writes remain in a private shadow.

The master gain is applied after the original envelope/channel volume: `round(raw * pair * master / 4096)`. The real chip has 65 volume steps, so fades are quantized. No physical channel ever belongs to both engines. Reacquired sample playback starts at the last programmed DMA address: the exact intra-sample phase is not reconstructed. The global LED filter follows A until the second handoff and then B, if a host filter callback exists. An early outgoing EOF is allowed; if incoming ends during the transfer, both decks stop and the result is returned to the host. There is no automatic song-end prediction on Classic; request the transition while the outgoing module is still playing. The host may fade to zero and explicitly stop at the scheduled tick.

### Example: two preloaded sources

```c
#include "SonicPlaybackTransitions68k.h"

/* The host has already opened the modules and allocated separate Chip RAM.
   Each source contains player, zero-based song, chip pointer, byte count,
   physical bus address, and repeat flag. All four audio channels are owned. */
int begin(sc_transition *t, sc_transition_source a) {
    if (sc_transition_start(t, a) != SC_OK) return -1;
    if (sc_transition_fade(t, 0, 0) != SC_OK) return -1;
    return sc_transition_fade(t, 64, 50); /* one second at 50 Hz */
}

/* Invoke in foreground, with tick serialized. */
int change_song(sc_transition *t, sc_transition_source b) {
    return sc_transition_crossfade(t, b, 25); /* 1.5 s total at 50 Hz */
}

/* The host's existing CIA or suitable VBlank handler calls this once/tick. */
sc_result replay_tick(sc_transition *t) {
    return sc_transition_tick(t);
}
```

Allocate the controller using `sc_transition_create(host_bus)` before `begin`. At shutdown, stop the host timer and call `sc_transition_destroy(t)` before closing either attached player and releasing its memory. Prepared-noise users should maintain their existing foreground preparation contract for both active players; never run multiple producers for a single player.

### 68000 cost and limitations

Classic requires two module states and two Chip RAM allocations during overlap (514 bytes each for synth-only modules, more for PCM). Its tick path does not allocate or use floating point. However, the controller intercepts the hardware bus, disables the existing direct-MMIO fast path, and both replay engines run during the middle phase. This adds CPU/raster cost and DMA handoff waits. No claim is made that crossfade fits every A500 raster budget: measure using WinUAE and real hardware, particularly for heavily modulated synth instruments and low sample periods. Existing direct replay remains preferable in size/timing-critical demos that do not need transitions.

## Validation and release boundary

Host regression tests cover old-format replay, exact PCM gain and overlap, chunk-size parity, source lifetime, gapless transitions, automatic end fades, fade-stop, chaining and mock Paula register ownership / DMA ordering. The source bundle contains no prebuilt Amiga or Windows binaries. The Windows GUI and m68k-specific compiler paths, real audio and raster timing remain local validation items.
