#ifndef SC_INTERNAL_H
#define SC_INTERNAL_H
#include "SonicPlayback68k.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#if INT_MAX < 2147483647
#error "Classic requires a 32-bit int (do not use -mshort)."
#endif
#ifndef SC_ENABLE_LH
#define SC_ENABLE_LH 1
#endif
#ifndef SC_ENABLE_ULTRA
#define SC_ENABLE_ULTRA 1
#endif
#ifndef SC_ENABLE_PACKED
#define SC_ENABLE_PACKED 1
#endif
#ifndef SC_ENABLE_PCM
#define SC_ENABLE_PCM 1
#endif
#ifndef SC_NATIVE_NOISE_LOOP
#define SC_NATIVE_NOISE_LOOP 1
#endif
#ifndef SC_CACHE_INSTRUMENT_POINTERS
#define SC_CACHE_INSTRUMENT_POINTERS 0
#endif
#ifndef SC_UNROLL_CACHED_NOISE
#define SC_UNROLL_CACHED_NOISE 0
#endif
#ifndef SC_SWAR_NOISE
#define SC_SWAR_NOISE 0
#endif
#if SC_SWAR_NOISE && !SC_UNROLL_CACHED_NOISE
#error "SWAR requires unrolled cached mixer"
#endif
#ifndef SC_FAST_WAVE_COPY
#define SC_FAST_WAVE_COPY 0
#endif
#ifndef SC_LAZY_PORTAMENTO
#define SC_LAZY_PORTAMENTO 0
#endif
#ifndef SC_ROW_INSTRUMENT
#define SC_ROW_INSTRUMENT 0
#endif
#ifndef SC_FAST_VERTICAL_ROTATE
#define SC_FAST_VERTICAL_ROTATE 0
#endif
#ifndef SC_EXPERIMENTAL_TABLES
#define SC_EXPERIMENTAL_TABLES 1
#endif
#define SC_MIN(a,b) ((a)<(b)?(a):(b))
#define SC_MAX(a,b) ((a)>(b)?(a):(b))
static inline unsigned be16(const uint8_t *p){return ((unsigned)p[0]<<8)|p[1];}
static inline uint32_t be32(const uint8_t *p){return ((uint32_t)be16(p)<<16)|be16(p+2);}
static inline int s8(int v){return ((v&255)^128)-128;}
static inline int s16(int v){return ((v&65535)^32768)-32768;}
typedef struct {const uint8_t *data; size_t count;} Table;
typedef struct {const uint8_t *data; size_t len,chipoff;} Sample;
typedef struct {int Speed,PatternLength,StartPos,StopPos,RepeatPos,TicksPerSecond;} Song;
/* Raw pattern fields are unsigned bytes, never transposed in storage.
 * AdvanceVoice widens Value and Instrument to int before applying signed
 * transposes. RowNote retains original raw bytes for hold/FX/arp semantics. */
#ifndef SC_COMPACT_NOTES
#define SC_COMPACT_NOTES 0
#endif
#if SC_COMPACT_NOTES
typedef struct {uint8_t Value,Instrument,Flags,Param;} Note;
#else
typedef struct {int Value,Instrument,Flags,Param;} Note;
#endif
/* Every instrument field is decoded from a signed big-endian word.
 * Preserve int arithmetic by ordinary C integer promotion. Only storage
 * changes; dynamic voice state remains 32-bit. */
#ifndef SC_COMPACT_INSTRUMENTS
#define SC_COMPACT_INSTRUMENTS 0
#endif
#if SC_COMPACT_INSTRUMENTS
typedef int16_t InstrumentField;
#else
typedef int InstrumentField;
#endif
typedef struct sc_instrument {
 InstrumentField SynthMode,SampleWaveNo,Length,Repeat,Volume,FineTuning,Portamento,VibDelay,VibSpeed,VibLevel;
 InstrumentField AmfWave,AmfDelay,AmfLength,AmfRepeat,AdsrWave,AdsrDelay,AdsrLength,AdsrRepeat,SustainPt,SustainVal;
 InstrumentField Effect1,Effect,Effect2,Effect3,EffectDelay;
 const uint8_t *arp;
} Instrument;
/* Optional power-of-two strides. This changes private storage only.
 * Do not enable with wide notes: their Voice layout differs. */
#ifndef SC_PADDED_CHANNELS
#define SC_PADDED_CHANNELS 0
#endif
#if SC_PADDED_CHANNELS && !SC_COMPACT_NOTES
#error "SC_PADDED_CHANNELS requires SC_COMPACT_NOTES"
#endif
/* Narrow only fields with proven bounds. Delays are modulo-65536
 * counters, including signed-word reloads. Keep legacy wide envelope
 * positions, synth positions, sustain, volume level and portamento. */
