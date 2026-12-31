/* Integer tick replay derived from SonicArranger2026 by Pyrdacor (MIT).
 * No sample-rate mixer, emulator, heap use, or floating point in this file. */
#include "internal.h"
#define CMD(n) ((n).Flags&15)
#define ARP(n) (((n).Flags>>4)&3)
static const uint16_t NotePeriods[] = {
    0x0000,
    0x3580, 0x3280, 0x2fa0, 0x2d00, 0x2a60, 0x2800, 0x25c0, 0x23a0, 0x21a0, 0x1fc0, 0x1e00, 0x1c50,
    0x1ac0, 0x1940, 0x17d0, 0x1680, 0x1530, 0x1400, 0x12e0, 0x11d0, 0x10d0, 0x0fe0, 0x0f00, 0x0e28,
    0x0d60, 0x0ca0, 0x0be8, 0x0b40, 0x0a98, 0x0a00, 0x0970, 0x08e8, 0x0868, 0x07f0, 0x0780, 0x0714,
    0x06b0, 0x0650, 0x05f4, 0x05a0, 0x054c, 0x0500, 0x04b8, 0x0474, 0x0434, 0x03f8, 0x03c0, 0x038a,
    0x0358, 0x0328, 0x02fa, 0x02d0, 0x02a6, 0x0280, 0x025c, 0x023a, 0x021a, 0x01fc, 0x01e0, 0x01c5,
    0x01ac, 0x0194, 0x017d, 0x0168, 0x0153, 0x0140, 0x012e, 0x011d, 0x010d, 0x00fe, 0x00f0, 0x00e2,
    0x00d6, 0x00ca, 0x00be, 0x00b4, 0x00aa, 0x00a0, 0x0097, 0x008f, 0x0087, 0x007f, 0x0078, 0x0071,
    0x006b, 0x0065, 0x005f, 0x005a, 0x0055, 0x0050, 0x004b, 0x0047, 0x0043, 0x003f, 0x003c, 0x0038,
    0x0035, 0x0032, 0x002f, 0x002d, 0x002a, 0x0028, 0x0025, 0x0023, 0x0021, 0x001f, 0x001e, 0x001c,
    0xffff};
static const uint8_t VibratoTable[] = {
    0x00, 0x03, 0x06, 0x09, 0x0c, 0x10, 0x13, 0x16, 0x19, 0x1c, 0x1f, 0x22, 0x25, 0x28, 0x2b, 0x2e,
    0x31, 0x34, 0x36, 0x39, 0x3c, 0x3f, 0x42, 0x44, 0x47, 0x49, 0x4c, 0x4e, 0x51, 0x53, 0x56, 0x58,
    0x5a, 0x5c, 0x5e, 0x60, 0x62, 0x64, 0x66, 0x68, 0x6a, 0x6c, 0x6d, 0x6f, 0x70, 0x72, 0x73, 0x74,
    0x76, 0x77, 0x78, 0x79, 0x7a, 0x7b, 0x7b, 0x7c, 0x7d, 0x7d, 0x7e, 0x7e, 0x7e, 0x7f, 0x7f, 0x7f,
    0x7f, 0x7f, 0x7f, 0x7f, 0x7e, 0x7e, 0x7d, 0x7d, 0x7c, 0x7c, 0x7b, 0x7a, 0x79, 0x78, 0x77, 0x76,
    0x75, 0x74, 0x72, 0x71, 0x70, 0x6e, 0x6c, 0x6b, 0x69, 0x67, 0x65, 0x63, 0x61, 0x5f, 0x5d, 0x5b,
    0x59, 0x57, 0x54, 0x52, 0x50, 0x4d, 0x4b, 0x48, 0x45, 0x43, 0x40, 0x3d, 0x3b, 0x38, 0x35, 0x32,
    0x2f, 0x2c, 0x29, 0x27, 0x24, 0x20, 0x1d, 0x1a, 0x17, 0x14, 0x11, 0x0e, 0x0b, 0x08, 0x05, 0x02,
    0xff, 0xfc, 0xf9, 0xf6, 0xf2, 0xef, 0xec, 0xe9, 0xe6, 0xe3, 0xe0, 0xdd, 0xda, 0xd7, 0xd4, 0xd1,
    0xce, 0xcb, 0xc9, 0xc6, 0xc3, 0xc0, 0xbe, 0xbb, 0xb8, 0xb6, 0xb3, 0xb1, 0xae, 0xac, 0xaa, 0xa8,
    0xa5, 0xa3, 0xa1, 0x9f, 0x9d, 0x9b, 0x99, 0x98, 0x96, 0x94, 0x93, 0x91, 0x90, 0x8e, 0x8d, 0x8c,
    0x8a, 0x89, 0x88, 0x87, 0x86, 0x86, 0x85, 0x84, 0x84, 0x83, 0x83, 0x82, 0x82, 0x82, 0x82, 0x82,
    0x82, 0x82, 0x82, 0x82, 0x82, 0x83, 0x83, 0x84, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x8b,
    0x8c, 0x8d, 0x8f, 0x90, 0x92, 0x93, 0x95, 0x97, 0x98, 0x9a, 0x9c, 0x9e, 0xa0, 0xa2, 0xa4, 0xa6,
    0xa9, 0xab, 0xad, 0xb0, 0xb2, 0xb5, 0xb7, 0xba, 0xbc, 0xbf, 0xc2, 0xc4, 0xc7, 0xca, 0xcd, 0xd0,
    0xd3, 0xd6, 0xd9, 0xdb, 0xde, 0xe2, 0xe5, 0xe8, 0xeb, 0xee, 0xf1, 0xf4, 0xf7, 0xfa, 0xfd, 0x00};

/* Numerator <= 512 and divisor is signed 16-bit. Avoid __divsi3 on 68000. */
static inline int vib_div(int n,int d){
#if defined(__m68k__) && defined(__GNUC__)
    __asm__("divs.w %1,%0" : "+d"(n) : "d"((int16_t)d) : "cc");
    return (int16_t)n;
#else
    return n/d;
#endif
}
/* Tables are built before playback; note command 4 can enable vibrato even
 * if the instrument starts with delay FF. Include every nonzero level.
 * The parser bounds instrument count to 255. Signed division and rounding
 * exactly match the old path, including negative instrument levels. */
sc_result sc_enable_prepared_vibrato(sc_player *p,int enabled){
    size_t i,j,n,unique=0;const int16_t **map;int16_t *values;
    if(!p||p->active)return SC_STATE;
    if(!enabled){free(p->vibrato_map);p->vibrato_map=NULL;return SC_OK;}
    if(p->vibrato_map)return SC_OK;
    n=p->instruments.count;
    for(i=0;i<n;i++){
        int level=p->inst[i].VibLevel;
        if(!level)continue;
        for(j=0;j<i&&p->inst[j].VibLevel!=level;j++){}
        if(j==i)++unique;
    }
    if(!unique)return SC_OK;
    map=malloc(n*sizeof *map+unique*256u*sizeof *values);
    if(!map)return SC_MEMORY;
    values=(int16_t *)(map+n);
    for(i=0;i<n;i++){
        int level=p->inst[i].VibLevel;unsigned phase;
        if(!level){map[i]=NULL;continue;}
        for(j=0;j<i&&p->inst[j].VibLevel!=level;j++){}
        if(j<i){map[i]=map[j];continue;}
        map[i]=values;
        for(phase=0;phase<256;phase++)
            *values++=(int16_t)vib_div(s8(VibratoTable[phase])*4,level);
    }
    p->vibrato_map=map;return SC_OK;
}
/* These volume operands are signed words (instrument fields, capped volume,
 * and master volume). Avoid the general 32-bit multiplication helper. */
static inline int volume_mul(int a,int b){
#if defined(__m68k__) && defined(__GNUC__)
    __asm__("muls.w %1,%0" : "+d"(a) : "d"((int16_t)b) : "cc");return a;
#else
    return a*b;
#endif
}
/* The envelope has two independent truncations, not a single combined
 * multiply. The same 65 x 256 byte table handles both. MasterVolume is
 * 0..63 (initial value 63, command masks with 0x3f); WaveByte is 0..255.
 * Instrument volume is a signed word on load, so preserve the native
 * multiplication for values outside 0..64 until the normal slide clamps it. */
