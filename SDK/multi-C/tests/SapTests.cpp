#include "SonicPlayback.h"
#include "Reader.hpp"
#include "Transitions.hpp"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <string>
#include <algorithm>
#include <span>
#include <cstdlib>
namespace fs=std::filesystem;
using namespace sa;
using Data=std::vector<uint8>;
void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
void be16(Data& b,int n){b.push_back(uint8(n>>8));b.push_back(uint8(n));}
void be32(Data& b,int n){be16(b,n>>16);be16(b,n);}
void tag(Data& b,const std::string& s){b.insert(b.end(),s.begin(),s.end());}
void add(Data& b,const Data& x){b.insert(b.end(),x.begin(),x.end());}
Data fixture(bool synth,bool packed,int effect=0,int repeat=2){
 Data songs,voices,notes(32),inst(152),waves,samples,sample(128),none;
 for(int x:{6,4,0,0,0,50})be16(songs,x);
 for(int x:{0,4,4,4}){be16(voices,x);be16(voices,0);}
 notes[0]=49;notes[1]=1;notes[2]=0x10;
 auto word=[&](int at,int v){inst[at]=uint8(v>>8);inst[at+1]=uint8(v);};
 word(0,synth?1:0);word(4,32);word(6,synth?0:32);word(16,63);word(22,255);word(66,effect);word(68,0);word(70,63);word(72,1);
 inst[74]=0;inst[75]=uint8(repeat);inst[76]=0;inst[77]=4;inst[78]=7;
 std::string name="Native fixture";std::copy(name.begin(),name.end(),inst.begin()+122);
 for(int i=0;i<128;++i)sample[i]=i%64<32?80:176;
 if(synth)waves=sample;
 be32(samples,synth?0:1);if(!synth){if(!packed){be32(samples,32);be32(samples,32);samples.resize(samples.size()+30);}be32(samples,128);add(samples,sample);}
 Data out; if(!packed){tag(out,"SOARV1.0");auto chunk=[&](const char* t,int n,const Data& a){tag(out,t);be32(out,n);add(out,a);};chunk("STBL",1,songs);chunk("OVTB",1,voices);chunk("NTBL",8,notes);chunk("INST",1,inst);tag(out,"SD8B");add(out,samples);chunk("SYWT",synth?1:0,waves);chunk("SYAR",0,none);chunk("SYAF",0,none);}else{int offset=40;std::array<const Data*,8> parts{&songs,&voices,&notes,&inst,&waves,&none,&none,&samples};for(auto p:parts){be32(out,offset);offset+=static_cast<int>(p->size());}be16(out,0x2144);be16(out,0xffff);be32(out,0);for(auto p:parts)add(out,*p);tag(out,"deadbeef");be32(out,0);out.push_back(0);}return out;
}
Bytes asBytes(const Data& v){Bytes b(static_cast<int>(v.size()));for(int i=0;i<b.size();++i)b[i]=v[i];return b;}
struct Settings{int rate=44100;ChannelMode mode=ChannelMode::Mono;bool pal=true,filter=true,interp=false;int song=0;};
Player player(const Module& m,Settings s){return Player::Create(m,s.song,s.rate,s.mode,s.filter,s.pal,s.interp);}
Data renderSmall(const Module& m,Settings s,int chunk,bool monitor=false){auto p=player(m,s);if(monitor)p.EnableMonitor();Data data;while(!p.EndOfStream()){auto b=p.Read(false,chunk);if(!b.size())break;data.insert(data.end(),b.data(),b.data()+b.size());require(data.size()<64000000,"Fixture exceeded render limit");}return data;}

