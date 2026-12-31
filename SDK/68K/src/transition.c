/* Optional four-channel Paula transition layer. The two replay engines keep
 * their own complete musical state; only the physical bus is multiplexed.
 * The ordinary sc_start/sc_tick path does not depend on this object file. */
#include "SonicPlaybackTransitions68k.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "dma_wait.h"

typedef struct deck deck;
struct sc_transition {
    sc_bus hw;
    unsigned current, phase, age, duration;
    unsigned master, from, target, fade_age, fade_duration;
    unsigned initializing, filter_deck;
    /* Two deck structures follow this header in the same allocation. */
};

struct deck {
    sc_transition *owner;
    sc_transition_source source;
    unsigned mask, dma, gain[2], filter, pending;
    /* Shadow all four AUDxLC/LEN/PER/VOL registers even when not owned.
       sent[] contains the last actual hardware volume (not raw envelope). */
    uint16_t regs[4][5], sent[4];
    int attached, ended;
};

static deck *decks(sc_transition *t) { return (deck *)(t + 1); }

static void hw(sc_transition *t, unsigned r, unsigned v) {
    t->hw.write16(t->hw.user, (uint16_t)r, (uint16_t)v);
}

/* The replay's original envelope volume remains unmodified. Both gain
 * factors are 0..64; the 32-bit product fits without overflow. */
static unsigned scaled(deck *d, unsigned i) {
    return (d->regs[i][4] * d->gain[i / 2] * d->owner->master + 2048u) >> 12;
}

static void volume(deck *d, unsigned i) {
    unsigned v = scaled(d, i);
    if ((d->mask & (1u << i)) && d->sent[i] != v) {
        hw(d->owner, 0xa8u + 16u * i, v);
        d->sent[i] = (uint16_t)v;
    }
}

static void volumes(deck *d) {
    unsigned i;
    for (i = 0; i < 4; i++) volume(d, i);
}

/* Virtual Paula bus: a replay engine can program any logical voice, but
 * only voices owned by its mask reach the physical chipset. Unowned DMA
 * requests are remembered so the latest voice state can be restored. */
static void write_bus(void *u, uint16_t r, uint16_t v) {
    deck *d = (deck *)u;
    sc_transition *t = d->owner;
    if (r >= 0xa0 && r < 0xe0) {
        unsigned i = (r - 0xa0) / 16, k = ((r - 0xa0) % 16) / 2;
        if (k < 5) {
            d->regs[i][k] = v;
            if (k == 4) { volume(d, i); return; }
        }
        if (d->mask & (1u << i)) hw(t, r, v);
        return;
    }
    if (r == 0x096) {
        unsigned bits = v & 15u, owned = bits & d->mask;
        if (v & 0x8000) d->dma |= bits;
        else {
            d->pending |= d->dma & owned;
            d->dma &= ~bits;
        }
        if (owned) hw(t, r, (v & 0x8000) ? (0x8200u | owned) : owned);
        return;
    }
    /* Global audio IRQ/modulation configuration is done once, not when
       the second replay engine starts or stops. */
    if (t->initializing && d->mask == 15u) hw(t, r, v);
}

static void wait_bus(void *u, unsigned n) {
    deck *d = (deck *)u;
    if (d->pending) {
        d->owner->hw.wait_lines(d->owner->hw.user, n);
        d->pending = 0;
    }
}

/* The Amiga has one global LED filter, not an independent filter per deck. */
static void filter_bus(void *u, int f) {
    deck *d = (deck *)u;
    sc_transition *t = d->owner;
    d->filter = !!f;
    if (d == decks(t) + t->filter_deck && d->mask && t->hw.filter)
        t->hw.filter(t->hw.user, f);
}

static void init_deck(sc_transition *t, deck *d) {
    unsigned i;
    memset(d, 0, sizeof *d);
    d->owner = t;
    d->gain[0] = d->gain[1] = 64;
    for (i = 0; i < 4; i++) d->sent[i] = 0xffffu;
}

static sc_result start_deck(deck *d, sc_transition_source s, unsigned mask) {
    sc_bus bus = {d, write_bus, wait_bus, filter_bus};
    sc_result r;
    d->source = s;
    d->mask = mask;
    r = sc_start(s.player, s.song, s.chip, s.chip_size, s.bus_address, bus, s.repeat);
    if (r == SC_OK) d->attached = 1;
    else d->mask = 0;
    return r;
}

static void stop_deck(deck *d) {
    if (d->attached) sc_stop(d->source.player);
    d->attached = 0;
    d->mask = 0;
}

sc_transition *sc_transition_create(sc_bus bus) {
    sc_transition *t;
    if (!bus.write16 || !bus.wait_lines) return NULL;
    t = (sc_transition *)calloc(1, sizeof *t + 2u * sizeof(deck));
    if (t) {
        t->hw = bus;
        t->master = 64;
        init_deck(t, decks(t));
        init_deck(t, decks(t) + 1);
    }
    return t;
}

void sc_transition_stop(sc_transition *t) {
    if (!t) return;
    stop_deck(decks(t));
    stop_deck(decks(t) + 1);
    t->phase = 0;
    t->fade_duration = 0;
    t->master = 64;
}

void sc_transition_destroy(sc_transition *t) {
    if (t) { sc_transition_stop(t); free(t); }
}

sc_result sc_transition_start(sc_transition *t, sc_transition_source s) {
    sc_result r;
    if (!t || !s.player) return SC_INVALID;
    if (decks(t)[0].attached || decks(t)[1].attached) return SC_STATE;
    t->current = t->filter_deck = 0;
    t->phase = 0;
    t->master = 64;
    t->fade_duration = 0;
    init_deck(t, decks(t));
    init_deck(t, decks(t) + 1);
    t->initializing = 1;
    r = start_deck(decks(t), s, 15);
    t->initializing = 0;
    return r;
}