#ifndef SC_COMPACT_VOICE
#define SC_COMPACT_VOICE 0
#endif
#if SC_COMPACT_VOICE && SC_PADDED_CHANNELS
#error "Compact Voice and padded Voice are separate experiments"
#endif
#if SC_COMPACT_VOICE
typedef int16_t VoiceSigned;
typedef uint16_t VoiceUnsigned;
#else
typedef int VoiceSigned;
typedef int VoiceUnsigned;
#endif
typedef struct {
 uint8_t *SynthWave;
 const struct sc_instrument *instrument_ptr; /* set only on valid instrument selection */
 VoiceSigned HasInstrument,Instrument,CurrNote,PrevNote,FineTuning,PitchBend,Volume,VolumeSlide;
 VoiceUnsigned VibratoPos,VibratoDelay;
 VoiceSigned PortamentoValue;
 int Portamento,AdsrPos,SustainPos;
 VoiceUnsigned AdsrDelay;
 int AmfPos;
 VoiceUnsigned AmfDelay;
 int SynthEffectPos,SynthPos;
 VoiceUnsigned SynthDelay,ArpeggioPos,SimpleArpeggioPos;
 int VolumeLevel;
 VoiceUnsigned Flags,SyntheticMode,SampleRepeat;
 Note RowNote;
#if SC_PADDED_CHANNELS
 uint32_t stride_padding[3];
#endif
} Voice;
typedef struct {uint32_t addr; unsigned len,period,volume; int dma,dirty;
#if SC_PADDED_CHANNELS
 uint32_t stride_padding[2];
#endif
} Channel;
#if SC_PADDED_CHANNELS && defined(__m68k__)
/* Fail compilation instead of silently assuming the compiler's ABI. */
typedef char sc_voice_stride_must_be_128[(sizeof(Voice)==128)?1:-1];
typedef char sc_channel_stride_must_be_32[(sizeof(Channel)==32)?1:-1];
#endif
#define NOISE_BLOCK 128u
#define NOISE_SLOTS 16u
typedef struct { uint32_t v[56]; unsigned a,b; } NoiseState;
typedef struct { uint8_t bytes[NOISE_BLOCK]; NoiseState end; } NoiseBlock;
typedef struct {
    NoiseBlock blocks[NOISE_SLOTS]; NoiseState producer;
    volatile uint32_t produced, consumed; /* single core, IRQ consumer */
    uint32_t misses; unsigned fallback;
} NoiseCache;
/* Predecoded instrument arpeggio transition. Two byte loads, no
 * header decoding or tail scanning on each tick. Slot 0 unused. */
typedef struct {uint8_t offset,next;} ArpStep;
typedef struct {const ArpStep *table[4];} ArpProgram;
typedef struct {int8_t delta; uint8_t next;} AmfStep;
struct sc_player {
 sc_format format; uint8_t *owned; Table songs,positions,notes,instruments,waves,adsr,amf;
 Sample *samples; unsigned sample_count; Instrument *inst; size_t chip_need;
 Song song; Voice voices[4]; Channel channels[4]; sc_bus bus; uint8_t *chip; uint32_t chipaddr;
 int active,repeat,Speed,PatternLength,OverLinePos,OverPatternPos,SongSpeedPos,SyncValue,CurrentPosition,MasterVolume,UseLowPassFilter;
 uint32_t noise[56]; unsigned noise_a,noise_b; NoiseCache *noise_cache;
 uint16_t last_period[4],last_volume[4]; int register_cache;
#if defined(__m68k__)
 int direct_paula;
#endif
 const int16_t **vibrato_map; /* optional immutable per-instrument table */
 ArpProgram *arp_map; /* optional immutable per-instrument transition tables */
 const AmfStep **amf_map; /* NULL entry: generic; sentinel: disabled */
 uint8_t *adsr_product; /* 65 rows of 256 exact unsigned scaled products */
 /* Private tail field: layout remains consistent across reference objects. */
 uint8_t stream_wave_dirty[4]; /* conservative write intent, cleared by FIFO producer */
};
uint8_t *sc_unpack_ultra(const uint8_t *,size_t,size_t,size_t *);
uint8_t *sc_unpack_lh(const uint8_t *,size_t,size_t,size_t *);
int sc_parse(sc_player *,const uint8_t *,size_t);
Song sc_song_at(const sc_player *,unsigned);
#if defined(__m68k__)
int sc_is_direct_bus(sc_bus);
#endif
#endif