#if SC_EXPERIMENTAL_TABLES
sc_result sc_enable_prepared_adsr(sc_player *p,int enabled){
    unsigned a,b;uint8_t *table;
    if(!p||p->active)return SC_STATE;
    if(!enabled){free(p->adsr_product);p->adsr_product=NULL;return SC_OK;}
    if(p->adsr_product)return SC_OK;
    table=malloc(65u*256u);if(!table)return SC_MEMORY;
    for(a=0;a<=64;a++)for(b=0;b<256;b++)table[(a<<8)|b]=(uint8_t)((a*b)>>6);
    p->adsr_product=table;return SC_OK;
}
#else
/* Only the optional lookup backend is excluded; native effects remain. */
sc_result sc_enable_prepared_adsr(sc_player *p,int enabled){
    if(!p||p->active)return SC_STATE;
    return enabled?SC_INVALID:SC_OK;
}
#endif
static inline uint8_t noise_mix(uint32_t w,unsigned value){
#if defined(__m68k__) && defined(__GNUC__)
    /* Upper 8 bits of the 31-bit PRNG value, and 8-bit rotate. */
    __asm__("swap %0\n\tlsr.w #7,%0" : "+d"(w) :: "cc");
    __asm__("rol.b #2,%0" : "+d"(value) :: "cc");
    return (uint8_t)(value+(uint8_t)w);
#else
    return (uint8_t)(((value<<2)|(value>>6))+(w>>23));
#endif
}
static int PeriodOf(int note){return note<0||note>=(int)(sizeof NotePeriods/sizeof *NotePeriods)?0:NotePeriods[note];}
static inline int WaveByte(Table waves,int wave,int index){int32_t at=(int32_t)wave*128+index;return at<0||(uint32_t)at>=waves.count*128?0:waves.data[at];}
/* Predecode only canonical 0..128 byte envelopes. Unusual signed lengths,
 * cross-bank positions and malformed bank references retain native semantics.
 * AmfPos is reset on instrument load and advanced only here. */
#if SC_EXPERIMENTAL_TABLES
static const AmfStep amf_disabled={0,0};
static unsigned amf_preparable(const sc_player *p,const Instrument *inst){
    int len=inst->AmfLength,rep=inst->AmfRepeat;
    if(len<0||rep<0||len+rep>128||len+rep==0||inst->AmfWave<0||
       (size_t)inst->AmfWave>=p->amf.count)return 0;
    return (unsigned)(len+rep);
}
sc_result sc_enable_prepared_amf(sc_player *p,int enabled){
    size_t i,n,count=0;const AmfStep **map;AmfStep *steps;
    if(!p||p->active)return SC_STATE;
    if(!enabled){free(p->amf_map);p->amf_map=NULL;return SC_OK;}
    if(p->amf_map)return SC_OK;
    n=p->instruments.count;if(!n)return SC_OK;
    for(i=0;i<n;i++)count+=amf_preparable(p,&p->inst[i]);
    map=malloc(n*sizeof *map+count*sizeof *steps);if(!map)return SC_MEMORY;
    steps=(AmfStep *)(map+n);
    for(i=0;i<n;i++){
        const Instrument *inst=&p->inst[i];unsigned j,total=amf_preparable(p,inst);
        if((((unsigned)inst->AmfLength+(unsigned)inst->AmfRepeat)&65535u)==0){map[i]=&amf_disabled;continue;}
        if(!total){map[i]=NULL;continue;}
        map[i]=steps;
        for(j=0;j<total;j++){
            steps->delta=(int8_t)s8(WaveByte(p->amf,inst->AmfWave,(int)j));
            steps->next=(uint8_t)(j+1u<total?j+1u:(unsigned)(inst->AmfLength-(inst->AmfRepeat==0)));
            ++steps;
        }
    }
    p->amf_map=map;return SC_OK;
}
#else
/* Only the optional lookup backend is excluded; native effects remain. */
sc_result sc_enable_prepared_amf(sc_player *p,int enabled){
    if(!p||p->active)return SC_STATE;
    return enabled?SC_INVALID:SC_OK;
}
#endif
static inline int Byte(const Voice *c,int i){return i>=0&&i<128?s8(c->SynthWave[i]):0;}
static inline void SetByte(Voice *c,int i,int value){if(i>=0&&i<128)c->SynthWave[i]=(uint8_t)value;}
/* Same subtractive PRNG as desktop, integer scaling for Next(256).
   Product / (2^31-1) equals top eight bits for 0 <= sample < 2^31-1. */
static void noise_init(sc_player *p){int i,k,ii=0;uint32_t mj=161803398u-0x5a,mk=1;p->noise[55]=mj;for(i=1;i<55;i++){ii+=21;if(ii>=55)ii-=55;p->noise[ii]=mk;mk=mj>=mk?mj-mk:2147483647u-(mk-mj);mj=p->noise[ii];}for(k=1;k<5;k++)for(i=1;i<56;i++){int n=i+30;uint32_t a,b;if(n>=55)n-=55;a=p->noise[i];b=p->noise[1+n];p->noise[i]=a>=b?a-b:2147483647u-(b-a);}p->noise_a=0;p->noise_b=21;}
static inline int noise_raw(sc_player *p){uint32_t a,b,v;if(++p->noise_a>=56)p->noise_a=1;if(++p->noise_b>=56)p->noise_b=1;a=p->noise[p->noise_a];b=p->noise[p->noise_b];v=a>=b?a-b:2147483647u-(b-a);p->noise[p->noise_a]=v;return (int)(v>>23);}
/* One publisher (foreground) and one IRQ consumer on a single CPU.
 * Retain the previous block's end checkpoint until the consumer advances.
 * Publish only complete blocks, with one aligned longword store. */
#if defined(__GNUC__)
#define NOISE_BARRIER() __asm__ volatile("" ::: "memory")
#else
#define NOISE_BARRIER() ((void)0)
#endif
static int noise_ahead(uint32_t a,uint32_t b){uint32_t d=a-b;return d!=0&&d<0x80000000u;}
/* Store each completed noise block in reverse physical order for SWAR.
 * Logical cursor, PRNG state, publication and checkpoints are unchanged. */
