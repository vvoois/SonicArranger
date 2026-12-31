#ifndef SONIC_PLAYBACK_TRANSITIONS_68K_H
#define SONIC_PLAYBACK_TRANSITIONS_68K_H
#include "SonicPlayback68k.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Optional transition layer. Borrows two inactive players, their input and
   independent Chip RAM buffers. Host exclusively owns all four Paula channels.
   Create/start/queue/fade/stop/destroy outside the tick interrupt; serialize
   all calls with tick. The host must keep both players, their source data
   and separate Chip RAM alive until their deck is detached.
   Both modules must have the same tick frequency. No allocation in tick. */
typedef struct sc_transition sc_transition;
typedef struct {
    sc_player *player;
    unsigned song;
    void *chip;
    size_t chip_size;
    uint32_t bus_address;
    int repeat;
} sc_transition_source;
/* Allocates a small controller and two register shadows; no hardware writes. */
sc_transition *sc_transition_create(sc_bus hardware);
void sc_transition_destroy(sc_transition *t);
sc_result sc_transition_start(sc_transition *t, sc_transition_source source);
/* Master gain 0..64, ticks 0..65535; zero ticks = immediate. Post-envelope. */
sc_result sc_transition_fade(sc_transition *t,unsigned gain,unsigned ticks);
/* Three phases, each phase_ticks long: fade outgoing AUD0/1 down;
   hand AUD0/1 to incoming, fade incoming AUD0/1 up and outgoing AUD2/3 down;
   hand AUD2/3 to incoming and fade them up. One L+R voice per pair.
   Incoming starts advancing at first handoff. No eight-channel PCM mixing.
   Reacquired sample channels restart at the last programmed DMA location;
   sample phase is not reconstructed. Both engines tick during overlap. */
sc_result sc_transition_crossfade(sc_transition *t,sc_transition_source source,unsigned phase_ticks);
sc_result sc_transition_tick(sc_transition *t);
/* 0 idle/single module, 1..3 pair transfer phases. After completion the
   outgoing player is stopped and its buffers may be reused by the host. */
unsigned sc_transition_phase(const sc_transition *t);
void sc_transition_stop(sc_transition *t);
#ifdef __cplusplus
}
#endif
#endif
