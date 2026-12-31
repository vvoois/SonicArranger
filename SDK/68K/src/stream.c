/* Independent replay producer / Paula command FIFO, inspired by the general
 * render/playback separation principle. No third-party code incorporated. */
#include "internal.h"
#include "SonicPlaybackStream68k.h"
#include "dma_wait.h"
#include "stream_compare.h"
#define STREAM_SLOTS 8u
#define STREAM_MASK (STREAM_SLOTS-1u)
#define STREAM_EVENTS 48u
#define STREAM_WAIT 0xfffeu
#define STREAM_FILTER 0xffffu
#define STREAM_CHIP 514u
#if defined(__GNUC__)
#define STREAM_BARRIER() __asm__ volatile("" ::: "memory")
#else
#error "Experimental stream requires a compiler memory barrier"
#endif
typedef struct {uint16_t reg,value;} Event;
typedef struct {
    uint16_t wave[4][64]; /* even alignment, native byte layout */
    Event events[STREAM_EVENTS];
    uint16_t count,changed,arp,dma,period[4],volume[4];
    uint32_t sync,misses;
} Packet;
struct sc_stream {
    sc_player *player;
    sc_bus bus;
    uint8_t *chip;
    uint16_t shadow[STREAM_CHIP/2];
    uint16_t previous[4][64];
    Packet packets[STREAM_SLOTS],initial;
    Packet *capture;
    volatile uint16_t head,tail; /* aligned single-word publication */
    volatile uint16_t live,fault;
    unsigned overflow;
#if defined(__m68k__)
    int direct;
#endif
    uint16_t arp,dma,period[4],volume[4],min_queued;
    uint32_t sync,played,underruns,misses;
};
static void record(sc_stream *s,uint16_t reg,uint16_t value){
    Packet *q=s->capture;
    if(!q||q->count>=STREAM_EVENTS){s->overflow=1;return;}
    q->events[q->count++]=(Event){reg,value};
}
static void capture_write(void *u,uint16_t r,uint16_t v){record(u,r,v);}
static void capture_wait(void *u,unsigned n){sc_stream *s=u;if(n>65535u){s->overflow=1;return;}record(s,STREAM_WAIT,(uint16_t)n);}
static void capture_filter(void *u,int x){record(u,STREAM_FILTER,(uint16_t)!!x);}
static inline void output(sc_stream *s,uint16_t r,uint16_t v){
#if defined(__m68k__)
    if(s->direct){*(volatile uint16_t *)(uintptr_t)(0xdff000UL+r)=v;return;}
#endif
    s->bus.write16(s->bus.user,r,v);
}
static void apply_events(sc_stream *s,const Packet *q){
    const Event *e=q->events;unsigned n=q->count;
    while(n--){uint16_t r=e->reg,v=e->value;++e;
        if(r==STREAM_WAIT)s->bus.wait_lines(s->bus.user,v);
        else if(r==STREAM_FILTER){if(s->bus.filter)s->bus.filter(s->bus.user,v);}
        else output(s,r,v);
    }
}
/* Both buffers are even-aligned. Eight 16-byte chunks, no C aliasing. */
static inline void copy_wave(void *dst,const void *src){
#if defined(__m68k__) && defined(__GNUC__)
    uint16_t k=7;
    __asm__ volatile("1: move.l (%[s])+,(%[d])+\n\t"
        "move.l (%[s])+,(%[d])+\n\tmove.l (%[s])+,(%[d])+\n\tmove.l (%[s])+,(%[d])+\n\tdbra %[k],1b"
        :[s] "+&a"(src),[d] "+&a"(dst),[k] "+&d"(k)::"cc","memory");
#else
    memcpy(dst,src,128);
#endif
}
static void snapshot(sc_stream *s,Packet *q){
    unsigned i;sc_player *p=s->player;
    q->changed=q->dma=0;
    for(i=0;i<4;i++){
        const uint8_t *wave=(const uint8_t *)s->shadow+2+128*i;
        if(
#if SC_STREAM_DIRTY_WAVES
           p->stream_wave_dirty[i]&&
#endif
           !sc_stream_wave_equal(s->previous[i],wave)){
            copy_wave(q->wave[i],wave);copy_wave(s->previous[i],wave);q->changed|=(uint16_t)(1u<<i);
        }
        q->period[i]=(uint16_t)SC_MIN(p->channels[i].period,65535u);
        q->volume[i]=(uint16_t)SC_MIN(p->channels[i].volume,64u);
        if(p->channels[i].dma)q->dma|=(uint16_t)(1u<<i);
    }
    q->sync=sc_sync(p);q->arp=(uint16_t)sc_active_table_arpeggios(p);
    q->misses=sc_noise_cache_misses(p);
}
size_t sc_stream_memory(void){return sizeof(sc_stream);}
sc_stream *sc_stream_open(sc_player *p){sc_stream *s;if(!p||p->active||sc_chip_bytes(p)!=STREAM_CHIP)return NULL;s=calloc(1,sizeof *s);if(s)s->player=p;return s;}
sc_result sc_stream_start(sc_stream *s,unsigned song,void *chip,size_t bytes,uint32_t addr,sc_bus bus){
    sc_result rc;sc_player *p;
    if(!s||s->live||!chip||((uintptr_t)chip&1u)||(addr&1u)||bytes<STREAM_CHIP||!bus.write16||!bus.wait_lines)return SC_INVALID;
    p=s->player;if(p->active)return SC_STATE;
    s->head=s->tail=s->fault=0;s->played=s->underruns=s->misses=0;s->min_queued=STREAM_MASK;
    s->sync=s->arp=s->dma=0;memset(s->volume,0,sizeof s->volume);
    s->bus=bus;s->chip=chip;s->overflow=0;s->initial.count=0;s->capture=&s->initial;
#if defined(__m68k__)
    s->direct=sc_is_direct_bus(bus);
#endif
    rc=sc_start(p,song,s->shadow,sizeof s->shadow,addr,(sc_bus){s,capture_write,capture_wait,capture_filter},1);
    if(rc!=SC_OK)return rc;
    if(s->overflow){sc_stop(p);return SC_STATE;}
    memcpy(chip,s->shadow,STREAM_CHIP);memcpy(s->previous,(uint8_t *)s->shadow+2,512);
    memcpy(s->period,(uint16_t[4]){114,114,114,114},sizeof s->period);
    apply_events(s,&s->initial);s->capture=NULL;s->live=1;return SC_OK;
}
unsigned sc_stream_queued(const sc_stream *s){if(!s)return 0;return (s->head-s->tail)&STREAM_MASK;}
int sc_stream_produce(sc_stream *s){
    unsigned head,next,k;Packet *q;sc_result rc;
    if(!s||!s->live||s->fault)return SC_STATE;
    head=s->head;next=(head+1u)&STREAM_MASK;if(next==s->tail)return 0;
    STREAM_BARRIER(); /* consumer released the slot before we overwrite it */
    /* Only foreground touches the replay state, including PRNG production. */
    for(k=0;k<2;k++)if(!sc_prepare_noise(s->player))break;
    q=&s->packets[head];q->count=0;s->capture=q;s->overflow=0;
#if SC_STREAM_DIRTY_WAVES
    memset(s->player->stream_wave_dirty,0,sizeof s->player->stream_wave_dirty);
#endif
    rc=sc_tick(s->player);s->capture=NULL;
    if(rc!=SC_OK||s->overflow){s->fault=1;return SC_STATE;}
    snapshot(s,q);STREAM_BARRIER();s->head=(uint16_t)next;return 1;
}
sc_result sc_stream_consume(sc_stream *s){
    unsigned tail,i,depth;const Packet *q;
    if(!s||!s->live||s->fault)return SC_STATE;
    tail=s->tail;if(tail==s->head){++s->underruns;s->fault=1;return SC_STATE;}
    STREAM_BARRIER();q=&s->packets[tail];
    for(i=0;i<4;i++)if(q->changed&(1u<<i))copy_wave(s->chip+2+128*i,q->wave[i]);
    apply_events(s,q);
    s->sync=q->sync;s->arp=q->arp;s->dma=q->dma;s->misses=q->misses;
    for(i=0;i<4;i++){s->period[i]=q->period[i];s->volume[i]=q->volume[i];}
    ++s->played;tail=(tail+1u)&STREAM_MASK;
    depth=(s->head-tail)&STREAM_MASK;if(depth<s->min_queued)s->min_queued=(uint16_t)depth;
    STREAM_BARRIER();s->tail=(uint16_t)tail;return SC_OK;
}
unsigned sc_stream_min_queued(const sc_stream *s){return s?s->min_queued:0;}
uint32_t sc_stream_played(const sc_stream *s){return s?s->played:0;}
uint32_t sc_stream_underruns(const sc_stream *s){return s?s->underruns:0;}
uint32_t sc_stream_noise_misses(const sc_stream *s){return s?s->misses:0;}
unsigned sc_stream_sync(const sc_stream *s){return s?s->sync:0;}
unsigned sc_stream_arpeggios(const sc_stream *s){return s?s->arp:0;}
void sc_stream_volumes(const sc_stream *s,unsigned out[4]){unsigned i;for(i=0;i<4;i++)out[i]=s&&s->live?s->volume[i]:0;}
void sc_stream_stop(sc_stream *s){
    unsigned i,wait=2;
    if(!s||!s->live)return;
    /* Stop using *consumed* periods, never the producer's future state. */
    for(i=0;i<4;i++){output(s,(uint16_t)(0xa8+16*i),0);if(s->dma&(1u<<i)){unsigned n=wait_for_period(s->period[i]);if(n>wait)wait=n;}}
    output(s,0x096,0x000f);s->bus.wait_lines(s->bus.user,wait);output(s,0x09c,0x0780);
    s->initial.count=0;s->capture=&s->initial;sc_stop(s->player);s->capture=NULL;s->live=0;
}
void sc_stream_close(sc_stream *s){if(s){sc_stream_stop(s);free(s);}}