#if SC_SWAR_NOISE
#define NOISE_INDEX(pos) (NOISE_BLOCK-1u-((pos)&(NOISE_BLOCK-1u)))
#define NOISE_STORE_ASM "move.b %[w],-(%[out])\n\t"
#define NOISE_STORE_C(out,w) (*--(out)=(uint8_t)((w)>>23))
#else
#define NOISE_INDEX(pos) ((pos)&(NOISE_BLOCK-1u))
#define NOISE_STORE_ASM "move.b %[w],(%[out])+\n\t"
#define NOISE_STORE_C(out,w) (*(out)++=(uint8_t)((w)>>23))
#endif
static unsigned noise_slot(uint32_t pos){return (pos>>7)&(NOISE_SLOTS-1u);}
sc_result sc_enable_prepared_noise(sc_player *p,int enabled){
    if(!p||p->active)return SC_STATE;
    if(!enabled){free(p->noise_cache);p->noise_cache=NULL;return SC_OK;}
    if(!p->noise_cache)p->noise_cache=calloc(1,sizeof *p->noise_cache);
    return p->noise_cache?SC_OK:SC_MEMORY;
}
unsigned sc_noise_prepare_pending(const sc_player *p){
    const NoiseCache *c;uint32_t pos,read;
    if(!p||!p->active||!(c=p->noise_cache))return 0;
    pos=c->produced;read=c->consumed;
    return !noise_ahead(pos,read)||pos-(read&~(NOISE_BLOCK-1u))<(NOISE_SLOTS-1u)*NOISE_BLOCK;
}
unsigned sc_prepare_noise(sc_player *p){
    NoiseCache *c;NoiseBlock *b;uint32_t pos;unsigned left,a,z;uint32_t *v;uint8_t *out;
    if(!sc_noise_prepare_pending(p))return 0;
    c=p->noise_cache;pos=c->produced;
    b=&c->blocks[noise_slot(pos)];a=c->producer.a;z=c->producer.b;v=c->producer.v;
    out=b->bytes;
#if SC_SWAR_NOISE
    out+=NOISE_BLOCK;
#endif
    left=NOISE_BLOCK;
    while(left){
        uint32_t *pa,*pb;unsigned run;
        if(++a==56)a=1;
        if(++z==56)z=1;
        run=SC_MIN(left,SC_MIN(56u-a,56u-z));pa=v+a;pb=v+z;
#if defined(__m68k__) && defined(__GNUC__) && SC_NATIVE_NOISE_LOOP
        {uint16_t k=(uint16_t)(run-1u);uint32_t w;
         __asm__ volatile("1: move.l (%[pa]),%[w]\n\t"
            "sub.l (%[pb])+,%[w]\n\tbpl.s 2f\n\tadd.l #0x7fffffff,%[w]\n"
            "2: move.l %[w],(%[pa])+\n\tswap %[w]\n\tlsr.w #7,%[w]\n\t"
            NOISE_STORE_ASM "dbra %[k],1b"
            :[pa] "+&a"(pa),[pb] "+&a"(pb),[out] "+&a"(out),[k] "+d"(k),[w] "=&d"(w)::"cc","memory");}
#else
        {unsigned i;for(i=0;i<run;i++){uint32_t w=*pa-*pb++;if(w&0x80000000u)w+=2147483647u;*pa++=w;NOISE_STORE_C(out,w);}}
#endif
        a+=run-1;z+=run-1;left-=run;
    }
    c->producer.a=a;c->producer.b=z;b->end=c->producer;
    NOISE_BARRIER();c->produced=pos+NOISE_BLOCK;return 1;
}
uint32_t sc_noise_cache_misses(const sc_player *p){return p&&p->noise_cache?p->noise_cache->misses:0;}
static inline int noise_next(sc_player *p){
    NoiseCache *c=p->noise_cache;uint32_t pos;
    if(!c)return noise_raw(p);
    pos=c->consumed;
    if(noise_ahead(c->produced,pos)){
        unsigned v=c->blocks[noise_slot(pos)].bytes[NOISE_INDEX(pos)];
        c->fallback=0;c->consumed=pos+1;return (int)v;
    }
    if(!c->fallback){ /* previous complete block is retained by publisher */
        const NoiseState *e=&c->blocks[noise_slot(pos-1)].end;
        memcpy(p->noise,e->v,sizeof p->noise);p->noise_a=e->a;p->noise_b=e->b;
        c->fallback=1;
    }
    ++c->misses;c->consumed=pos+1;return noise_raw(p);
}
static void noise_cache_reset(sc_player *p){
    NoiseCache *c=p->noise_cache;unsigned i;
    if(!c)return;
    c->produced=c->consumed=c->misses=0;c->fallback=1;
    memcpy(c->producer.v,p->noise,sizeof p->noise);c->producer.a=p->noise_a;c->producer.b=p->noise_b;
    for(i=0;i<NOISE_SLOTS-1;i++)sc_prepare_noise(p);
}
static void noise_native_wave(sc_player *p,uint8_t *q,unsigned n){
                unsigned a=p->noise_a,b=p->noise_b;
                uint32_t *noise=p->noise;
                /* Process until either of the circular indices wraps. The hot
                 * loop no longer checks both wraps or indexes the table. */
                while(n){
                    uint16_t k;unsigned run;uint32_t *pa,*pb;
                    if(++a>=56)a=1;
                    if(++b>=56)b=1;
                    run=SC_MIN(n,SC_MIN(56u-a,56u-b));
                    pa=noise+a;pb=noise+b;
#if defined(__m68k__) && defined(__GNUC__) && SC_NATIVE_NOISE_LOOP
                    /* 68000: one subtract/conditional modular correction per
                     * PRNG value, direct predecrement wave and DBRA. Keep
                     * PRNG state and output exactly as in the portable loop. */
                    {
                        uint32_t w,value;k=(uint16_t)(run-1u);
                        __asm__ volatile(
                            "1: move.l (%[pa]),%[w]\n\t"
                            "sub.l (%[pb])+,%[w]\n\t"
                            "bpl.s 2f\n\t"
                            "add.l #0x7fffffff,%[w]\n"
                            "2: move.l %[w],(%[pa])+\n\t"
                            "swap %[w]\n\tlsr.w #7,%[w]\n\t"
                            "move.b -(%[q]),%[v]\n\teori.b #5,%[v]\n\t"
                            "rol.b #2,%[v]\n\tadd.b %[w],%[v]\n\t"
                            "move.b %[v],(%[q])\n\tdbra %[k],1b"
                            : [pa] "+&a"(pa),[pb] "+&a"(pb),[q] "+&a"(q),[k] "+d"(k),[w] "=&d"(w),[v] "=&d"(value)
                            : : "cc","memory");
                    }
#else
                    for(k=run;k;k--){
                        uint32_t w=*pa-*pb++;unsigned value=(unsigned)(*--q)^5u;
                        if(w&0x80000000u)w+=2147483647u;
                        *pa++=w;
                        *q=noise_mix(w,value);
                    }
#endif
                    a+=run-1;b+=run-1;n-=run;
                }p->noise_a=a;p->noise_b=b;

}
#if SC_SWAR_NOISE
/* Independent modulo-256 lane arithmetic; no typed aliasing of waveform bytes. */
static inline uint32_t noise_mix4(uint32_t a,uint32_t b){
    a=(((a&UINT32_C(0x3f3f3f3f))<<2)|((a&UINT32_C(0xc0c0c0c0))>>6))^UINT32_C(0x14141414);
    return ((a&UINT32_C(0x7f7f7f7f))+(b&UINT32_C(0x7f7f7f7f)))^((a^b)&UINT32_C(0x80808080));
}
#ifdef SC_TEST_SWAR_ALIGNMENT
static unsigned swar_word_checks;
#endif
static inline void noise_mix_word(uint8_t *q,const uint8_t *v){
    uint32_t a,b;
#ifdef SC_TEST_SWAR_ALIGNMENT
    if(((uintptr_t)q | (uintptr_t)v)&1u)abort();
    ++swar_word_checks;
#endif
#if defined(__m68k__) && defined(__GNUC__)
    __asm__ volatile("move.l (%[q]),%[a]\n\tmove.l (%[v]),%[b]"
       :[a] "=&d"(a),[b] "=&d"(b):[q] "a"(q),[v] "a"(v):"cc","memory");
    a=noise_mix4(a,b);
    __asm__ volatile("move.l %[a],(%[q])"::[a] "d"(a),[q] "a"(q):"cc","memory");
#else
    memcpy(&a,q,4);memcpy(&b,v,4);a=noise_mix4(a,b);memcpy(q,&a,4);
#endif
}
#endif
/* Keep the experimental SWAR mixer out of the replay hot function.
 * No change to scalar builds or lane arithmetic. */
