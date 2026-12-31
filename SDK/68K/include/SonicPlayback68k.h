/* SonicPlayback Classic prototype, derived from Pyrdacor's MIT replay. */
#ifndef SONICPLAYBACK68K_H
#define SONICPLAYBACK68K_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct sc_player sc_player;
typedef enum { SC_SOAR=1, SC_PACKED, SC_PLAYER_PREFIXED, SC_LH, SC_ULTRA } sc_format;
typedef enum { SC_OK=0, SC_ENDED=1, SC_INVALID=-1, SC_MEMORY=-2, SC_STATE=-3 } sc_result;
/* All four DMA channels must be exclusively owned by host. Bus addresses are
   16-bit offsets from DFF000. wait_lines must wait at least the requested
   complete raster lines; filter may be NULL. No allocation from callbacks. */
typedef struct {
    void *user;
    void (*write16)(void *, uint16_t, uint16_t);
    void (*wait_lines)(void *, unsigned);
    void (*filter)(void *, int);
} sc_bus;
/* The player borrows input until sc_close. No filesystem dependency.
   max_expanded limits individual expanded data and total LH reconstruction.
   Zero selects 512 KiB. No hardware is touched by open or close of inactive player. */
sc_player *sc_open(const void *input, size_t size, size_t max_expanded);
sc_format sc_get_format(const sc_player *p);
unsigned sc_subsongs(const sc_player *p);
unsigned sc_tick_hz(const sc_player *p, unsigned song);
/* Chip RAM required: 2 silent bytes, four mutable 128-byte waves, and PCM.
   chip must be word-aligned, bus_address the corresponding actual DMA address.
   The host owns the memory until sc_stop; call only outside tick interrupt. */
size_t sc_chip_bytes(const sc_player *p);
sc_result sc_start(sc_player *p, unsigned song, void *chip, size_t chip_size,
                   uint32_t bus_address, sc_bus bus, int repeat);
/* Call exactly sc_tick_hz times/second, from host CIA or suitable VBlank.
   Serialized calls only. No allocations or floating point in tick. */
sc_result sc_tick(sc_player *p);
unsigned sc_sync(const sc_player *p);
/* Snapshot after/between serialized ticks; zero if not active. */
void sc_get_volumes(const sc_player *p,unsigned out[4]);
/* Default ON: suppress redundant AUDxPER/AUDxVOL writes while exclusively
   owning the channels. Disable before start for bus-trace parity tests.
   Never suppress DMA transitions or address/length changes. */
sc_result sc_set_register_cache(sc_player *p,int enabled);
/* Optional exact PRNG lookahead. Configure while stopped. On a single-core
   host call sc_prepare_noise from foreground, never concurrently with another
   producer or stop/close. Tick may interrupt it. No OS calls or allocations
   in prepare/tick. Returns 1 if one block produced, 0 if no work.
   If starved, tick generates the original sequence synchronously. */
sc_result sc_enable_prepared_noise(sc_player *p,int enabled);
/* Optional exact vibrato deltas, deduplicated by signed instrument level.
   Configure while stopped. No allocation or division in the enabled tick path.
   SC_MEMORY leaves the previous configuration unchanged. Default OFF. */
sc_result sc_enable_prepared_vibrato(sc_player *p,int enabled);
/* With SC_EXPERIMENTAL_TABLES=OFF, enabling prepared arpeggio, ADSR or
   AMF returns SC_INVALID while stopped; disabling returns SC_OK.
   Native musical effects remain supported. */
/* Optional predecoded instrument arpeggio offsets and loop transitions.
   Configure while stopped; default OFF. SC_MEMORY leaves old mode intact.
   Simple pattern-command arpeggios and period arithmetic are unchanged. */
sc_result sc_enable_prepared_arpeggio(sc_player *p,int enabled);
/* Optional 16,640-byte ADSR product table (default OFF). Configure while
   stopped. Preserves both truncations, unclamped intermediate volume,
   signed out-of-range instrument volumes, and envelope state transitions. */
sc_result sc_enable_prepared_adsr(sc_player *p,int enabled);
/* Optional predecoded AMF signed deltas and loop transitions, default OFF.
   Configure while stopped. Noncanonical envelopes keep the original path.
   Delay, pitch clamp, laser AMF synth effect and all other effects unchanged. */
sc_result sc_enable_prepared_amf(sc_player *p,int enabled);
/* Diagnostic count of active table-arpeggio voices after a serialized tick. */
unsigned sc_active_table_arpeggios(const sc_player *p);
unsigned sc_prepare_noise(sc_player *p);
unsigned sc_noise_prepare_pending(const sc_player *p);
uint32_t sc_noise_cache_misses(const sc_player *p);
void sc_stop(sc_player *p);
void sc_close(sc_player *p);
/* Direct custom-chip bus; only compiled for m68k. No OS resource acquisition,
   no interrupt install, no CIA filter change. Caller owns hardware. */
#if defined(__m68k__)
sc_bus sc_amiga_bus(void);
#endif
#ifdef __cplusplus
}
#endif
#endif
