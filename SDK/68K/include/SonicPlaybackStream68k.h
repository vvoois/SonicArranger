#ifndef SONICPLAYBACK_STREAM68K_H
#define SONICPLAYBACK_STREAM68K_H
#include "SonicPlayback68k.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Experimental, synth-only, repeating song. Single-core SPSC FIFO: one
 * foreground producer, one serialized IRQ consumer. The player is borrowed
 * exclusively until stream close; never call sc_tick/start/stop on it yourself.
 * Start/stop/close only with the consumer interrupt disconnected. No allocations
 * in produce/consume. Call consume at sc_tick_hz, not at producer speed. */
typedef struct sc_stream sc_stream;
sc_stream *sc_stream_open(sc_player *player);
sc_result sc_stream_start(sc_stream *,unsigned song,void *chip,size_t bytes,uint32_t addr,sc_bus bus);
/* Produce one complete packet: 1=published, 0=full, negative=fatal. */
int sc_stream_produce(sc_stream *);
/* Empty FIFO is a latched fault, not a dropped musical tick. Stop/ restart. */
sc_result sc_stream_consume(sc_stream *);
unsigned sc_stream_queued(const sc_stream *);
unsigned sc_stream_min_queued(const sc_stream *); /* after consumption, excludes startup */
uint32_t sc_stream_played(const sc_stream *);
uint32_t sc_stream_underruns(const sc_stream *);
uint32_t sc_stream_noise_misses(const sc_stream *); /* applied ticks only */
unsigned sc_stream_sync(const sc_stream *);
unsigned sc_stream_arpeggios(const sc_stream *);
void sc_stream_volumes(const sc_stream *,unsigned out[4]);
size_t sc_stream_memory(void); /* extra heap bytes, excludes allocator overhead */
void sc_stream_stop(sc_stream *);
void sc_stream_close(sc_stream *);
#ifdef __cplusplus
}
#endif
#endif