sc_result sc_transition_fade(sc_transition *t, unsigned gain, unsigned ticks) {
    if (!t || gain > 64 || ticks > 65535) return SC_INVALID;
    if (!decks(t)[t->current].attached && !t->phase) return SC_STATE;
    t->from = t->master;
    t->target = gain;
    t->fade_age = 0;
    t->fade_duration = ticks;
    if (!ticks) {
        t->master = gain;
        volumes(decks(t));
        volumes(decks(t) + 1);
    }
    return SC_OK;
}

/* Subtraction-based overlap test avoids overflowing an end address. */
static int overlaps(uint64_t a, size_t n, uint64_t b, size_t m) {
    return (a <= b) ? b - a < n : a - b < m;
}

sc_result sc_transition_crossfade(sc_transition *t, sc_transition_source s,
                                  unsigned ticks) {
    deck *a, *b;
    sc_result r;
    if (!t || !s.player || !ticks || ticks > 65535) return SC_INVALID;
    a = decks(t) + t->current;
    b = decks(t) + (t->current ^ 1u);
    if (!a->attached || a->ended || t->phase || b->attached) return SC_STATE;
    if (s.player == a->source.player ||
        sc_tick_hz(s.player, s.song) != sc_tick_hz(a->source.player, a->source.song) ||
        overlaps((uintptr_t)s.chip, s.chip_size,
                 (uintptr_t)a->source.chip, a->source.chip_size) ||
        overlaps(s.bus_address, s.chip_size,
                 a->source.bus_address, a->source.chip_size)) return SC_INVALID;
    /* Prepare the next replay and its private wave/sample memory now, not
       in the interrupt. Mask zero prevents writes to the outgoing deck. */
    init_deck(t, b);
    b->gain[0] = b->gain[1] = 0;
    r = start_deck(b, s, 0);
    if (r != SC_OK) return r;
    t->phase = 1;
    t->age = 0;
    t->duration = ticks;
    return SC_OK;
}

/* A handoff is a physical DMA transaction: mute, stop, wait the required
 * raster interval, transfer ownership, restore the incoming latches,
 * and only then re-enable incoming DMA. No sample-phase reconstruction. */
static void handoff(deck *a, deck *b, unsigned mask) {
    sc_transition *t = a->owner;
    unsigned i, k, wait = 2, start = b->dma & mask;
    for (i = 0; i < 4; i++) if (mask & (1u << i)) {
        unsigned n = wait_for_period(a->regs[i][3]);
        if (n > wait) wait = n;
        hw(t, 0xa8 + 16 * i, 0);
        a->sent[i] = 0;
    }
    hw(t, 0x096, mask);
    t->hw.wait_lines(t->hw.user, wait);
    a->mask &= ~mask;
    b->mask |= mask;
    for (i = 0; i < 4; i++) if (mask & (1u << i)) {
        for (k = 0; k < 4; k++) hw(t, 0xa0 + 16 * i + 2 * k, b->regs[i][k]);
        b->sent[i] = 0xffffu;
        volume(b, i);
    }
    if (start) hw(t, 0x096, 0x8200u | start);
}

static unsigned ramp(unsigned from, unsigned to, unsigned age, unsigned duration) {
    return (from * (duration - age) + to * age + duration / 2u) / duration;
}

static sc_result run(deck *d) {
    sc_result r;
    if (d->ended) return SC_ENDED;
    r = sc_tick(d->source.player);
    if (r == SC_ENDED) d->ended = 1;
    return r;
}

sc_result sc_transition_tick(sc_transition *t) {
    deck *a, *b;
    sc_result r;
    if (!t) return SC_INVALID;
    a = decks(t) + t->current;
    b = decks(t) + (t->current ^ 1u);
    if (!a->attached && !t->phase) return SC_STATE;

    /* Update the post-envelope master ramp, then the active pair ramps. */
    if (t->fade_duration) {
        t->master = ramp(t->from, t->target, ++t->fade_age, t->fade_duration);
        if (t->fade_age == t->fade_duration) t->fade_duration = 0;
    }
    if (t->phase) {
        unsigned g = ramp(0, 64, ++t->age, t->duration);
        if (t->phase == 1) a->gain[0] = 64 - g;
        else if (t->phase == 2) { a->gain[1] = 64 - g; b->gain[0] = g; }
        else b->gain[1] = g;
    }

    /* Both full replay states advance during phase 2. In phase 3 only the
       incoming engine runs. An early outgoing EOF is allowed. */
    if (t->phase != 3) {
        r = run(a);
        if (r < 0) { sc_transition_stop(t); return r; }
        volumes(a);
    }
    if (t->phase >= 2) {
        r = run(b);
        if (r != SC_OK) { sc_transition_stop(t); return r; }
        volumes(b);
    }

    if (t->phase && t->age == t->duration) {
        t->age = 0;
        if (t->phase == 1) {
            handoff(a, b, 3);  /* AUD0/1: left + right */
            t->phase = 2;
        } else if (t->phase == 2) {
            handoff(a, b, 12); /* AUD2/3: right + left */
            stop_deck(a);
            t->phase = 3;
            t->filter_deck = t->current ^ 1u;
            if (t->hw.filter) t->hw.filter(t->hw.user, b->filter);
        } else {
            t->current ^= 1u;
            t->phase = 0;
        }
    }
    if (!t->phase && decks(t)[t->current].ended) {
        sc_transition_stop(t);
        return SC_ENDED;
    }
    return SC_OK;
}

unsigned sc_transition_phase(const sc_transition *t) {
    return t ? t->phase : 0;
}
