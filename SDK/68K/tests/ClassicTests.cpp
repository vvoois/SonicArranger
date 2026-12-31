/* Native host tests: compare integer tick state and wave bytes against the
   unchanged Desktop replayer. These are not Amiga timing/emulator tests. */
#include "internal.h"
#include "SonicPlaybackTransitions68k.h"
#include "Reader.hpp"
#include "Replay.hpp"
#include <iostream>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <array>
#include <algorithm>
#include <cstdlib>
using Data=std::vector<uint8_t>;
static void req(bool b,const char *s){if(!b)throw std::runtime_error(s);}
static void b16(Data& b,int n){b.push_back(uint8_t(n>>8));b.push_back(uint8_t(n));}
static void b32(Data& b,int n){b16(b,n>>16);b16(b,n);}
static void tag(Data& b,const char*s){while(*s)b.push_back(uint8_t(*s++));}
static void add(Data& b,const Data& x){b.insert(b.end(),x.begin(),x.end());}
static Data fixture(bool synth,bool packed,int effect=0,int vib=0,int delay=255){
 Data songs,voices,notes(32),inst(152),waves,samples,sample(128),none;
 for(int x:{6,4,0,0,0,50})b16(songs,x);
 for(int x:{0,4,4,4}){b16(voices,x);b16(voices,0);}
 notes[0]=49;notes[1]=1;notes[2]=0x10;
 auto word=[&](int at,int v){inst[at]=uint8_t(v>>8);inst[at+1]=uint8_t(v);};
 word(0,synth?1:0);word(4,32);word(6,synth?0:32);word(16,63);word(22,delay);word(24,7);word(26,vib);if(vib&&delay==255)notes[2]|=4;word(66,effect);word(68,0);word(70,63);word(72,1);
 inst[74]=0;inst[75]=2;inst[76]=0;inst[77]=4;inst[78]=7;
 std::string name="Native fixture";std::copy(name.begin(),name.end(),inst.begin()+122);
 for(int i=0;i<128;++i)sample[i]=i%64<32?80:176;
 if(synth)waves=sample;
 b32(samples,synth?0:1);if(!synth){if(!packed){b32(samples,32);b32(samples,32);samples.resize(samples.size()+30);}b32(samples,128);add(samples,sample);}
 Data out; if(!packed){tag(out,"SOARV1.0");auto chunk=[&](const char* t,int n,const Data& a){tag(out,t);b32(out,n);add(out,a);};chunk("STBL",1,songs);chunk("OVTB",1,voices);chunk("NTBL",8,notes);chunk("INST",1,inst);tag(out,"SD8B");add(out,samples);chunk("SYWT",synth?1:0,waves);chunk("SYAR",0,none);chunk("SYAF",0,none);}else{int offset=40;std::array<const Data*,8> parts{&songs,&voices,&notes,&inst,&waves,&none,&none,&samples};for(auto p:parts){b32(out,offset);offset+=static_cast<int>(p->size());}b16(out,0x2144);b16(out,0xffff);b32(out,0);for(auto p:parts)add(out,*p);tag(out,"deadbeef");b32(out,0);out.push_back(0);}return out;
}
struct Bus {std::array<uint16_t,256> regs{};unsigned dma=0,waits=0,writes=0,stops=0,pending=0;uint32_t chip_base=0x10000;size_t chip_size=0;int filter=0;
 static void write(void *u,uint16_t r,uint16_t v){auto& b=*static_cast<Bus*>(u);req(!(r&1)&&r<512,"bad register");b.writes++;b.regs[r/2]=v;if(r==0x96){if(v&0x8000){req(v&0x200,"master dma missing");req(!(b.pending&(v&15)),"restarted DMA before wait");for(int i=0;i<4;i++)if(v&(1u<<i)){auto a=0xa0+16*i;uint32_t addr=(uint32_t(b.regs[a/2])<<16)|b.regs[(a+2)/2];auto len=b.regs[(a+4)/2];req(len&&addr>=b.chip_base&&uint64_t(addr)+len*2<=uint64_t(b.chip_base)+b.chip_size,"invalid DMA pointer or length");}b.dma|=v&15;}else{b.pending|=b.dma&(v&15);b.dma&=~(v&15);b.stops++;}}}
 static void wait(void*u,unsigned n){auto& b=*static_cast<Bus*>(u);req(n>=2,"DMA wait too short");b.waits++;b.pending=0;}
 static void filt(void*u,int f){static_cast<Bus*>(u)->filter=f;}
 sc_bus callbacks(){return {this,write,wait,filt};}
};
static sa::Bytes asBytes(const Data& v){sa::Bytes b(static_cast<int>(v.size()));std::copy(v.begin(),v.end(),b.p->begin());return b;}
static unsigned compare(const Data& bytes,sc_format format,unsigned song=0){
 auto reference=sa::ReadModule(asBytes(bytes));auto rp=sa::Player::Create(reference,song,8000,sa::ChannelMode::Mono,true,true,false);
 std::unique_ptr<sc_player,decltype(&sc_close)> h(sc_open(bytes.data(),bytes.size(),0),sc_close);req(bool(h),"Classic open failed");req(sc_get_format(h.get())==format,"format");req(sc_subsongs(h.get())==unsigned(reference.Songs.size()),"subsong count");req(sc_tick_hz(h.get(),song)==unsigned(reference.Songs[song].TicksPerSecond),"tick frequency");
 const bool preparedNoise=std::getenv("SC_TEST_PREPARED_NOISE")!=nullptr;
 if(preparedNoise)req(sc_enable_prepared_noise(h.get(),1)==SC_OK,"prepare noise failed");
 if(std::getenv("SC_TEST_PREPARED_VIBRATO"))req(sc_enable_prepared_vibrato(h.get(),1)==SC_OK,"prepare vibrato failed");
 if(std::getenv("SC_TEST_PREPARED_AMF"))req(sc_enable_prepared_amf(h.get(),1)==SC_OK,"prepare AMF failed");
 if(std::getenv("SC_TEST_PREPARED_ADSR"))req(sc_enable_prepared_adsr(h.get(),1)==SC_OK,"prepare ADSR failed");
 if(std::getenv("SC_TEST_PREPARED_ARPEGGIO"))req(sc_enable_prepared_arpeggio(h.get(),1)==SC_OK,"prepare arpeggio failed");
 Bus bus;bus.chip_size=sc_chip_bytes(h.get());std::vector<uint16_t> chip((bus.chip_size+1)/2);req(sc_start(h.get(),song,chip.data(),bus.chip_size,bus.chip_base,bus.callbacks(),0)==SC_OK,"start failed");
 unsigned ticks=0;for(;ticks<100000;++ticks){if(preparedNoise)while(sc_prepare_noise(h.get())){}rp.Interrupt(0,false);auto r=sc_tick(h.get());if(rp.HasEnd){req(r==SC_ENDED,"end tick mismatch");break;}req(r==SC_OK,"early end");
  req(h->CurrentPosition==rp.CurrentPosition&&h->OverPatternPos==rp.OverPatternPos&&h->Speed==rp.Speed&&h->SyncValue==rp.SyncValue,"sequencer divergence");
  for(int v=0;v<4;v++){auto& ch=h->channels[v];auto& cv=h->voices[v];auto& rr=rp.Paula[v];auto& rv=rp.Voices[v];req(ch.volume==unsigned(std::clamp(rr.Volume,0,64)),"volume divergence");if(rr.Period>0)req(ch.period==unsigned(std::clamp(rr.Period,113,65535)),"period divergence");req(cv.HasInstrument==rv.HasInstrument&&cv.Instrument==rv.Instrument,"instrument divergence");for(int j=0;j<128;j++)req(cv.SynthWave[j]==rv.SynthWave[j],"synth wave divergence");
   unsigned reg=0xa0+16*v;uint32_t addr=(uint32_t(bus.regs[reg/2])<<16)|bus.regs[(reg+2)/2];req(addr==ch.addr&&bus.regs[(reg+4)/2]==ch.len,"location latch differs");req(addr>=bus.chip_base&&uint64_t(addr)+ch.len*2<=uint64_t(bus.chip_base)+bus.chip_size,"out of range audio block");
   if(rr.Length>=2){req(ch.len*2==unsigned(rr.Length&~1),"block length divergence");const auto *cdata=reinterpret_cast<const uint8_t*>(chip.data())+addr-bus.chip_base;for(unsigned j=0;j<ch.len*2;j++)req(cdata[j]==rr.Data[rr.Offset+int(j)],"sample data divergence");}
  }
 }
 req(ticks<100000,"test song did not end");req(bus.dma==0,"stop DMA");req(bus.waits>0&&bus.writes>0,"no bus activity");req(sc_tick(h.get())==SC_STATE,"stopped tick");
 req(sc_start(h.get(),song,chip.data(),bus.chip_size,bus.chip_base,bus.callbacks(),1)==SC_OK,"restart failed");for(unsigned i=0;i<ticks+10;i++){if(preparedNoise)while(sc_prepare_noise(h.get())){}req(sc_tick(h.get())==SC_OK,"repeat failed");}sc_stop(h.get());req(bus.dma==0,"repeat stop");return ticks;
}
static void transitions(){
 auto a=fixture(true,false),b=fixture(true,false,16);for(int i=0;i<4;i++){a[36+i*4]=a[37+i*4]=0;b[36+i*4]=b[37+i*4]=0;}
 std::unique_ptr<sc_player,decltype(&sc_close)> p(sc_open(a.data(),a.size(),0),sc_close),q(sc_open(b.data(),b.size(),0),sc_close);req(p&&q,"transition fixture");
 size_t na=sc_chip_bytes(p.get()),nb=sc_chip_bytes(q.get());std::vector<uint16_t> ca((na+1)/2),cb((nb+1)/2);
 Bus bus;bus.chip_base=0x10000;bus.chip_size=0x20000;sc_transition_source first{p.get(),0,ca.data(),na,0x10000,1},second{q.get(),0,cb.data(),nb,0x20000,1};
 std::unique_ptr<sc_transition,decltype(&sc_transition_destroy)> t(sc_transition_create(bus.callbacks()),sc_transition_destroy);req(bool(t),"transition create");req(sc_transition_start(t.get(),first)==SC_OK,"transition start");req(sc_transition_fade(t.get(),0,0)==SC_OK,"zero gain");req(sc_transition_tick(t.get())==SC_OK,"initial tick");for(int i=0;i<4;i++)req(bus.regs[(0xa8+i*16)/2]==0,"mute gain");
 req(sc_transition_fade(t.get(),64,4)==SC_OK,"fade in");for(int n=0;n<4;n++){req(sc_transition_tick(t.get())==SC_OK,"fade tick");for(int i=0;i<4;i++)req(bus.regs[(0xa8+i*16)/2]<=unsigned((n+1)*16),"fade gain bounds");}
 unsigned raw[4];sc_get_volumes(p.get(),raw);for(int i=0;i<4;i++)req(bus.regs[(0xa8+i*16)/2]==raw[i],"full volume parity");
 req(sc_transition_crossfade(t.get(),first,4)==SC_INVALID,"same player accepted");auto bad=second;bad.bus_address=first.bus_address;req(sc_transition_crossfade(t.get(),bad,4)==SC_INVALID,"overlap chip accepted");req(sc_transition_crossfade(t.get(),second,4)==SC_OK,"queue pair transition");
 for(unsigned n=1;n<=12;n++){req(sc_transition_tick(t.get())==SC_OK,"pair transition tick");unsigned phase=n<4?1:n<8?2:n<12?3:0;req(sc_transition_phase(t.get())==phase,"wrong transition phase");for(unsigned i=0;i<4;i++){unsigned reg=0xa0+16*i;uint32_t addr=uint32_t(bus.regs[reg/2])<<16|bus.regs[(reg+2)/2];bool next=(i<2&&n>=4)||(i>=2&&n>=8);uint32_t base=next?second.bus_address:first.bus_address;size_t size=next?nb:na;req(addr>=base&&addr<base+size,"wrong pair DMA ownership");req(bus.regs[(reg+8)/2]<=64,"volume outside Paula range");}}
 sc_get_volumes(q.get(),raw);for(int i=0;i<4;i++)req(bus.regs[(0xa8+i*16)/2]==raw[i],"incoming full gain");req(sc_transition_crossfade(t.get(),first,3)==SC_OK,"recycle old deck");for(int n=0;n<9;n++)req(sc_transition_tick(t.get())==SC_OK,"second handoff");req(sc_transition_fade(t.get(),0,2)==SC_OK,"fade out");for(int n=0;n<2;n++)req(sc_transition_tick(t.get())==SC_OK,"fade out tick");for(int i=0;i<4;i++)req(bus.regs[(0xa8+i*16)/2]==0,"fade out endpoint");sc_transition_stop(t.get());req(bus.dma==0,"DMA left enabled");
 std::cout<<"PASS: post-envelope gain, LR-pair DMA ownership, safe stop/restart, repeated crossfade\n";
}
int main(int argc,char **argv){try{
 transitions();
 auto raw=fixture(true,true);Data prefix(16,0x55);add(prefix,raw);
 unsigned ticks=0;for(int e=0;e<=17;e++)ticks+=compare(fixture(true,false,e),SC_SOAR);ticks+=compare(raw,SC_PACKED);ticks+=compare(prefix,SC_PLAYER_PREFIXED);ticks+=compare(fixture(false,false),SC_SOAR);
 for(int v:{1,2,7,-1,-17,32767,-32768}){ticks+=compare(fixture(true,false,0,v,0),SC_SOAR);ticks+=compare(fixture(true,false,0,v,255),SC_SOAR);}
 const Data ultra={83,65,85,76,86,49,46,48,0,0,1,156,38,109,83,163,0,41,147,196,38,251,196,37,140,192,185,68,164,52,120,42,50,92,10,51,172,97,211,102,38,255,234,73,116,136,91,150,250,36,130,163,106,45,94,1,66,47,248,78,132,151,184,247,47,42,184,196,78,7,16,211,164,46,36,97,142,0,197,180,117,89,76,30,69,220,137,184,226,54,52,100,144,118,196,39,137,18,94,185,197,31,220,242,70,170,190,16,171,244,202,213,39,64,191,85,172,52,95,82,31,79,101,81,74,20,120,95,41,22,92,235,5,179,255,235,243,88,64};
 const Data lh={
 #include "LhFixture.inc"
 };
 ticks+=compare(ultra,SC_ULTRA);ticks+=compare(lh,SC_LH);
 auto multi=fixture(true,false);Data song(multi.begin()+16,multi.begin()+28);multi.insert(multi.begin()+28,song.begin(),song.end());multi[15]=2;ticks+=compare(multi,SC_SOAR,1);
 auto bad=ultra;bad[12]^=1;req(!sc_open(bad.data(),bad.size(),0),"bad checksum accepted");req(!sc_open(ultra.data(),ultra.size(),100),"size limit ignored");
 for(auto& d:{raw,ultra,lh})for(size_t n=0;n<d.size();n++){auto* p=sc_open(d.data(),n,0);if(p){/* Packed owner footer is optional. */req(d==raw,"truncated compressed accepted");sc_close(p);}}
 for(int i=1;i<argc;i++){std::ifstream f(argv[i],std::ios::binary);req(bool(f),"cannot read fixture");Data d((std::istreambuf_iterator<char>(f)),{});auto fmt=sa::ReadModule(asBytes(d));sc_format format=fmt.UltraPacked?SC_ULTRA:fmt.LhCompressed?SC_LH:fmt.Packed?SC_PACKED:SC_SOAR;auto n=compare(d,format);ticks+=n;std::cout<<"PASS "<<argv[i]<<": "<<n<<" ticks\n";}
 std::cout<<"PASS: five formats, 18 synth effect fixtures, PCM instrument, repeat, register bounds, corruption, "<<ticks<<" reference ticks\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
