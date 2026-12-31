/* Sonic Arranger format parsing, derived from Pyrdacor (MIT). */
#include "internal.h"
typedef struct {const uint8_t *p;size_t n,pos;} Reader;
static const uint8_t *take(Reader *r,size_t n){const uint8_t *p;if(n>r->n-r->pos)return NULL;p=r->p+r->pos;r->pos+=n;return p;}
static int count(Reader *r,uint32_t *n){const uint8_t *p=take(r,4);if(!p)return 0;*n=be32(p);return 1;}
static int table(Reader *r,Table *t,size_t n,size_t width){if(t->data||n>(r->n-r->pos)/width)return 0;t->data=take(r,n*width);t->count=n;return t->data!=NULL;}
static int samples(sc_player *p,Reader *r,int packed){uint32_t n;unsigned i;const uint8_t *sizes;if(p->samples||!count(r,&n)||n>255)return 0;if(!packed&&!take(r,(size_t)n*38))return 0;sizes=take(r,(size_t)n*4);if(!sizes)return 0;p->samples=calloc(n?n:1,sizeof *p->samples);if(!p->samples)return 0;p->sample_count=n;
#if !SC_ENABLE_PCM
 if(n)return 0;
#endif
 for(i=0;i<n;i++){size_t len=be32(sizes+i*4);const uint8_t *data=take(r,len);if(!data)return 0;p->samples[i]=(Sample){data,len,0};}return 1;}
static int soar(sc_player *p,const uint8_t *data,size_t n){Reader r={data,n,8};if(n<8||memcmp(data,"SOARV1.0",8))return 0;while(r.pos<n){uint32_t k;const uint8_t *tag=take(&r,4);Table *t=NULL;unsigned width=0,max=0;if(!tag)return 0;if(!memcmp(tag,"EDAT",4)){if(!take(&r,20))return 0;continue;}if(!memcmp(tag,"SD8B",4)){if(!samples(p,&r,0))return 0;continue;}if(!memcmp(tag,"STBL",4)){t=&p->songs;width=12;max=64;}else if(!memcmp(tag,"OVTB",4)){t=&p->positions;width=16;max=1000;}else if(!memcmp(tag,"NTBL",4)){t=&p->notes;width=4;max=65535;}else if(!memcmp(tag,"INST",4)){t=&p->instruments;width=152;max=255;}else if(!memcmp(tag,"SYWT",4)){t=&p->waves;width=128;max=4096;}else if(!memcmp(tag,"SYAR",4)){t=&p->adsr;width=128;max=4096;}else if(!memcmp(tag,"SYAF",4)){t=&p->amf;width=128;max=4096;}else return 0;if(!count(&r,&k)||k>max||!table(&r,t,k,width))return 0;}return 1;}
#if SC_ENABLE_PACKED
static int packed(sc_player *p,const uint8_t *d,size_t n){uint32_t o[8];unsigned i;static const unsigned width[]={12,16,4,152,128,128,128},max[]={64,1000,65535,255,4096,4096,4096};Table *t[]={&p->songs,&p->positions,&p->notes,&p->instruments,&p->waves,&p->adsr,&p->amf};Reader r;if(n<40||be32(d)!=40||be16(d+34)!=65535)return 0;for(i=0;i<8;i++){o[i]=be32(d+i*4);if(o[i]<40||o[i]>n||(i&&o[i]<o[i-1]))return 0;if(i&&((o[i]-o[i-1])%width[i-1]||(o[i]-o[i-1])/width[i-1]>max[i-1]))return 0;}for(i=0;i<7;i++)*t[i]=(Table){d+o[i],(o[i+1]-o[i])/width[i]};r=(Reader){d,n,o[7]};return samples(p,&r,1);}
#endif
static Song song_at(const sc_player *p,unsigned i){const uint8_t *d=p->songs.data+12*i;return (Song){s16(be16(d)),s16(be16(d+2)),s16(be16(d+4)),s16(be16(d+6)),s16(be16(d+8)),s16(be16(d+10))};}
static int validate(sc_player *p){unsigned i;size_t need=514;if(!p->songs.count||!p->positions.count||!p->notes.count)return 0;for(i=0;i<p->songs.count;i++){Song s=song_at(p,i);if(s.Speed<1||s.Speed>16||s.PatternLength<1||s.PatternLength>64||s.StartPos<0||s.StopPos<s.StartPos||(size_t)s.StopPos>=p->positions.count||s.RepeatPos<0||(size_t)s.RepeatPos>=p->positions.count||s.TicksPerSecond<1||s.TicksPerSecond>200)return 0;}
 p->inst=calloc(p->instruments.count?p->instruments.count:1,sizeof *p->inst);if(!p->inst)return 0;
 for(i=0;i<p->instruments.count;i++){const uint8_t *d=p->instruments.data+152*i;Instrument *a=&p->inst[i];
#define FIELD(f,o) a->f=s16(be16(d+o))
 FIELD(SynthMode,0);FIELD(SampleWaveNo,2);FIELD(Length,4);FIELD(Repeat,6);FIELD(Volume,16);FIELD(FineTuning,18);FIELD(Portamento,20);FIELD(VibDelay,22);FIELD(VibSpeed,24);FIELD(VibLevel,26);FIELD(AmfWave,28);FIELD(AmfDelay,30);FIELD(AmfLength,32);FIELD(AmfRepeat,34);FIELD(AdsrWave,36);FIELD(AdsrDelay,38);FIELD(AdsrLength,40);FIELD(AdsrRepeat,42);FIELD(SustainPt,44);FIELD(SustainVal,46);FIELD(Effect1,64);FIELD(Effect,66);FIELD(Effect2,68);FIELD(Effect3,70);FIELD(EffectDelay,72);a->arp=d+74;
#undef FIELD
 /* Avoid malformed instruments causing unbounded effect loops on a 7 MHz CPU.
    Normal synth waves are at most 128 bytes; some effects use E2/E3 as scalar parameters. */
 #if !SC_ENABLE_PCM
 if(!a->SynthMode)return 0;
#endif
 if(a->SynthMode){if(a->Length<0||a->Length>64)return 0;switch(a->Effect){case 3:case 4:case 5:case 7:case 8:case 9:case 11:case 13:case 14:case 15:case 16:if(a->Effect2<0||a->Effect2>127||a->Effect3<0||a->Effect3>127)return 0;break;default:break;}}
 else if(a->SampleWaveNo>=0&&(unsigned)a->SampleWaveNo<p->sample_count){size_t words=(size_t)(a->Length&65535)+(a->Repeat==1?0:(a->Repeat&65535));if(words>65535&&p->samples[a->SampleWaveNo].len>131070)return 0;}
 }
 for(i=0;i<p->sample_count;i++){size_t len=p->samples[i].len;if(len>SIZE_MAX-need-1)return 0;p->samples[i].chipoff=need;need+=(len+1)&~(size_t)1;}
 p->chip_need=need;return 1;}