#if SC_SWAR_NOISE && defined(__GNUC__)
__attribute__((noinline))
#endif
static void noise_cached_wave(sc_player *p,uint8_t *q,unsigned n){
    NoiseCache *c=p->noise_cache;
    while(n){
        uint32_t pos=c->consumed,produced=c->produced;
        if(noise_ahead(produced,pos)){
            unsigned run=SC_MIN(n,NOISE_BLOCK-(pos&(NOISE_BLOCK-1u)));
#if SC_SWAR_NOISE
            const uint8_t *v=c->blocks[noise_slot(pos)].bytes+NOISE_BLOCK-(pos&(NOISE_BLOCK-1u));
            unsigned scalar=run;
            /* Both pointers descend. Do not cross block bounds or issue odd-address MOVE.L. */
            if(!(((uintptr_t)q^(uintptr_t)v)&1u)&&scalar>=4){
                if((uintptr_t)q&1u){unsigned w=*--q;*q=(uint8_t)((((w<<2)|(w>>6))^20u)+*--v);--scalar;}
                while(scalar>=4){q-=4;v-=4;noise_mix_word(q,v);scalar-=4;}
            }
#define SC_MIX_NOISE_ASM "add.b -(%[v]),%[w]\n\t"
#define SC_MIX_NOISE_C (*--v)
#else
            const uint8_t *v=c->blocks[noise_slot(pos)].bytes+(pos&(NOISE_BLOCK-1u));
            unsigned scalar=run;
#define SC_MIX_NOISE_ASM "add.b (%[v])+,%[w]\n\t"
#define SC_MIX_NOISE_C (*v++)
#endif
#if SC_UNROLL_CACHED_NOISE
            /* One DBRA per eight bytes. ROL8(w ^ 5,2) == ROL8(w,2) ^ 20.
             * Keep the XOR mask in a register; byte writes preserve the
             * reverse wave traversal and forward PRNG consumption order.
             * Every run is confined to the published noise block. */
#if defined(__m68k__) && defined(__GNUC__) && SC_NATIVE_NOISE_LOOP
#define SC_MIX_BYTE "move.b -(%[q]),%[w]\n\t" \
                    "rol.b #2,%[w]\n\t" \
                    "eor.b %[mask],%[w]\n\t" \
                    SC_MIX_NOISE_ASM \
                    "move.b %[w],(%[q])\n\t"
            {
                unsigned groups=scalar>>3,tail=scalar&7u,w,mask=20u;
                uint16_t k;
                if(groups){k=(uint16_t)(groups-1u);
                    __asm__ volatile("1: " SC_MIX_BYTE SC_MIX_BYTE SC_MIX_BYTE SC_MIX_BYTE
                        SC_MIX_BYTE SC_MIX_BYTE SC_MIX_BYTE SC_MIX_BYTE "dbra %[k],1b"
                        :[q] "+&a"(q),[v] "+&a"(v),[k] "+&d"(k),[w] "=&d"(w)
                        :[mask] "d"(mask):"cc","memory");
                }
                if(tail){k=(uint16_t)(tail-1u);
                    __asm__ volatile("1: " SC_MIX_BYTE "dbra %[k],1b"
                        :[q] "+&a"(q),[v] "+&a"(v),[k] "+&d"(k),[w] "=&d"(w)
                        :[mask] "d"(mask):"cc","memory");
                }
            }
#undef SC_MIX_BYTE
#else
#define SC_MIX_BYTE do {unsigned w=*--q;*q=(uint8_t)((((w<<2)|(w>>6))^20u)+SC_MIX_NOISE_C);} while(0)
            {unsigned groups=scalar>>3,tail=scalar&7u;
                while(groups--){SC_MIX_BYTE;SC_MIX_BYTE;SC_MIX_BYTE;SC_MIX_BYTE;SC_MIX_BYTE;SC_MIX_BYTE;SC_MIX_BYTE;SC_MIX_BYTE;}
                while(tail--){SC_MIX_BYTE;}
            }
#undef SC_MIX_BYTE
#endif
#else
#if defined(__m68k__) && defined(__GNUC__) && SC_NATIVE_NOISE_LOOP
            uint16_t k=(uint16_t)(run-1u);unsigned w;
            __asm__ volatile("1: move.b -(%[q]),%[w]\n\t"
                "eori.b #5,%[w]\n\trol.b #2,%[w]\n\tadd.b (%[v])+,%[w]\n\t"
                "move.b %[w],(%[q])\n\tdbra %[k],1b"
                :[q] "+&a"(q),[v] "+&a"(v),[k] "+d"(k),[w] "=&d"(w)::"cc","memory");
#else
            unsigned i;for(i=0;i<run;i++){unsigned w=(unsigned)(*--q)^5u;*q=(uint8_t)(((w<<2)|(w>>6))+*v++);}
#endif
#endif
#undef SC_MIX_NOISE_ASM
#undef SC_MIX_NOISE_C
            (void)scalar;
            c->fallback=0;c->consumed=pos+run;n-=run;
        }else{
            if(!c->fallback){const NoiseState *e=&c->blocks[noise_slot(pos-1)].end;
                memcpy(p->noise,e->v,sizeof p->noise);p->noise_a=e->a;p->noise_b=e->b;c->fallback=1;}
            noise_native_wave(p,q,n);c->misses+=n;c->consumed=pos+n;return;
        }
    }
}
static void location(sc_player *p,int t,size_t offset,size_t len){Channel *h=&p->channels[t];uint32_t addr;unsigned words;/* AUDxLEN=0 means 65536 words, never write it. */if(len<2||offset>p->chip_need||len>p->chip_need-offset){offset=0;len=2;}words=(unsigned)SC_MIN(len/2,65535u);addr=p->chipaddr+(uint32_t)offset;if(h->addr!=addr||h->len!=words){h->addr=addr;h->len=words;h->dirty=1;}}
/* The instrument bank is immutable and lives until sc_close. A note
 * without a new instrument retains the same pointer. Invalid instruments
 * and key-off clear HasInstrument before any later dereference. */
static inline const Instrument *voice_instrument(const sc_player *p,const Voice *c){
#if SC_CACHE_INSTRUMENT_POINTERS
    (void)p;return c->instrument_ptr;
#else
    return &p->inst[c->Instrument];
#endif
}
static void ClrTrackInst(sc_player *p,int t,Voice *c){p->channels[t].volume=0;location(p,t,0,2);c->Volume=0;c->VolumeLevel=0;c->HasInstrument=0;c->SampleRepeat=0;
#if SC_CACHE_INSTRUMENT_POINTERS
 c->instrument_ptr=NULL;
#endif
}
#if SC_ROW_INSTRUMENT
#define RI_PARAM ,const Instrument *inst
#define RI_LOCAL
#define RI_ARG ,inst
#define RI_RESULT const Instrument *
#define RI_SUCCESS inst
#else
#define RI_PARAM
#define RI_LOCAL const Instrument *inst=voice_instrument(p,c);
#define RI_ARG
#define RI_RESULT int
#define RI_SUCCESS 1
#endif
static void SetTrackInst(sc_player *p,Voice *c RI_PARAM){RI_LOCAL c->FineTuning=s8(inst->FineTuning);c->AdsrDelay=inst->AdsrDelay;c->AdsrPos=0;c->SustainPos=0;c->AmfDelay=inst->AmfDelay;c->AmfPos=0;c->SynthEffectPos=inst->Effect2;c->SynthPos=0;c->SynthDelay=inst->EffectDelay;c->ArpeggioPos=0;c->SimpleArpeggioPos=0;c->VolumeLevel=(volume_mul(c->Volume,p->MasterVolume)>>6)*4;c->Flags=0;}
static RI_RESULT LoadTrackInst(sc_player *p,int t,Voice *c,int number){const Instrument *inst;if(number<=0||(size_t)number>p->instruments.count){ClrTrackInst(p,t,c);return 0;}inst=&p->inst[number-1];c->HasInstrument=1;c->Instrument=number-1;
#if SC_CACHE_INSTRUMENT_POINTERS
 c->instrument_ptr=inst;
#endif
 c->Volume=inst->Volume;c->PortamentoValue=SC_MAX(0,inst->Portamento);c->Portamento=0;c->VibratoPos=0;c->VibratoDelay=inst->VibDelay;SetTrackInst(p,c RI_ARG);return RI_SUCCESS;}
#if SC_ENABLE_PCM
static int LoadTrackSample(sc_player *p,int t,Voice *c RI_PARAM){RI_LOCAL int sample=inst->SampleWaveNo;unsigned words;Sample *s;if(sample<0||(unsigned)sample>=p->sample_count||!p->samples[sample].len){ClrTrackInst(p,t,c);c->Flags|=1;return 0;}s=&p->samples[sample];words=(inst->Length&65535)+(inst->Repeat==1?0:inst->Repeat&65535);location(p,t,s->chipoff,SC_MIN((size_t)words*2,s->len));c->SampleRepeat=1;return 1;}
#else
static int LoadTrackSample(sc_player *p,int t,Voice *c RI_PARAM){
#if SC_ROW_INSTRUMENT
 (void)inst;
#endif
 ClrTrackInst(p,t,c);return 0;}
#endif
/* Synth startup copies 0..128 bytes in 16-byte blocks. On a 68000
 * even alignment suffices for MOVE.L; no 4-byte alignment is required.
 * Retain memcpy for unaligned module input or any nonstandard size. */
#if SC_FAST_WAVE_COPY
static inline void copy_synth_wave(uint8_t *dst,const uint8_t *src,size_t bytes){
    if(!bytes)return;
    if(bytes>128u||(bytes&15u)||(((uintptr_t)dst|(uintptr_t)src)&1u)){
        memcpy(dst,src,bytes);return;
    }
#if defined(__m68k__) && defined(__GNUC__)
    {
        uint16_t k=(uint16_t)((bytes>>4)-1u);
        __asm__ volatile("1: move.l (%[src])+,(%[dst])+\n\t"
            "move.l (%[src])+,(%[dst])+\n\t"
            "move.l (%[src])+,(%[dst])+\n\t"
            "move.l (%[src])+,(%[dst])+\n\t"
            "dbra %[k],1b"
            :[src] "+&a"(src),[dst] "+&a"(dst),[k] "+&d"(k)::"cc","memory");
    }
#else
    /* Portable equivalent for host comparison; no unaligned typed access. */
    do {memcpy(dst,src,16);dst+=16;src+=16;bytes-=16;} while(bytes);
#endif
}
#else
#define copy_synth_wave(dst,src,bytes) memcpy((dst),(src),(bytes))
#endif
static int LoadTrackSynth(sc_player *p,int t,Voice *c RI_PARAM){RI_LOCAL int words=inst->Length,bytes=SC_MIN(128,((words+7)/8)*16),i;
#if SC_STREAM_DIRTY_WAVES
 p->stream_wave_dirty[t]=1;
#endif
 location(p,t,2+128*t,(size_t)words*2);if(inst->SampleWaveNo>=0&&(size_t)inst->SampleWaveNo<p->waves.count&&bytes>=0)copy_synth_wave(c->SynthWave,p->waves.data+((size_t)inst->SampleWaveNo<<7),(size_t)bytes);else for(i=0;i<bytes;i++)c->SynthWave[i]=(uint8_t)WaveByte(p->waves,inst->SampleWaveNo,i);c->SampleRepeat=0;return 1;}