void stereoMixTest(){
 constexpr const char* layouts[]={"LRRL","RLLR","LRLR","RLRL"};
 for(bool filter:{false,true})for(int v=0;v<4;++v){
  auto m=ReadModule(asBytes(fixture(true,false)));
  for(int j=0;j<4;++j)m.Voices[j].NoteAddress=(j==v?0:4);
  if(filter)m.Notes[0].Flags=0x1e;
  auto render=[&](int layout,int mix,int chunk,ChannelMode mode=ChannelMode::Stereo){
   auto p=Player::Create(m,0,8000,mode,filter,true,false);p.SetStereoMix(static_cast<StereoLayout>(layout),mix);
   Data out;for(;;){auto b=p.Read(false,chunk);if(!b.size())break;out.insert(out.end(),b.data(),b.data()+b.size());}return out;
  };
  const auto nominal=render(0,100,317);
  bool signal=false;for(auto b:nominal)signal|=b!=0;require(signal,"silent mix test");
  for(int layout=0;layout<4;++layout){
   bool left=layouts[layout][v]=='L';
   auto full=render(layout,100,127),reverse=render(layout,0,317),center=render(layout,50,80),mix20=render(layout,20,127),mix80=render(layout,80,317);
   require(full.size()==nominal.size()&&full.size()==reverse.size()&&full.size()==center.size()&&full.size()==mix20.size()&&full.size()==mix80.size(),"mix changed duration");
   for(size_t i=0;i<full.size();i+=2){
    int a=S8(full[i]),b=S8(full[i+1]);
    require((left?b:a)==0,"layout routing wrong");
    require(full[i]==reverse[i+1]&&full[i+1]==reverse[i],"0% must reverse sides");
    require(mix20[i]==mix80[i+1]&&mix20[i+1]==mix80[i],"20/80 symmetry");
    require(center[i]==center[i+1],"50% must be dual mono");
    require(std::abs(S8(center[i])-(a+b)*0.5)<=1,"50% level");
    require(std::abs(S8(mix20[i])-(a*0.2+b*0.8))<=1&&std::abs(S8(mix20[i+1])-(a*0.8+b*0.2))<=1,"20% level");
   }
  }
  for(auto mode:{ChannelMode::Mono,ChannelMode::Quad})require(render(0,100,80,mode)==render(3,20,127,mode),"mix changed mono/quad");
 }
 std::cout<<"PASS: four stereo layouts, isolated Paula voices, 0/20/50/80/100%, LED filter, mono/quad invariance\n";
}