static void clear_parse(sc_player *p){free(p->samples);free(p->inst);p->samples=NULL;p->inst=NULL;p->sample_count=0;p->songs=p->positions=p->notes=p->instruments=p->waves=p->adsr=p->amf=(Table){0};}
int sc_parse(sc_player *p,const uint8_t *data,size_t n){if(n<8)return 0;if(!memcmp(data,"SOAR",4))return soar(p,data,n)&&validate(p);
#if SC_ENABLE_PACKED
 size_t i;for(i=0;i+40<=n;i++){if(be32(data+i)!=40)continue;if(packed(p,data+i,n-i)&&validate(p)){p->format=i?SC_PLAYER_PREFIXED:SC_PACKED;return 1;}clear_parse(p);if(!i)return 0;}
#endif
 return 0;}
sc_player *sc_open(const void *input,size_t n,size_t limit){sc_player *p;const uint8_t *d=input;if(!d||n<8)return NULL;if(!limit)limit=512u*1024;if(limit>32u*1024*1024||n>limit)return NULL;p=calloc(1,sizeof *p);if(!p)return NULL;p->register_cache=1;p->format=SC_SOAR;if(!memcmp(d,"@OAR",4)){
#if SC_ENABLE_LH
 p->owned=sc_unpack_lh(d,n,limit,&n);p->format=SC_LH;d=p->owned;
#else
 d=NULL;
#endif
 }else if(!memcmp(d,"SAUL",4)){
#if SC_ENABLE_ULTRA
 p->owned=sc_unpack_ultra(d,n,limit,&n);p->format=SC_ULTRA;d=p->owned;
#else
 d=NULL;
#endif
 }if(!d||!sc_parse(p,d,n)){sc_close(p);return NULL;}return p;}
sc_format sc_get_format(const sc_player *p){return p?p->format:0;}
unsigned sc_subsongs(const sc_player *p){return p?(unsigned)p->songs.count:0;}
unsigned sc_tick_hz(const sc_player *p,unsigned song){return p&&song<p->songs.count?(unsigned)song_at(p,song).TicksPerSecond:0;}
size_t sc_chip_bytes(const sc_player *p){return p?p->chip_need:0;}
void sc_get_volumes(const sc_player *p,unsigned out[4]){unsigned i;if(!out)return;for(i=0;i<4;i++)out[i]=p&&p->active?SC_MIN(64,p->channels[i].volume):0;}
unsigned sc_sync(const sc_player *p){return p?(unsigned)p->SyncValue:0;}
void sc_close(sc_player *p){if(!p)return;sc_stop(p);clear_parse(p);free(p->noise_cache);free(p->vibrato_map);free(p->arp_map);free(p->adsr_product);free(p->amf_map);free(p->owned);free(p);}
/* Internal access for start. */
Song sc_song_at(const sc_player *p,unsigned i){return song_at(p,i);}