#if SC_ENABLE_PCM
static void RepeatSample(sc_player *p,int t,Voice *c){const Instrument *inst;Sample *s;size_t start;if(!c->SampleRepeat)return;c->SampleRepeat=0;if(!c->HasInstrument)return;inst=voice_instrument(p,c);if(inst->Repeat==0)return;if(inst->Repeat==1||inst->SampleWaveNo<0||(unsigned)inst->SampleWaveNo>=p->sample_count){location(p,t,0,2);return;}s=&p->samples[inst->SampleWaveNo];start=(size_t)(inst->Length&65535)*2;if(start>=s->len){location(p,t,0,2);return;}location(p,t,s->chipoff+start,SC_MIN((size_t)(inst->Repeat&65535)*2,s->len-start));}
#else
static void RepeatSample(sc_player *p,int t,Voice *c){(void)p;(void)t;(void)c;}
#endif
static int ArpeggioByte(const Instrument *inst,int offset){int n;if(offset<0||offset>=78)return 0;if(offset<48)return inst->arp[offset];for(n=48;n<=offset;n++)if(!inst->arp[n])return 0;return inst->arp[offset]<128?inst->arp[offset]:63;}
/* All three tables share ArpeggioPos across rows, so allocate enough
 * states for the largest reachable position of ANY table of an instrument.
 * SetTrackInst resets position to zero. A transition either advances below
 * its wrapped limit or resets to length (both bounded by 255). Preserve the
 * legacy byte-tail interpretation, including zero/overflow loop lengths. */
#if SC_EXPERIMENTAL_TABLES
static unsigned arp_states(const Instrument *inst){
    unsigned n=1,t;
    for(t=0;t<3;t++){
        unsigned length=ArpeggioByte(inst,t*16),end=(length+ArpeggioByte(inst,t*16+1))&255u;
        n=SC_MAX(n,length+1u);n=SC_MAX(n,end);
    }
    return n;
}
sc_result sc_enable_prepared_arpeggio(sc_player *p,int enabled){
    size_t i,n,total=0;ArpProgram *map;ArpStep *steps;
    if(!p||p->active)return SC_STATE;
    if(!enabled){free(p->arp_map);p->arp_map=NULL;return SC_OK;}
    if(p->arp_map)return SC_OK;
    n=p->instruments.count;if(!n)return SC_OK;
    for(i=0;i<n;i++)total+=3u*arp_states(&p->inst[i]);
    /* Parser caps instruments at 255; maximum 256 states per table. */
    map=malloc(n*sizeof *map+total*sizeof *steps);if(!map)return SC_MEMORY;
    steps=(ArpStep *)(map+n);
    for(i=0;i<n;i++){
        const Instrument *inst=&p->inst[i];unsigned t,pos,states=arp_states(inst);
        map[i].table[0]=NULL;
        for(t=0;t<3;t++){
            unsigned base=t*16,length=ArpeggioByte(inst,base),end=(length+ArpeggioByte(inst,base+1))&255u;
            map[i].table[t+1]=steps;
            for(pos=0;pos<states;pos++){
                steps->offset=(uint8_t)ArpeggioByte(inst,base+2+pos);
                steps->next=(uint8_t)(pos+1u>=end?length:pos+1u);
                ++steps;
            }
        }
    }
    p->arp_map=map;return SC_OK;
}
#else
/* Only the optional lookup backend is excluded; native effects remain. */
sc_result sc_enable_prepared_arpeggio(sc_player *p,int enabled){
    if(!p||p->active)return SC_STATE;
    return enabled?SC_INVALID:SC_OK;
}
#endif
/* Diagnostic snapshot outside measured sc_tick; does not change replay. */
unsigned sc_active_table_arpeggios(const sc_player *p){
    unsigned t,n=0;if(!p||!p->active)return 0;
    for(t=0;t<4;t++)if(p->voices[t].HasInstrument&&!(p->voices[t].Flags&1)&&ARP(p->voices[t].RowNote))++n;
    return n;
}
static void ApplyNoteEffect(sc_player *p,Voice *c,Note note)
{
        c->PitchBend = 0;
        c->VolumeSlide = 0;
        int param = note.Param;
        int signedParam = s8(param);
        switch (CMD(note))
        {
        case 0x1:
            c->PitchBend = signedParam;
            break;
        case 0x2:
            c->AdsrPos = param;
            break;
        case 0x4: // the vibrato starts now (speed and level stay those of the instrument)
            c->VibratoDelay = 0;
            break;
        case 0x5: // the sync value for the program that plays the music
            p->SyncValue = param;
            break;
        case 0x6:
            p->MasterVolume = param & 0x3f;
            break;
        case 0x7:
            c->PortamentoValue = param;
            break;
        case 0x8:
            c->PortamentoValue = 0;
            break;
        case 0x9:
            if (param > 0 && param <= 64)
                p->PatternLength = param;
            break;
        case 0xa:
            c->VolumeSlide = signedParam;
            break;
        case 0xb:
            p->OverLinePos = param - 1;
            p->OverPatternPos = p->PatternLength;
            break;
        case 0xc:
            c->Volume = SC_MIN(64, param);
            c->VolumeLevel = (volume_mul(p->MasterVolume,c->Volume) >> 6) * 4;
            break;
        case 0xd:
            p->OverPatternPos = p->PatternLength;
            break;
        case 0xe: // the power LED: 0 turns the filter on, other values turn it off
            p->UseLowPassFilter = param == 0;
            break;
        case 0xf:
            if (signedParam > 0 && signedParam <= 16)
                p->Speed = param;
            break;
        default:
            break;
        }
    }
static void ShackWave(sc_player *p,Voice *c,int e1,int e2,int e3)
{
        int value = WaveByte(p->waves, e1, e2 + c->SynthEffectPos);
        for (int i = e2; i <= e3; i += 1)
            SetByte(c,i, Byte(c,i) + value);
    }
static void Morph(sc_player *p,Voice *c,int wave,int e2,int e3)
{
        int changed = 0;
        for (int i = e2; i <= e3; i += 1)
        {
            int value = Byte(c,i);
            int target = s8(WaveByte(p->waves, wave, i));
            if (value == target)
                continue;
            changed = 1;
            SetByte(c,i, value < target ? value + 1 : value - 1);
        }
        if (!changed)
            c->Flags |= 2;
    }
static void LowPass(sc_player *p,Voice *c,int e2,int e3,int limit,int wave,int fromWave)
{
        for (int i = e2; i <= e3; i += 1)
        {
            int value = Byte(c,i);
            int next = i == e3 ? Byte(c,e2) : Byte(c,i + 1);
            int up = value <= next;
            int diff = s8(value - next);
            if (diff < 0)
                diff = (-diff) & 0xff;
            int max = fromWave ? WaveByte(p->waves, wave, e3 + i - e2) & 0x7f : s16(limit);
            if (diff > max)
                SetByte(c,i, up ? value + 2 : value - 2);
        }
    }
/* Independent modulo-256 byte additions. No carries between samples.
 * Only valid, contiguous waveform ranges enter this kernel. */
