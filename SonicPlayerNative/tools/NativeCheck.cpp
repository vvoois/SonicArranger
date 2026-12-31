#include "Reader.hpp"
#include "Replay.hpp"
#include "Transitions.hpp"
#include "PlaylistPolicy.hpp"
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
struct Settings{int rate=44100;ChannelMode mode=ChannelMode::Mono;bool pal=true,filter=true,interp=false;int song=0;StereoLayout layout=StereoLayout::LRRL;int mix=100;};
Player player(const Module& m,Settings s){auto p=Player::Create(m,s.song,s.rate,s.mode,s.filter,s.pal,s.interp);p.SetStereoMix(s.layout,s.mix);return p;}
Data renderSmall(const Module& m,Settings s,int chunk,bool monitor=false){auto p=player(m,s);if(monitor)p.EnableMonitor();Data data;while(!p.EndOfStream()){auto b=p.Read(false,chunk);if(!b.size())break;data.insert(data.end(),b.data(),b.data()+b.size());require(data.size()<2000000,"Fixture exceeded render limit");}return data;}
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

void monitorTest(){
 auto m=ReadModule(asBytes(fixture(true,false,1,2)));
 // Play two positions with a position jump, a runtime length change, a hold and a cut.
 m.Songs[0].StopPos=1;
 for(int addr:{8,12,12,12})m.Voices.push_back(Voice{addr,0,0});
 m.Notes.resize(16);
 m.Notes[1]=Note{0x80,0,0x0b,1};
 m.Notes[8]=Note{49,1,0x19,3};
 m.Notes[9]=Note{0x7f,0,0,0};
 m.Notes[10]=Note{52,1,0x10,0};
 auto p=player(m,Settings{8000,ChannelMode::Stereo});
 auto reference=player(m,Settings{8000,ChannelMode::Stereo});p.EnableMonitor();
 int64 last=0;
 for(int i=0;i<4;++i){auto a=p.Read(false,400),b=reference.Read(false,400);require(a.size()==b.size()&&std::equal(a.data(),a.data()+a.size(),b.data()),"monitor changed PCM during queued render");last+=a.size()/2;}
 // Query the *heard* state after rendering ahead by 200 ms, not the current engine state.
 auto zero=p.MonitorAt(0);require(zero.Position==0&&zero.Row==0&&zero.Voices[0].Instrument==1&&zero.Voices[0].TriggerFrame==0&&zero.Voices[0].Level>0,"first row telemetry");
 bool jump=false,next=false,cut=false,retrigger=false;int64 previousFrame=-1;int64 firstTrigger=0;
 // Continue with the UI consuming delayed device frames, validating all PCM independently.
 auto consume=[&](int64 end){for(int64 f=previousFrame+1;f<=end;++f){auto s=p.MonitorAt(f);require(s.Frame<=f,"telemetry ahead of device");require(s.Row>=0&&s.Row<64,"invalid monitor row");for(auto v:s.Voices)require(v.Level>=0&&v.Level<=64,"invalid meter");if(s.Position==0&&s.Row==1){jump=true;require(s.Voices[0].TriggerFrame==firstTrigger,"hold retriggered instrument");}if(s.Position==1&&s.Row==0){next=true;require(s.Length==3&&s.Voices[0].Instrument==1,"9xx length or new position telemetry");}if(s.Position==1&&s.Row==1){cut=true;require(s.Voices[0].Instrument==0&&s.Voices[0].Level==0,"cut must clear instrument activity");}if(s.Position==1&&s.Row==2){require(s.Voices[0].TriggerInstrument==1&&s.Voices[0].TriggerFrame>0,"retrigger telemetry");if(s.Voices[0].Instrument==1)retrigger=true;}previousFrame=f;}};
 consume(last-1);
 while(!p.EndOfStream()){auto a=p.Read(false,127),b=reference.Read(false,127);require(a.size()==b.size(),"monitor changed PCM length");if(a.size()==0)break;require(std::equal(a.data(),a.data()+a.size(),b.data()),"monitor changed PCM");last+=a.size()/2;consume(last-1);}
 require(jump&&next&&cut&&retrigger,"missing playback monitor transitions");require(reference.EndOfStream(),"monitor changed replay termination");
 // A subsong that starts at a different position is displayed at its real position.
 auto sub=m.Songs[0];sub.StartPos=1;sub.RepeatPos=1; m.Songs.push_back(sub);auto multi=Player::Create(m,1,8000,ChannelMode::Mono,true,true,false);multi.EnableMonitor();require(multi.MonitorAt(0).Position==1,"subsong initial position");multi.Read(false,100);require(multi.MonitorAt(0).Position==1,"subsong playback position");
 std::cout<<"PASS: audio-frame monitor, Bxx/9xx, hold/cut/retrigger, subsong start and unchanged PCM\n";
}
void displayTest(){
 SongInfo song{4,24,0,70,0,50};
 require(EstimateRowsPerBeat(song)==6,"Pritacus 6 LPB estimate");
 require(DisplayBpm(50,4,6)==125.0,"Pritacus BPM");
 require(DisplayBpm(50,4,4)==187.5,"4 LPB exact BPM");
 require(EstimateRowsPerBeat(SongInfo{6,64,0,0,0,50})==4,"standard SA grid");
 require(DisplayBpm(50,6,6)==3000.0/36,"Fxx displayed BPM");
 require(DisplayBpm(50,0,6)==0,"invalid speed guard");
 auto m=ReadModule(asBytes(fixture(true,false)));
 auto named=[](Instrument& a,const std::string& n){a.Name=Bytes(30);for(int i=0;i<static_cast<int>(n.size())&&i<30;++i)a.Name[i]=static_cast<uint8>(n[i]);};
 auto a=m.Instruments[0];named(a,"Universal Pulse String V42");
 require(ExportVariantTag(a)=="V42","vibrato suffix");
 named(a,"808 Cowbell R03");require(ExportVariantTag(a)=="R03","retrigger suffix");
 named(a,"Wave (vol)");require(ExportVariantTag(a)=="VOL","volume suffix");
 named(a,"V42");require(ExportVariantTag(a).empty(),"standalone name not suffix");
 named(a,"Test V4X");require(ExportVariantTag(a).empty(),"invalid hex suffix");
 for(int fx=0;fx<=17;++fx){a.Effect=fx;bool expected=fx==2||fx==5||fx==7||fx==8||fx==9||fx==14||fx==15;require(UsesE1ControlWave(a)==expected,"E1 bank classification");}
 a.SynthMode=0;named(a,"Sample V42");require(ExportVariantTag(a).empty()&&!UsesE1ControlWave(a),"PCM not marked as synth variant");
 named(a,"Sample (vol)");require(ExportVariantTag(a)=="VOL","PCM volume clone suffix");
 m.Songs[0].StopPos=1;for(int addr:{8,12,12,12})m.Voices.push_back(Voice{addr,0,0});m.Notes.resize(16);
 m.Notes[8]=Note{49,1,0x0f,4};
 auto seek=Player::CreateAt(m,0,1,8000,ChannelMode::Mono,true,true,false);seek.EnableMonitor();
 require(seek.MonitorAt(0).Position==1,"seek initial monitor position");
 auto b=seek.Read(false,80);require(b.size()==80,"seek audio");
 auto after=seek.MonitorAt(0);require(after.Position==1&&after.Speed==4,"seek Fxx heard speed");
 require(DisplayBpm(50,after.Speed,6)==125.0,"live Fxx BPM");
 std::cout<<"PASS: tempo grid, Fxx display, export variant/E1 labels and seek monitor\n";
}
// Synthetic SOAR fixture independently compressed with Python/liblzma (raw LZMA1).
void ultraTest(){
 const Data compressed={83,65,85,76,86,49,46,48,0,0,1,156,38,109,83,163,0,41,147,196,38,251,196,37,140,192,185,68,164,52,120,42,50,92,10,51,172,97,211,102,38,255,234,73,116,136,91,150,250,36,130,163,106,45,94,1,66,47,248,78,132,151,184,247,47,42,184,196,78,7,16,211,164,46,36,97,142,0,197,180,117,89,76,30,69,220,137,184,226,54,52,100,144,118,196,39,137,18,94,185,197,31,220,242,70,170,190,16,171,244,202,213,39,64,191,85,172,52,95,82,31,79,101,81,74,20,120,95,41,22,92,235,5,179,255,235,243,88,64};
 auto a=ReadModule(asBytes(fixture(true,false,0,2))),b=ReadModule(asBytes(compressed));
 require(b.UltraPacked,"Ultra format recognition");
 for(auto mode:{ChannelMode::Mono,ChannelMode::Stereo,ChannelMode::Quad}){
    Settings s{8000,mode};require(renderSmall(a,s,80)==renderSmall(b,s,127),"Ultra fixture PCM mismatch");}
 for(int kind=0;kind<6;++kind){Data bad=compressed;
   if(kind==0)bad.pop_back();else if(kind==1)bad.push_back(1);else if(kind==2)bad[12]^=1;
   else if(kind==3)bad[8]=127;else if(kind==4)bad[16]=1;else bad[7]='9';
   bool rejected=false;try{ReadModule(asBytes(bad));}catch(const std::exception&){rejected=true;}require(rejected,"Malformed Ultra accepted");}
 std::cout<<"PASS: independent Ultra fixture, three PCM modes, six malformed containers\n";
}
// Host-side regression tests for exact PCM at live navigation boundaries.
void liveNavigationTest(){
 auto a=ReadModule(asBytes(fixture(true,false,0))), b=ReadModule(asBytes(fixture(true,false,16))), c=ReadModule(asBytes(fixture(false,false)));
 auto make=[](const Module& m){return std::make_shared<Player>(Player::Create(m,0,8000,ChannelMode::Stereo,false,true,false));};
 auto pull=[](TransitionMixer& m,unsigned n){std::vector<int16_t> out;m.render(out,n);return out;};
 auto compareMix=[](const std::vector<int16_t>& out,const std::vector<int16_t>& old,const std::vector<int16_t>& next,unsigned frames){
  require(out.size()==frames*2&&next.size()>=out.size(),"mix length");
  for(size_t i=0;i<out.size();++i)require(out[i]==CrossPcm(i<old.size()?old[i]:0,next[i],int((i/2+1)*GainOne/frames)),"live transition PCM");
 };
 TransitionMixer ref(make(a)), live(make(a));
 live.queue(make(b),700,true); // render-ahead tail must survive replacement
 require(pull(ref,100)==pull(live,100),"automatic lookahead prefix");
 require(live.cancelScheduled(),"cancel scheduled crossfade");
 require(pull(ref,101)==pull(live,101),"cancel lost or repeated PCM tail");
 auto target=make(c);live.queueImmediate(target,300);
 require(live.setScheduledDuration(350),"live duration before overlap");
 TransitionMixer fresh(make(c));compareMix(pull(live,350),pull(ref,350),pull(fresh,350),350);
 require(live.switches.size()==1&&live.switches.front().engine==target&&live.switches.front().start==201&&live.switches.front().at==551,"manual promotion identity/time");
 // The outgoing signal after retargeting is the entire old mix.
 TransitionMixer old(make(a)), interrupted(make(a));
 old.queue(make(b),400,false);interrupted.queue(make(b),400,false);
 require(pull(old,137)==pull(interrupted,137),"overlap initial prefix");
 require(!interrupted.cancelScheduled(),"active overlap must not cancel as scheduled");
 auto snapshot=pull(old,350);auto newTarget=make(c);
 interrupted.queueImmediate(newTarget,350);
 require(interrupted.emitted==137&&interrupted.switches.empty(),"retarget preview advanced cursor or leaked promotion");
 TransitionMixer clean(make(c));compareMix(pull(interrupted,350),snapshot,pull(clean,350),350);
 require(interrupted.switches.size()==1&&interrupted.switches.front().engine==newTarget&&interrupted.switches.front().start==137&&interrupted.switches.front().at==487,"retarget promotion identity/time");
 require(pull(interrupted,100)==pull(clean,100),"retarget incoming PCM continuation");
 // Fade-stop interruption, including an exhausted outgoing tail.
 TransitionMixer stopMix(make(a)), stopReference(make(a));
 stopMix.fadeStop(150);stopReference.fadeStop(150);
 require(pull(stopMix,50)==pull(stopReference,50),"fade stop prefix");
 auto stopTail=pull(stopReference,200);TransitionMixer newRef(make(c));
 stopMix.queueImmediate(make(c),200);compareMix(pull(stopMix,200),stopTail,pull(newRef,200),200);
 // Newest unstarted request supersedes older ones.
 TransitionMixer rapid(make(a));rapid.queueImmediate(make(b),200);auto last=make(c);rapid.queueImmediate(last,0);
 TransitionMixer lastRef(make(c));require(pull(rapid,99)==pull(lastRef,99),"zero-duration rapid selection PCM");
 require(rapid.switches.size()==1&&rapid.switches.front().engine==last&&rapid.switches.front().at==0,"last request wins");
 using R=RepeatMode;
 require(!Following(-1,4,R::None)&&!Following(-1,4,R::List),"standalone list policy");
 require(Following(-1,0,R::Song)->sameSong,"standalone repeat song");
 require(Following(0,3,R::None)->index==1&&!Following(2,3,R::None),"none sequence");
 require(Following(2,3,R::List)->index==0&&!Following(2,3,R::List)->sameSong,"list wrap");
 require(Following(1,3,R::Song)->sameSong&&Following(1,3,R::Song)->index==1,"repeat current song");
 require(Navigate(0,3,-1,R::List)==2&&Navigate(2,3,1,R::List)==0,"manual list wrap");
 require(!Navigate(0,3,-1,R::None)&&!Navigate(2,3,1,R::Song)&&!Navigate(0,0,1,R::List),"manual boundaries");
 require(Navigate(-1,3,1,R::None)==0&&Navigate(-1,3,-1,R::None)==2,"standalone navigation");
 // Near EOF automatic overlap is limited to the remaining real PCM.
 TransitionMixer shortDeck(make(a));auto raw=renderSmall(a,Settings{8000,ChannelMode::Stereo,true,false,false},127);
 unsigned frames=unsigned(raw.size()/2);require(frames>100,"fixture length");
 pull(shortDeck,frames-100);shortDeck.queue(make(b),8000,true);pull(shortDeck,101);
 require(shortDeck.switches.size()==1&&shortDeck.switches.front().start==frames-100&&shortDeck.switches.front().at==frames,"short tail crossfade clamp");
 std::cout<<"PASS: live navigation, lookahead cancellation, overlapping retarget, fade-stop interruption, repeat policy, short tail\n";
}
void selftest(){liveNavigationTest();stereoMixTest();ultraTest();displayTest();monitorTest();int n=0;for(bool synth:{false,true})for(int effect: synth?std::vector<int>{0,1,16}:std::vector<int>{0})for(int rep:{1,2,3}){auto a=ReadModule(asBytes(fixture(synth,false,effect,rep)));auto b=ReadModule(asBytes(fixture(synth,true,effect,rep)));require(a.Songs.size()==1&&b.Songs.size()==1,"song table");require(a.Samples.size()==(synth?0:1)&&b.Samples.size()==a.Samples.size(),"sample table");for(auto mode:{ChannelMode::Mono,ChannelMode::Stereo,ChannelMode::Quad}){Settings s{8000,mode};auto x=renderSmall(a,s,800),y=renderSmall(b,s,127);require(!x.empty()&&std::any_of(x.begin(),x.end(),[](auto v){return v!=0;}),"fixture silent");require(x==y,"SOAR/Packed PCM or buffer partition mismatch");require(x==renderSmall(a,s,80),"buffer partition mismatch");require(x==renderSmall(a,s,80,true),"monitor PCM mismatch");++n;}}
 auto m=ReadModule(asBytes(fixture(true,false)));auto p=player(m,Settings{8000,ChannelMode::Mono});auto c=p.Voices[0];require(p.LoadTrackInst(0,c,1),"load arp instrument");c.CurrNote=c.PrevNote=49;c.RowNote.Flags=0x10;for(int i=0;i<8;++i){p.ProcessVoice(0,c);int expected=PeriodOf(49+(i%2?4:0));require(p.Paula[0].Period==expected,"RE02 must not play third tone");}std::cout<<"PASS: RE=02 duet period sequence\n";
 auto raw=fixture(true,true);Data prefix(16,0x55);add(prefix,raw);require(ReadModule(asBytes(prefix)).Packed,"prefixed packed parser");for(int len:{0,7,39,100}){bool rejected=false;try{ReadModule(asBytes(Data(raw.begin(),raw.begin()+len)));}catch(const std::exception&){rejected=true;}require(rejected,"truncated file accepted");}std::cout<<"PASS: packed prefix and truncated inputs\n";std::cout<<"PASS: "<<n<<" PCM combinations (format and chunk-size equality)\n";}