using Handle=std::unique_ptr<sap_player,decltype(&sap_close)>;
void compareApi(const Data& bytes,int format,int song=0){
 auto m=ReadModule(asBytes(bytes));
 Handle h(sap_open_memory(bytes.data(),bytes.size()),sap_close);require(bool(h),sap_last_error());require(sap_format(h.get())==format,"format id");require(sap_subsong_count(h.get())==m.Songs.size(),"subsong count");
 for(auto mode:{ChannelMode::Mono,ChannelMode::Stereo,ChannelMode::Quad}){
  const int ch=static_cast<int>(mode); Settings settings{8000,mode,true,true,false,song};
  auto expected=renderSmall(m,settings,317);
  require(sap_start(h.get(),song,8000,ch,SAP_PAL|SAP_FILTER)==0,sap_last_error());
  size_t offset=0;std::vector<int16_t> pcm(513*ch);
  for(;;){int n=sap_render(h.get(),pcm.data(),513);require(n>=0,sap_last_error());require(offset+size_t(n)*ch<=expected.size(),"PCM length overflow");for(int i=0;i<n*ch;++i)require(pcm[i]==S8(expected[offset+i])*256,"PCM mismatch");for(size_t i=size_t(n)*ch;i<pcm.size();++i)require(pcm[i]==0,"EOF tail not cleared");offset+=size_t(n)*ch;if(!n)break;}
  require(offset==expected.size(),"PCM total length");require(sap_stop(h.get())==0,"stop");require(sap_render(h.get(),pcm.data(),513)==0,"stopped render");
  require(sap_start(h.get(),song,8000,ch,SAP_PAL|SAP_FILTER|SAP_REPEAT)==0,"restart");require(sap_render(h.get(),pcm.data(),513)==513,"loop render");
 }
}
Data readFile(const fs::path& p){std::ifstream f(p,std::ios::binary);require(bool(f),"cannot read fixture");return Data(std::istreambuf_iterator<char>(f),{});}
static void transitionTests(){
 auto f=fixture(true,false,0),g=fixture(true,false,16);
 auto make=[&](const Data& d){return Handle(sap_open_memory(d.data(),d.size()),sap_close);};
 auto render=[&](sap_player* p,unsigned chunk){std::vector<int16_t> out,buf(chunk*2);for(unsigned n=0;n<10000;++n){int k=sap_render(p,buf.data(),chunk);require(k>=0,"render transition error");if(!k)return out;out.insert(out.end(),buf.begin(),buf.begin()+k*2);}throw std::runtime_error("transition did not end");};
 auto base=make(f),incoming=make(g);require(base&&incoming,"transition handles");auto start=[&](sap_player* p){require(sap_start(p,0,8000,2,SAP_PAL)==0,"start transition fixture");};start(base.get());start(incoming.get());auto a=render(base.get(),157),b=render(incoming.get(),181);require(a.size()>600&&b.size()>600,"fixture too short");
 const unsigned overlap=300;auto check=[&](bool automatic,unsigned chunk){auto h=make(f),src=make(g);start(h.get());require(sap_crossfade(h.get(),src.get(),0,overlap,automatic)==0,"queue crossfade");src.reset();require(sap_set_repeat(h.get(),1)==SAP_ERROR,"repeat while queued");auto out=render(h.get(),chunk);size_t startFrame=automatic?a.size()/2-overlap:0;size_t expectedFrames=startFrame+b.size()/2;require(out.size()==expectedFrames*2,"crossfade duration");for(size_t frame=0;frame<expectedFrames;++frame)for(unsigned c=0;c<2;++c){int16_t want;if(frame<startFrame)want=a[frame*2+c];else if(frame<startFrame+overlap){unsigned pos=unsigned(frame-startFrame);int gain=int(uint64_t(pos+1)*65536/overlap);int16_t x=a[frame*2+c],y=b[pos*2+c];want=int16_t((int64_t(x)*(65536-gain)+int64_t(y)*gain)/65536);}else want=b[(frame-startFrame)*2+c];require(out[frame*2+c]==want,"crossfade PCM mismatch");}return out;};
 require(check(false,53)==check(false,211),"manual chunk parity");require(check(true,53)==check(true,211),"automatic chunk parity");
 auto h=make(f);start(h.get());require(sap_fade(h.get(),0,0)==0&&sap_fade(h.get(),65536,overlap)==0,"fade in");auto out=render(h.get(),67);require(out.size()==a.size(),"fade in duration");for(size_t j=0;j<a.size();++j){unsigned pos=unsigned(j/2)+1;int gain=pos>=overlap?65536:int(uint64_t(pos)*65536/overlap);require(out[j]==int64_t(a[j])*gain/65536,"fade in PCM");}
 start(h.get());require(sap_fade_at_end(h.get(),overlap)==0,"end fade");out=render(h.get(),79);require(out.size()==a.size(),"fade out duration");for(size_t j=0;j<a.size();++j){size_t frame=j/2,first=a.size()/2-overlap;int gain=frame<first?65536:65536-int(uint64_t(frame-first+1)*65536/overlap);require(out[j]==int64_t(a[j])*gain/65536,"fade out PCM");}
 start(h.get());require(sap_fade_stop(h.get(),overlap)==0,"fade stop");out=render(h.get(),91);require(out.size()==overlap*2&&out.back()==0,"fade stop duration/end");
 start(h.get());require(sap_crossfade(h.get(),incoming.get(),0,0,1)==0,"zero overlap");out=render(h.get(),51);auto joined=a;joined.insert(joined.end(),b.begin(),b.end());require(out==joined,"gapless zero crossfade");
 start(h.get());require(sap_crossfade(h.get(),incoming.get(),0,overlap,0)==0,"fade stop while crossing");std::vector<int16_t> buf(200);require(sap_render(h.get(),buf.data(),100)==100,"begin crossing");require(sap_fade_stop(h.get(),100)==0,"stop while crossing");out=render(h.get(),37);require(out.size()==200&&out.back()==0,"stop while crossing length");
 // The native player uses this same mixer. Chain a third deck from its switch event.
 auto eng=[&](const Data& d){return std::make_shared<Player>(Player::Create(ReadModule(asBytes(d)),0,8000,ChannelMode::Stereo,false,true,false));};
 TransitionMixer deck(eng(f));deck.queue(eng(g),overlap,true);std::vector<int16_t> chain,tmp;int switches=0;for(unsigned i=0;i<10000;++i){deck.render(tmp,73,true);chain.insert(chain.end(),tmp.begin(),tmp.end());while(!deck.switches.empty()){auto e=deck.switches.front();deck.switches.pop_front();++switches;require(e.at-e.start==overlap,"monitor timeline");if(switches==1)deck.queue(eng(f),overlap,true);}if(tmp.empty()&&switches==2)break;}require(switches==2&&chain.size()==2*a.size()+b.size()-4*overlap,"playlist duration/advance");
 std::cout<<"PASS: transition PCM, chunk invariance, gapless, source ownership, automatic tail, fade-stop, three-deck playlist\n";
}
int main(int argc,char** argv){try{
 if(argc==3&&std::string(argv[1])=="--write-fixture"){auto f=fixture(true,false);std::ofstream o(argv[2],std::ios::binary);o.write(reinterpret_cast<const char*>(f.data()),f.size());return o?0:1;}
 stereoMixTest();transitionTests();
 require(sap_api_version()==0x00010002,"ABI version");require(!sap_open_memory(nullptr,0),"invalid input");
 auto raw=fixture(true,true);Data pref(16,0x55);add(pref,raw);
 compareApi(fixture(true,false),SAP_SOAR);compareApi(raw,SAP_PACKED);compareApi(pref,SAP_PREFIXED_PACKED);compareApi(fixture(false,false),SAP_SOAR);
 const Data compressed={83,65,85,76,86,49,46,48,0,0,1,156,38,109,83,163,0,41,147,196,38,251,196,37,140,192,185,68,164,52,120,42,50,92,10,51,172,97,211,102,38,255,234,73,116,136,91,150,250,36,130,163,106,45,94,1,66,47,248,78,132,151,184,247,47,42,184,196,78,7,16,211,164,46,36,97,142,0,197,180,117,89,76,30,69,220,137,184,226,54,52,100,144,118,196,39,137,18,94,185,197,31,220,242,70,170,190,16,171,244,202,213,39,64,191,85,172,52,95,82,31,79,101,81,74,20,120,95,41,22,92,235,5,179,255,235,243,88,64};

 compareApi(compressed,SAP_ULTRA);
 // LH fixture generated from the same original synthetic module, not bundled music.
 const Data lh={
 #include "LhFixture.inc"
 };
 compareApi(lh,SAP_LH);
 auto bad=compressed;bad[12]^=1;require(!sap_open_memory(bad.data(),bad.size()),"bad checksum accepted");
 require(!sap_open_memory(raw.data(),39),"truncated packed accepted");
 auto data=fixture(true,false);Handle h(sap_open_memory(data.data(),data.size()),sap_close);data.clear();data.shrink_to_fit();require(bool(h),"input ownership");require(sap_start(h.get(),99,8000,2,0)==-1,"invalid subsong accepted");require(sap_start(h.get(),0,8000,3,0)==-1,"invalid channels accepted");require(sap_start(h.get(),0,8000,2,0)==0,"valid start");require(sap_render(h.get(),nullptr,1)==-1,"null buffer accepted");std::vector<int16_t> big(20000);require(sap_render(h.get(),big.data(),10000)>0,"large render");
 // C API: preserve settings across start/stop, reject invalid inputs without changing settings,
 // and change the crossfeed without restarting playback.
 require(sap_set_stereo_mix(h.get(),SAP_LRLR,20)==0,"API mix config");
 require(sap_set_stereo_mix(h.get(),-1,20)==-1&&sap_set_stereo_mix(h.get(),SAP_LRRL,101)==-1&&sap_set_stereo_mix(nullptr,SAP_LRRL,0)==-1,"API mix validation");
 require(sap_start(h.get(),0,8000,2,SAP_PAL|SAP_FILTER)==0,"API mix start");
 auto ref=Player::Create(ReadModule(asBytes(fixture(true,false))),0,8000,ChannelMode::Stereo,true,true,false);ref.SetStereoMix(StereoLayout::LRLR,20);
 std::vector<int16_t> mixed(400);auto compareChunk=[&]{int n=sap_render(h.get(),mixed.data(),200);auto expected=ref.Read(false,200);require(n*2==expected.size(),"API mix frame count");for(int i=0;i<expected.size();++i)require(mixed[i]==S8(expected[i])*256,"API mix PCM");};
 compareChunk();require(sap_set_stereo_mix(h.get(),SAP_RLLR,50)==0,"API live mix");ref.SetStereoMix(StereoLayout::RLLR,50);compareChunk();
 require(sap_stop(h.get())==0&&sap_start(h.get(),0,8000,2,SAP_PAL|SAP_FILTER)==0,"API mix restart");ref=Player::Create(ReadModule(asBytes(fixture(true,false))),0,8000,ChannelMode::Stereo,true,true,false);ref.SetStereoMix(StereoLayout::RLLR,50);compareChunk();
 // Independent handles, including looping past the end of the fixture.
 auto independent=fixture(true,false,16);Handle a(sap_open_memory(independent.data(),independent.size()),sap_close),b(sap_open_memory(independent.data(),independent.size()),sap_close);
 require(a&&b,"independent handles");require(sap_start(a.get(),0,8000,2,SAP_PAL|SAP_REPEAT)==0,"start repeat A");require(sap_start(b.get(),0,8000,2,SAP_PAL|SAP_REPEAT)==0,"start repeat B");
 std::vector<int16_t> aa(20000),bb(20000);require(sap_render(a.get(),aa.data(),10000)==10000,"repeat beyond EOF");
 require(sap_render(b.get(),bb.data(),5000)==5000,"repeat B first half");require(sap_render(b.get(),bb.data()+10000,5000)==5000,"repeat B second half");require(aa==bb,"independent handle or chunk parity");
 // STBL: add a duplicate subsong to a synthetic module, preserving all other sections.
 auto multi=fixture(true,false);Data song(multi.begin()+16,multi.begin()+28);multi.insert(multi.begin()+28,song.begin(),song.end());multi[15]=2;compareApi(multi,SAP_SOAR,1);
 for(int i=1;i<argc;++i){auto bytes=readFile(argv[i]);auto m=ReadModule(asBytes(bytes));int format=m.UltraPacked?SAP_ULTRA:m.LhCompressed?SAP_LH:m.Packed?SAP_PACKED:SAP_SOAR;compareApi(bytes,format);Handle f(sap_open_file(argv[i]),sap_close);require(bool(f),sap_last_error());require(sap_format(f.get())==format,"file API format");std::cout<<"PASS file: "<<argv[i]<<"\n";}
 std::cout<<"PASS: playback API formats, PCM parity (mono/stereo/quad), stop/restart/repeat, ownership, errors, multisong\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