#if SC_FAST_VERTICAL_ROTATE
static void rotate_vertical_fast(uint8_t *q,unsigned n,uint8_t add){
    unsigned groups=n>>3,tail=n&7u;
#if defined(__m68k__) && defined(__GNUC__)
    uint16_t k;
#define SC_ROT_ADD "add.b %[add],(%[q])+\n\t"
    if(groups){k=(uint16_t)(groups-1u);
        __asm__ volatile("1: " SC_ROT_ADD SC_ROT_ADD SC_ROT_ADD SC_ROT_ADD
            SC_ROT_ADD SC_ROT_ADD SC_ROT_ADD SC_ROT_ADD "dbra %[k],1b"
            :[q] "+&a"(q),[k] "+&d"(k):[add] "d"(add):"cc","memory");
    }
    if(tail){k=(uint16_t)(tail-1u);
        __asm__ volatile("1: " SC_ROT_ADD "dbra %[k],1b"
            :[q] "+&a"(q),[k] "+&d"(k):[add] "d"(add):"cc","memory");
    }
#undef SC_ROT_ADD
#else
    while(groups--){
        q[0]=(uint8_t)(q[0]+add);q[1]=(uint8_t)(q[1]+add);
        q[2]=(uint8_t)(q[2]+add);q[3]=(uint8_t)(q[3]+add);
        q[4]=(uint8_t)(q[4]+add);q[5]=(uint8_t)(q[5]+add);
        q[6]=(uint8_t)(q[6]+add);q[7]=(uint8_t)(q[7]+add);q+=8;
    }
    while(tail--){*q=(uint8_t)(*q+add);++q;}
#endif
}
#endif
static void ApplySynthEffect(sc_player *p,Voice *c,const Instrument *inst
#if SC_STREAM_DIRTY_WAVES
    ,int t
#endif
)
{
        c->SynthDelay = (c->SynthDelay - 1) & 0xffff;
        if (c->SynthDelay != 0)
            return;
        c->SynthDelay = inst->EffectDelay;
        int effect = inst->Effect;
        if (effect <= 0 || effect > 17)
            return;
#if SC_STREAM_DIRTY_WAVES
        /* Only effects 10 and 17 change pitch without writing waveform bytes.
         * Conservative for no-op effects: snapshot still compares touched waves. */
        if(effect!=10&&effect!=17)p->stream_wave_dirty[t]=1;
#endif
        int e1 = inst->Effect1;
        int e2 = inst->Effect2;
        int e3 = inst->Effect3;
        int advance = 1;
        switch (effect)
        {
        case 1: // wave negator
            SetByte(c,c->SynthEffectPos, -Byte(c,c->SynthEffectPos));
            break;
        case 2: // free negator
        {
            advance = 0;
            if ((c->Flags & 4) != 0)
                break;
            int offset = WaveByte(p->waves, e1, c->SynthPos) & 0x7f;
            int length = (inst->Length * 2) & 0xffff;
            for (int i = offset; i < length; i += 1)
                SetByte(c,i, WaveByte(p->waves, inst->SampleWaveNo, i));
            for (int i = 0; i < offset; i += 1)
                SetByte(c,i, -s8(WaveByte(p->waves, inst->SampleWaveNo, i)));
            c->SynthPos += 1;
            if ((c->SynthPos & 0xffff) > ((e2 + e3) & 0xffff))
            {
                c->SynthPos = e2;
                if (e3 == 0 && offset == 0)
                    c->Flags |= 4;
            }
            break;
        }
        case 3: // rotate vertical
            if(e2>=0&&e3<128&&e2<=e3){uint8_t *q=c->SynthWave+e2;unsigned n=(unsigned)(e3-e2+1);uint8_t add=(uint8_t)e1;
#if SC_FAST_VERTICAL_ROTATE
                rotate_vertical_fast(q,n,add);
#elif defined(__m68k__) && defined(__GNUC__)
                uint16_t k=(uint16_t)(n-1u);
                __asm__ volatile("1: add.b %[add],(%[q])+\n\tdbra %[k],1b" :[q] "+&a"(q),[k] "+&d"(k):[add] "d"(add):"cc","memory");
#else
                while(n--){*q=(uint8_t)(*q+add);++q;}
#endif
            }
            else for (int i = e2; i <= e3; i += 1) SetByte(c,i, Byte(c,i) + e1);
            break;
        case 4: // rotate horizontal: the bytes from Effect2 to Effect3 + 1 rotate by one
        {
            int first = Byte(c,e2);
            int i = e2;
            int count = e3 - e2;
            SetByte(c,i, Byte(c,i + 1));
            i += 1;
            count -= 1;
            while (count >= 0)
            {
                SetByte(c,i, Byte(c,i + 1));
                i += 1;
                count -= 1;
            }
            SetByte(c,i, first);
            break;
        }
        case 5: // alien voice
            advance = 0;
            for (int i = e2; i <= e3; i += 1)
                SetByte(c,i, Byte(c,i) + WaveByte(p->waves, e1, i));
            break;
        case 6: // poly negator
        {
            int pos = c->SynthEffectPos;
            SetByte(c,pos, WaveByte(p->waves, inst->SampleWaveNo, pos));
            if (pos >= e3)
                pos = e2 - 1;
            SetByte(c,pos + 1, -Byte(c,pos + 1));
            break;
        }
        case 7: // shack wave 1
            ShackWave(p,c, e1, e2, e3);
            break;
        case 8: // shack wave 2
            ShackWave(p,c, e1, e2, e3);
            SetByte(c,e2 + c->SynthPos, -Byte(c,e2 + c->SynthPos));
            c->SynthPos += 1;
            if (e3 - e2 < c->SynthPos)
                c->SynthPos = 0;
            break;
        case 9: // metamorph: the wave changes step by step into the effect wave
            advance = 0;
            if ((c->Flags & 2) == 0)
                Morph(p,c, e1, e2, e3);
            break;
        case 15: // oscillator 1: the wave changes into the effect wave and back, again and again
            advance = 0;
            if ((c->Flags & 2) != 0)
            {
                c->Flags ^= 8;
                c->Flags &= ~2;
            }
            Morph(p,c, (c->Flags & 8) != 0 ? inst->SampleWaveNo : e1, e2, e3);
            break;
        case 10: // laser AMF
            if ((e3 & 0xffff) > (c->SynthPos & 0xffff))
            {
                c->FineTuning = s16(c->FineTuning + s8(e2));
                c->SynthPos += 1;
            }
            break;
        case 11: // wave alias
            for (int i = e2; i <= e3; i += 1)
                SetByte(c,i, Byte(c,i) > Byte(c,i + 1) ? Byte(c,i) - e1 : Byte(c,i) + e1);
            break;
        case 12: // noise generator (the original uses the horizontal position of the beam)
            SetByte(c,c->SynthEffectPos, Byte(c,c->SynthEffectPos) ^ noise_next(p));
            break;
        case 16: // noise generator 2
            advance = 0;
            if(p->noise_cache&&e2>=0&&e3<128&&e2<=e3){noise_cached_wave(p,c->SynthWave+e3+1,(unsigned)(e3-e2+1));}
            else if(e2>=0&&e3<128&&e2<=e3){
                noise_native_wave(p,c->SynthWave+e3+1,(unsigned)(e3-e2+1));
            }else for (int i = e3; i >= e2; i -= 1){
                int value = (Byte(c,i) ^ 5) & 0xff;
                value = ((value << 2) | (value >> 6)) & 0xff;
                SetByte(c,i, value + noise_next(p));
            }
            break;
        case 13: // low pass filter 1
            LowPass(p,c, e2, e3, e1, -1, 0);
            break;
        case 14: // low pass filter 2: the limits come from the effect wave, read from Effect3 on
            LowPass(p,c, e2, e3, 0, e1, 1);
            break;
        case 17: // FM drum
            if ((e3 & 0xffff) <= (c->SynthPos & 0xffff))
            {
                c->FineTuning = inst->FineTuning;
                c->SynthPos = 0;
            }
            c->FineTuning = s16(c->FineTuning - (((unsigned)(e2 & 0xffff) * (unsigned)(e1 & 0xffff)) & 0xffff));
            c->SynthPos += 1;
            break;
        default:
            break;
        }
        if (advance)
        {
            c->SynthEffectPos = (c->SynthEffectPos + 1)&65535;
            if ((c->SynthEffectPos & 0xffff) > (e3 & 0xffff))
                c->SynthEffectPos = e2;
        }
    }