void put16(std::ostream& f,unsigned n){f.put(char(n));f.put(char(n>>8));}void put32(std::ostream& f,unsigned n){put16(f,n);put16(f,n>>16);}
void waveHeader(std::ostream& f,unsigned bytes,Settings s){int ch=int(s.mode);f.seekp(0);f.write("RIFF",4);put32(f,36+bytes+(bytes&1));f.write("WAVEfmt ",8);put32(f,16);put16(f,1);put16(f,ch);put32(f,s.rate);put32(f,s.rate*ch);put16(f,ch);put16(f,8);f.write("data",4);put32(f,bytes);}
void render(const fs::path& input,const fs::path& output,Settings s){require(!fs::exists(output),"Output already exists; choose a new output file");auto p=player(LoadModule(input),s);std::ofstream f(output,std::ios::binary);if(!f)throw std::runtime_error("Cannot create WAV");try{waveHeader(f,0,s);uint64_t total=0;while(!p.EndOfStream()){auto b=p.Read(false,s.rate);if(!b.size())break;total+=b.size();require(total<=0xffffff00ULL&&total<=3600ULL*s.rate*int(s.mode),"Render exceeds WAV or one-hour safety limit");for(int i=0;i<b.size();++i)b[i]^=128;f.write(reinterpret_cast<const char*>(b.data()),b.size());require(bool(f),"WAV write error");}if(total&1)f.put(0);waveHeader(f,static_cast<unsigned>(total),s);f.close();require(bool(f),"WAV close failed");std::cout<<"Frames: "<<total/int(s.mode)<<"\n";}catch(...){f.close();std::error_code ec;fs::remove(output,ec);throw;}}
int compare(const fs::path& a,const fs::path& b,Settings s){auto p=player(LoadModule(a),s),q=player(LoadModule(b),s);uint64_t n=0;while(true){auto x=p.Read(false,s.rate),y=q.Read(false,s.rate);int common=std::min(x.size(),y.size());for(int i=0;i<common;++i)if(x[i]!=y[i]){std::cout<<"PCM differs at byte "<<n+i<<" (frame "<<(n+i)/int(s.mode)<<")\n";return 2;}if(x.size()!=y.size()){std::cout<<"PCM lengths differ at byte "<<n+common<<"\n";return 2;}if(!x.size())break;n+=x.size();require(n<=3600ULL*s.rate*int(s.mode),"Comparison exceeded one hour");}std::cout<<"PCM IDENTICAL: "<<n/int(s.mode)<<" frames, "<<n<<" bytes\n";return 0;}
int run(std::vector<fs::path> args){try{if(args.size()==1&&args[0]=="--self-test"){selftest();return 0;}if(args.size()<3){std::cout<<"SonicNativeCheck --self-test\nSonicNativeCheck --render input.sa output.wav [-s|-q] [-r48000] [-n] [-d] [-i] [-t0] [-lLRRL] [-p100]\nSonicNativeCheck --compare first.sa second.sa [same options]\n";return args.empty()?0:1;}Settings s;for(size_t i=3;i<args.size();++i){auto o=args[i].string();if(o=="-s")s.mode=ChannelMode::Stereo;else if(o=="-q")s.mode=ChannelMode::Quad;else if(o=="-n")s.pal=false;else if(o=="-d")s.filter=false;else if(o=="-i")s.interp=true;else if(o.starts_with("-r"))s.rate=std::stoi(o.substr(2));else if(o.starts_with("-t"))s.song=std::stoi(o.substr(2));else if(o.starts_with("-p")){size_t used=0;auto value=o.substr(2);s.mix=std::stoi(value,&used);require(used==value.size()&&s.mix>=0&&s.mix<=100,"Mix percentage must be 0..100");}else if(o.starts_with("-l")){auto layout=o.substr(2);if(layout=="LRRL")s.layout=StereoLayout::LRRL;else if(layout=="RLLR")s.layout=StereoLayout::RLLR;else if(layout=="LRLR")s.layout=StereoLayout::LRLR;else if(layout=="RLRL")s.layout=StereoLayout::RLRL;else throw std::runtime_error("Invalid stereo layout");}else throw std::runtime_error("Unknown option: "+o);}require(s.mode==ChannelMode::Stereo||(s.mix==100&&s.layout==StereoLayout::LRRL),"Stereo mix options require -s");if(args[0]=="--render"){render(args[1],args[2],s);return 0;}if(args[0]=="--compare")return compare(args[1],args[2],s);throw std::runtime_error("Unknown command");}catch(const std::exception& e){std::cerr<<"ERROR: "<<e.what()<<"\n";return 1;}}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){std::vector<fs::path> a;for(int i=1;i<argc;++i)a.emplace_back(argv[i]);return run(std::move(a));}
#else
int main(int argc,char** argv){std::vector<fs::path> a;for(int i=1;i<argc;++i)a.emplace_back(argv[i]);return run(std::move(a));}
#endif