static void ProcessVoice(sc_player *p,int t,Voice *c)
{
        if ((c->Flags & 1) != 0 || !c->HasInstrument)
        {
            p->channels[t].volume = 0;
            location(p,t,0,2);
            if (c->VolumeLevel != 0)
                c->VolumeLevel -= 4;
            return;
        }
        const Instrument *inst=voice_instrument(p,c);
        int note = c->CurrNote;
#if SC_LAZY_PORTAMENTO
        /* Offset for the previous note is only consumed when a glide starts. */
        int previous_add = 0;
#else
        int lastNote = c->PrevNote;
#endif
        int arpeggio = ARP(c->RowNote);
        if (arpeggio != 0)
        {
            // the arpeggio table of the instrument: the notes are bytes
            int offset;
#if SC_EXPERIMENTAL_TABLES
            if(p->arp_map){
                const ArpStep *step=&p->arp_map[c->Instrument].table[arpeggio][c->ArpeggioPos];
                offset=step->offset;c->ArpeggioPos=step->next;
            }else
#endif
            {
                int table=(arpeggio-1)*16;
                int length=ArpeggioByte(inst,table);
                offset=ArpeggioByte(inst,table+2+c->ArpeggioPos);
                c->ArpeggioPos+=1;
                if(((length+ArpeggioByte(inst,table+1))&0xff)<=c->ArpeggioPos)c->ArpeggioPos=length;
            }
            note = (note & ~0xff) | ((note + offset) & 0xff);
#if SC_LAZY_PORTAMENTO
            previous_add = offset;
#else
            lastNote = (lastNote & ~0xff) | ((lastNote + offset) & 0xff);
#endif
        }
        else if (CMD(c->RowNote) == 0 && c->RowNote.Param != 0)
        {
            // command 0: the note, the note + x semitones, the note + y semitones
            int add = 0;
            if (c->SimpleArpeggioPos == 0)
                c->SimpleArpeggioPos += 1;
            else if (c->SimpleArpeggioPos == 1)
            {
                c->SimpleArpeggioPos += 1;
                add = (c->RowNote.Param >> 4) & 0xf;
            }
            else
            {
                c->SimpleArpeggioPos = 0;
                add = c->RowNote.Param & 0xf;
            }
            note += add;
#if SC_LAZY_PORTAMENTO
            previous_add = add;
#else
            lastNote += add;
#endif
        }

        int period = PeriodOf(note);
#if !SC_LAZY_PORTAMENTO
        int lastPeriod = PeriodOf(lastNote);
#endif

        // portamento: from the last note to this one
        if (c->PortamentoValue != 0)
        {
#if SC_LAZY_PORTAMENTO
            int lastPeriod;
            if (c->Portamento == 0) {
                int previous = c->PrevNote;
                if (arpeggio)
                    previous = (previous & ~0xff) | ((previous + previous_add) & 0xff);
                else
                    previous += previous_add;
                c->Portamento = PeriodOf(previous);
            }
#else
            if (c->Portamento == 0)
                c->Portamento = lastPeriod;
#endif
            lastPeriod = c->Portamento;
            if (abs(period - lastPeriod) - c->PortamentoValue < 0)
                c->PortamentoValue = 0;
            else
            {
                lastPeriod += lastPeriod < period ? c->PortamentoValue : -c->PortamentoValue;
                c->Portamento = lastPeriod;
                period = lastPeriod;
            }
        }

        // vibrato: after its delay in every tick; a delay with a low byte of 255 means no vibrato
        if ((c->VibratoDelay & 0xff) != 0xff)
        {
            if (c->VibratoDelay != 0)
                c->VibratoDelay = (c->VibratoDelay - 1)&65535;
            else
            {
                int level = inst->VibLevel;
                if (level != 0){
                    unsigned phase=(unsigned)c->VibratoPos&255u;
                    if(p->vibrato_map)period+=p->vibrato_map[c->Instrument][phase];
                    else period+=vib_div(s8(VibratoTable[phase])*4,level);
                }
                c->VibratoPos = (c->VibratoPos + inst->VibSpeed) & 0xff;
            }
        }

        // AMF: the period changes along a wave
#if SC_EXPERIMENTAL_TABLES
        const AmfStep *program=p->amf_map?p->amf_map[c->Instrument]:NULL;
        if(program){
            if(program!=&amf_disabled){
                const AmfStep *step=program+c->AmfPos;
                period-=step->delta;
                c->AmfDelay=(c->AmfDelay-1)&65535;
                if(!c->AmfDelay){c->AmfDelay=inst->AmfDelay;c->AmfPos=step->next;}
            }
        }else
#endif
        {
        int amfTotal = (inst->AmfLength & 0xffff) + (inst->AmfRepeat & 0xffff);
        if ((amfTotal & 0xffff) != 0)
        {
            period -= s8(WaveByte(p->amf, inst->AmfWave, c->AmfPos));
            c->AmfDelay = (c->AmfDelay - 1) & 0xffff;
            if (c->AmfDelay == 0)
            {
                c->AmfDelay = inst->AmfDelay;
                c->AmfPos += 1;
                if (amfTotal <= c->AmfPos)
                    c->AmfPos = inst->AmfLength - (inst->AmfRepeat == 0 ? 1 : 0);
            }
        }
        }

        period -= c->FineTuning;
        if (period < 113)
            period = 113;
        if (p->SongSpeedPos != 0)
            c->FineTuning = s16(c->FineTuning + c->PitchBend);
        p->channels[t].period = (unsigned)SC_MIN(65535,period);

        if (inst->SynthMode)
            ApplySynthEffect(p,c, inst
#if SC_STREAM_DIRTY_WAVES
                ,t
#endif
            );

        // the volume, with the ADSR envelope
        int adsrTotal = (inst->AdsrLength & 0xffff) + (inst->AdsrRepeat & 0xffff);
        if ((adsrTotal & 0xffff) == 0)
        {
            int vol=volume_mul(c->Volume,p->MasterVolume)>>6;
            p->channels[t].volume = (unsigned)SC_MAX(0,SC_MIN(64,vol));
            if (c->VolumeLevel != 0)
                c->VolumeLevel -= 4;
        }
        else
        {
            int raw = WaveByte(p->adsr, inst->AdsrWave, c->AdsrPos);
            int adsr,vol;
#if SC_EXPERIMENTAL_TABLES
            if(p->adsr_product){
                adsr=p->adsr_product[((unsigned)p->MasterVolume<<8)|(unsigned)raw];
                if((unsigned)c->Volume<=64u)
                    vol=p->adsr_product[((unsigned)c->Volume<<8)|(unsigned)adsr];
                else
                    vol=volume_mul(c->Volume,adsr)>>6;
            }else
#endif
            {
                adsr=volume_mul(raw,p->MasterVolume)>>6;
                vol=volume_mul(c->Volume,adsr)>>6;
            }
            p->channels[t].volume = (unsigned)SC_MAX(0,SC_MIN(64,vol));
            c->VolumeLevel = vol * 4;
            int step = 1;
            // a held note (0x80) stays at the sustain point, or moves on every SustainVal ticks
            if (c->RowNote.Value == 0x80 && c->AdsrPos >= inst->SustainPt)
            {
                if (inst->SustainVal == 0)
                    step = 0;
                else if (c->SustainPos != 0)
                {
                    c->SustainPos -= 1;
                    step = 0;
                }
                else
                    c->SustainPos = inst->SustainVal;
            }
            if (step)
            {
                c->AdsrDelay = (c->AdsrDelay - 1) & 0xffff;
                if (c->AdsrDelay == 0)
                {
                    c->AdsrDelay = inst->AdsrDelay;
                    c->AdsrPos += 1;
                    if (adsrTotal <= c->AdsrPos)
                    {
                        c->AdsrPos = inst->AdsrLength - (inst->AdsrRepeat == 0 ? 1 : 0);
                        if (inst->AdsrRepeat == 0 && (adsr & 0xff) == 0)
                            c->Flags |= 1;
                    }
                }
            }
        }

        c->Volume = SC_MAX(0, SC_MIN(64, c->Volume + c->VolumeSlide));
    }

/* Return 1 when a note needs initial or renewed DMA. Existing synth notes
   retain phase when the source stays synth, matching the desktop replay. */
#if SC_ROW_INSTRUMENT
static int AdvanceVoice(sc_player *p,int t,Voice *c,Note note,int nt,int st){int value=note.Value,number=note.Instrument,start=0;c->RowNote=note;if(value==0){if(number)LoadTrackInst(p,t,c,number);}else if(value==0x80){}else if(value==0x7f)ClrTrackInst(p,t,c);else{const Instrument *inst;if(!(note.Flags&0x40))value+=nt;if(number&&!(note.Flags&0x80))number+=st;number&=255;c->PrevNote=c->CurrNote;c->CurrNote=value;if(!c->PrevNote)c->PrevNote=value;if(!number){if(!c->HasInstrument){ClrTrackInst(p,t,c);return 0;}inst=voice_instrument(p,c);SetTrackInst(p,c,inst);}else {inst=LoadTrackInst(p,t,c,number);if(!inst)return 0;}c->SyntheticMode=inst->SynthMode!=0;start=c->SyntheticMode?LoadTrackSynth(p,t,c,inst):LoadTrackSample(p,t,c,inst);}ApplyNoteEffect(p,c,note);return start;}
#else
static int AdvanceVoice(sc_player *p,int t,Voice *c,Note note,int nt,int st){int value=note.Value,number=note.Instrument,start=0;c->RowNote=note;if(value==0){if(number)LoadTrackInst(p,t,c,number);}else if(value==0x80){}else if(value==0x7f)ClrTrackInst(p,t,c);else{if(!(note.Flags&0x40))value+=nt;if(number&&!(note.Flags&0x80))number+=st;number&=255;c->PrevNote=c->CurrNote;c->CurrNote=value;if(!c->PrevNote)c->PrevNote=value;if(!number){if(!c->HasInstrument){ClrTrackInst(p,t,c);return 0;}SetTrackInst(p,c);}else if(!LoadTrackInst(p,t,c,number))return 0;c->SyntheticMode=voice_instrument(p,c)->SynthMode!=0;start=c->SyntheticMode?LoadTrackSynth(p,t,c):LoadTrackSample(p,t,c);}ApplyNoteEffect(p,c,note);return start;}
#endif
#undef RI_PARAM
#undef RI_LOCAL
#undef RI_ARG
#undef RI_RESULT
#undef RI_SUCCESS
static int advance_song(sc_player *p){int pos;if(++p->OverPatternPos<p->PatternLength&&p->CurrentPosition>=0)return 1;p->OverPatternPos=0;++p->OverLinePos;if(p->song.StopPos<p->OverLinePos)p->OverLinePos=p->song.RepeatPos;pos=SC_MAX(0,SC_MIN(p->OverLinePos,(int)p->positions.count-1));if(!p->repeat&&p->CurrentPosition>=0&&pos<=p->CurrentPosition)return 0;p->CurrentPosition=pos;return 1;}
static Note get_note(sc_player *p,int addr){const uint8_t *d;if(addr<0||(size_t)addr>=p->notes.count)return (Note){0};d=p->notes.data+4*addr;return (Note){d[0],d[1],d[2],d[3]};}
static inline void write16(sc_player *p,unsigned r,unsigned v){
#if defined(__m68k__)
    if(p->direct_paula){*(volatile uint16_t *)(uintptr_t)(0xdff000UL+r)=(uint16_t)v;return;}
#endif
    p->bus.write16(p->bus.user,(uint16_t)r,(uint16_t)v);
}
sc_result sc_set_register_cache(sc_player *p,int enabled){if(!p||p->active)return SC_STATE;p->register_cache=!!enabled;return SC_OK;}
#if defined(__m68k__) && SC_DIRECT_FLUSH
#include "paula_flush.h"
#endif
static void flush_channel(sc_player *p,int t){
    Channel *h=&p->channels[t];unsigned reg=0xa0+16*t;
    unsigned period=SC_MAX(113,SC_MIN(65535,h->period)),volume=SC_MIN(64,h->volume);int force=h->dirty||!p->register_cache;
#if defined(__m68k__) && SC_DIRECT_FLUSH
    if(p->direct_paula){
        volatile uint16_t *aud=(volatile uint16_t *)(uintptr_t)(0xdff000UL+reg);
        sc_flush_direct(h,aud,&p->last_period[t],&p->last_volume[t],period,volume,force);
        return;
    }
    /* The alternate bus is chosen once per flush; preserve callbacks. */
#define FLUSH_WRITE(r,v) p->bus.write16(p->bus.user,(uint16_t)(r),(uint16_t)(v))
#else
#define FLUSH_WRITE(r,v) write16(p,(r),(v))
#endif
    if(h->dirty){FLUSH_WRITE(reg,h->addr>>16);FLUSH_WRITE(reg+2,h->addr&65535);FLUSH_WRITE(reg+4,h->len);h->dirty=0;}
    if(force||p->last_period[t]!=period){FLUSH_WRITE(reg+6,period);p->last_period[t]=(uint16_t)period;}
    if(force||p->last_volume[t]!=volume){FLUSH_WRITE(reg+8,volume);p->last_volume[t]=(uint16_t)volume;}
#undef FLUSH_WRITE
}
#include "dma_wait.h"
sc_result sc_start(sc_player *p,unsigned song,void *chip,size_t size,uint32_t addr,sc_bus bus,int repeat){unsigned i;if(!p||p->active||song>=p->songs.count||!chip||((uintptr_t)chip&1)||(addr&1)||size<p->chip_need||p->chip_need>UINT32_MAX-addr||!bus.write16||!bus.wait_lines)return SC_INVALID;p->bus=bus;
#if defined(__m68k__)
 p->direct_paula=sc_is_direct_bus(bus);
#endif
 p->chip=chip;p->chipaddr=addr;p->song=sc_song_at(p,song);p->repeat=!!repeat;p->Speed=p->song.Speed;p->PatternLength=p->song.PatternLength;p->OverLinePos=p->song.StartPos-1;p->SongSpeedPos=p->Speed;p->OverPatternPos=p->PatternLength;p->CurrentPosition=-1;p->MasterVolume=63;p->SyncValue=0;p->UseLowPassFilter=0;memset(p->voices,0,sizeof p->voices);memset(p->channels,0,sizeof p->channels);memset(chip,0,p->chip_need);for(i=0;i<p->sample_count;i++)memcpy(p->chip+p->samples[i].chipoff,p->samples[i].data,p->samples[i].len);noise_init(p);for(i=0;i<4;i++){p->last_period[i]=p->last_volume[i]=0xffffu;p->voices[i].SynthWave=p->chip+2+128*i;p->voices[i].Flags=1;p->channels[i].period=114;location(p,i,0,2);}p->active=1;noise_cache_reset(p);write16(p,0x096,0x000f);write16(p,0x09e,0x00ff);/* audio modulation off */write16(p,0x09a,0x0780);/* audio IRQ enables off */write16(p,0x09c,0x0780);for(i=0;i<4;i++)flush_channel(p,i);if(p->bus.filter)p->bus.filter(p->bus.user,0);return SC_OK;}
/* Only the dedicated first-tick diagnostic links this hook. No markers
 * or extra branches in normal builds. A first tick always enters row advance. */
#if defined(SC_FIRST_TICK_TRACE)
extern void sc_first_tick_mark(unsigned stage);
#define FIRST_MARK(stage) do{if(trace)sc_first_tick_mark(stage);}while(0)
#else
#define FIRST_MARK(stage) ((void)0)
#endif
sc_result sc_tick(sc_player *p){
    unsigned i,stopmask=0,startmask=0,wait=0;int oldfilter;
#if SC_BATCH_DMA_WAIT
    unsigned max_oldperiod=0;
#endif
#if defined(SC_FIRST_TICK_TRACE)
    int trace=p&&p->CurrentPosition<0;
#endif
    if(!p||!p->active)return SC_STATE;
    oldfilter=p->UseLowPassFilter;FIRST_MARK(0);
    for(i=0;i<4;i++)RepeatSample(p,i,&p->voices[i]);
    FIRST_MARK(1);
    if(++p->SongSpeedPos>=p->Speed){
        p->SongSpeedPos=0;
        if(!advance_song(p)){sc_stop(p);return SC_ENDED;}
        FIRST_MARK(2);
        for(i=0;i<4;i++){
            Voice *c=&p->voices[i];Channel *h=&p->channels[i];
            const uint8_t *v=p->positions.data+p->CurrentPosition*16+i*4;
            Note n=get_note(p,s16(be16(v))+p->OverPatternPos);
            int old_synth=c->SyntheticMode,was_dma=h->dma;unsigned oldperiod=h->period;
            int start=AdvanceVoice(p,i,c,n,s8(v[3]),s8(v[2]));
            if(start&&(!was_dma||!old_synth||!c->SyntheticMode)){
                if(was_dma){
                    stopmask|=1u<<i;
#if SC_BATCH_DMA_WAIT
                    if(oldperiod>max_oldperiod)max_oldperiod=oldperiod;
#else
                    wait=SC_MAX(wait,wait_for_period(SC_MIN(oldperiod,65535)));
#endif
                }
                startmask|=1u<<i;h->dirty=1;
            }
            FIRST_MARK(3+i);
        }
    }
#if SC_BATCH_DMA_WAIT
    /* Monotone clamped wait: one division for the whole stop mask. */
    if(stopmask)wait=wait_for_period(SC_MIN(max_oldperiod,65535u));
#endif
    for(i=0;i<4;i++){ProcessVoice(p,i,&p->voices[i]);FIRST_MARK(7+i);}
    if(stopmask){
        write16(p,0x096,stopmask);
        for(i=0;i<4;i++)if(stopmask&(1u<<i)){write16(p,0xa8+i*16,0);p->last_volume[i]=0;p->channels[i].dma=0;}
        p->bus.wait_lines(p->bus.user,wait);
    }
    FIRST_MARK(11);
    for(i=0;i<4;i++)flush_channel(p,i);
    FIRST_MARK(12);
    if(startmask){write16(p,0x096,0x8200|startmask);for(i=0;i<4;i++)if(startmask&(1u<<i))p->channels[i].dma=1;}
    FIRST_MARK(13);
    if(oldfilter!=p->UseLowPassFilter&&p->bus.filter)p->bus.filter(p->bus.user,p->UseLowPassFilter);
    FIRST_MARK(14);return SC_OK;
}
#undef FIRST_MARK
void sc_stop(sc_player *p){unsigned i,wait=2;if(!p||!p->active)return;for(i=0;i<4;i++){write16(p,0xa8+i*16,0);if(p->channels[i].dma)wait=SC_MAX(wait,wait_for_period(SC_MIN(p->channels[i].period,65535)));}write16(p,0x096,0x000f);p->bus.wait_lines(p->bus.user,wait);write16(p,0x09c,0x0780);p->active=0;p->chip=NULL;}
