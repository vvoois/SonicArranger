// Format reader derived from SonicArranger2026 by Pyrdacor, MIT.
#include "Reader.hpp"
#include <limits>
namespace sa {
namespace {
struct Reader {
    const Bytes& data; int pos=0, end;
    Reader(const Bytes& d,int p=0,int e=-1):data(d),pos(p),end(e<0?d.size():e) {
        if(p<0 || p>end || end>d.size()) fail("Invalid section bounds");
    }
    [[noreturn]] void fail(const std::string& msg) const { throw std::runtime_error(msg+" at byte "+std::to_string(pos)); }
    void require(int n) const { if(n<0 || n>end-pos) fail("Truncated or invalid section"); }
    int u8(){require(1);return data[pos++];}
    int s8(){int v=u8();return v>=128?v-256:v;}
    int u16(){int h=u8();return h*256+u8();}
    int s16(){int v=u16();return v>=32768?v-65536:v;}
    int count(){unsigned h=u16(),l=u16();unsigned v=(h<<16)|l;if(v>INT32_MAX) fail("Invalid 32-bit size");return static_cast<int>(v);}
    Bytes bytes(int n){require(n);Bytes b(n);for(int i=0;i<n;++i)b[i]=data[pos++];return b;}
    std::string tag(){std::string s;for(int i=0;i<4;++i)s+=char(u8());return s;}
    int items(int width){int n=count();if(n>(end-pos)/width)fail("Invalid item count");return n;}
};
// Historical lh.library streams, adapted from the LibAncient port in
// NostalgicPlayer and Ancient (see LICENSES-LH.md). No external library.
Bytes decodeLh(const Bytes& input,int size){
    constexpr int n=317,root=632;
    struct Node{int frequency{},rank{},parent{},left{},right{};};
    std::array<Node,633> tree{};std::array<int,633> order{};
    for(int i=0;i<n;++i){tree[i]={1,i,n+i/2,0,0};order[i]=i;}
    for(int i=n;i<=root;++i){int a=2*(i-n),b=a+1;tree[i]={tree[a].frequency+tree[b].frequency,i,n+i/2,a,b};order[i]=i;}
    int cursor=0,left=0,byte=0;
    auto bits=[&](int count){int result=0;for(int i=0;i<count;++i){if(left==0){if(cursor>=input.size())throw std::runtime_error("Truncated LH bitstream");byte=input[cursor++];left=8;}result=result*2+((byte>>--left)&1);}return result;};
    auto update=[&](int code){while(code!=root){auto& a=tree[code];++a.frequency;int from=a.rank,to=from;while(to<root&&a.frequency>tree[order[to+1]].frequency)++to;
        if(from!=to){int other=order[to];auto& b=tree[other];auto& p=tree[a.parent];auto& q=tree[b.parent];int& slotA=p.left==code?p.left:p.right;int& slotB=q.left==other?q.left:q.right;std::swap(slotA,slotB);std::swap(a.parent,b.parent);std::swap(a.rank,b.rank);std::swap(order[from],order[to]);}code=a.parent;}++tree[root].frequency;};
    constexpr std::array<int,16> widths{5,5,6,6,6,7,7,7,7,8,8,8,9,9,9,10};
    std::array<int,16> offsets{};for(int i=1;i<16;++i)offsets[i]=offsets[i-1]+(1<<widths[i-1]);
    if(size<0||size>32*1024*1024)throw std::runtime_error("Invalid LH output size");
    Bytes out(size);int written=0;
    while(written<size){int code=root;while(code>=n)code=bits(1)?tree[code].right:tree[code].left;
        if(code==316)throw std::runtime_error("LH stream ended before declared output length");
        if(tree[root].frequency<32768)update(code);
        if(code<256)out[written++]=static_cast<uint8>(code);
        else{int group=bits(4),dist=offsets[group]+bits(widths[group]),count=code-255;
            if(dist<=0||dist>written||dist>4096||count>size-written)throw std::runtime_error("Invalid LH back-reference or output length");
            for(int i=0;i<count;++i){out[written]=out[written-dist];++written;}}
    }
    return out;
}
Bytes unpackLhSoar(const Bytes& input){
    constexpr int maxBytes=32*1024*1024;
    if(input.size()>maxBytes)throw std::runtime_error("Compressed SOAR exceeds safety limit");
    Reader r(input);if(r.tag()!="@OAR"||r.tag()!="V1.0")r.fail("Unsupported compressed SOAR version");
    std::vector<uint8> output{'S','O','A','R','V','1','.','0'};
    auto ensure=[&](int count){if(count<0||static_cast<size_t>(count)>maxBytes-output.size())r.fail("Expanded SOAR exceeds safety limit");};
    auto append=[&](const Bytes& data){ensure(data.size());if(data.size())output.insert(output.end(),data.data(),data.data()+data.size());};
    auto tag=[&](const char* from,const char* to,int max){if(r.tag()!=from)r.fail(std::string("Expected compressed SOAR section ")+from);int count=r.count();if(count>max)r.fail("Compressed SOAR section count exceeds limit");ensure(8);for(int i=0;i<4;++i)output.push_back(static_cast<uint8>(to[i]));for(int shift:{24,16,8,0})output.push_back(static_cast<uint8>(count>>shift));return count;};
    auto block=[&](int size){ensure(size);int packedSize=r.count();if(packedSize<=0)r.fail("Empty LH block");append(decodeLh(r.bytes(packedSize),size));};
    int count=tag("@TBL","STBL",64);if(!count)r.fail("No subsongs");append(r.bytes(count*12));
    count=tag("@VTB","OVTB",1000);if(count)block(count*16);
    count=tag("@TBL","NTBL",65535);if(count)block(count*4);
    count=tag("@NST","INST",255);if(count)block(count*152);
    count=tag("@D8B","SD8B",255);append(r.bytes(count*38));
    std::vector<int> sizes;for(int i=0;i<count;++i){int size=r.count();if(size>16*1024*1024)r.fail("Compressed PCM exceeds safety limit");sizes.push_back(size);ensure(4);for(int shift:{24,16,8,0})output.push_back(static_cast<uint8>(size>>shift));}
    for(int size:sizes)if(size)block(size);
    count=tag("@YWT","SYWT",4096);if(count)block(count*128);
    count=tag("@YAR","SYAR",4096);if(count)block(count*128);
    count=tag("@YAF","SYAF",4096);if(count)block(count*128);
    if(r.pos<r.end){if(r.tag()!="EDAT")r.fail("Unexpected trailing compressed SOAR section");ensure(24);for(char c:std::string("EDAT"))output.push_back(static_cast<uint8>(c));append(r.bytes(20));}
    if(r.pos!=r.end)r.fail("Unexpected trailing compressed SOAR data");
    Bytes result(static_cast<int>(output.size()));std::copy(output.begin(),output.end(),result.p->begin());return result;
}

// Ultra Packed v1, standard raw LZMA1, lc=3 lp=0 pb=2 dictionary=64 KiB.
// Independent decoder based on the published LZMA bitstream specification.
// The container requires an end marker, exact length, Adler-32 and SOARV1.0.
Bytes unpackUltraSoar(const Bytes& data){
    constexpr int limit=32*1024*1024,dict=65536;
    if(data.size()<21||data.size()>limit)throw std::runtime_error("Invalid Ultra Packed size");
    Reader r(data);if(r.tag()!="SAUL"||r.tag()!="V1.0")r.fail("Unsupported Ultra Packed version");
    const int size=r.count();if(size<8||size>limit)r.fail("Invalid Ultra Packed expanded size");
    const std::uint32_t checkHigh=r.u16(),checkLow=r.u16();
    const std::uint32_t expected=(checkHigh<<16)|checkLow;
    constexpr int match=0,rep=64,g0=80,g1=96,g2=112,shortRep=128,lit=192,len=6400,rlen=7000,slot=7600,dist=8000,align=8200;
    std::array<std::uint16_t,8220> probs{};probs.fill(1024);
    std::uint32_t range=0xffffffffu,code=0;
    if(r.u8()!=0)r.fail("Invalid LZMA range prefix");
    for(int i=0;i<4;++i)code=(code<<8)|r.u8();
    auto norm=[&](){if(range<0x01000000u){range<<=8;code=(code<<8)|r.u8();}};
    auto bit=[&](int i){auto& p=probs.at(i);std::uint32_t bound=(range>>11)*p;int b=code>=bound;
        if(b){range-=bound;code-=bound;p=static_cast<std::uint16_t>(p-(p>>5));}
        else{range=bound;p=static_cast<std::uint16_t>(p+((2048-p)>>5));}norm();return b;};
    auto tree=[&](int base,int n,bool rev=false){int m=1,v=0;for(int k=0;k<n;++k){int b=bit(base+m);m=2*m+b;v|=b<<(rev?k:n-1-k);}return v;};
    auto direct=[&](int n){std::uint32_t v=0;for(int k=0;k<n;++k){range>>=1;bool b=code>=range;if(b)code-=range;v=(v<<1)|std::uint32_t(b);norm();}return v;};
    auto length=[&](int base,int ps){if(!bit(base))return 2+tree(base+2+ps*8,3);if(!bit(base+1))return 10+tree(base+34+ps*8,3);return 18+tree(base+66,8);};
    auto distance=[&](int l)->std::uint32_t{int s=tree(slot+std::min(l-2,3)*64,6);if(s<4)return static_cast<std::uint32_t>(s);
        int n=s/2-1;std::uint32_t base=std::uint32_t(2+(s&1))<<n;if(s<14)return base+tree(dist+static_cast<int>(base)-s-1,n,true);
        return base+(direct(n-4)<<4)+tree(align,4,true);};
    Bytes out(size);int pos=0,state=0,previous=0;std::array<std::uint32_t,4> reps{};std::uint32_t a=1,b=0;
    auto past=[&](std::uint32_t d){if(d>=static_cast<std::uint32_t>(pos)||d>=dict)r.fail("Invalid Ultra Packed back-reference");return int(out[pos-1-static_cast<int>(d)]);};
    auto put=[&](int v){if(pos>=size)r.fail("Ultra Packed output overflow");out[pos++]=static_cast<uint8>(v);previous=v;a=(a+v)%65521u;b=(b+a)%65521u;};
    for(;;){int ps=pos&3;
        if(!bit(match+state*4+ps)){
            int base=lit+(previous>>5)*768,m=1;
            if(state>=7){int v=past(reps[0]);bool same=true;for(int k=7;k>=0;--k){int mb=(v>>k)&1;int x=bit(base+m+(same?(1+mb)*256:0));m=m*2+x;if(x!=mb)same=false;}}
            else m=256+tree(base,8);
            state=state<4?0:state<10?state-3:state-6;put(m-256);continue;
        }
        int n=0;std::uint32_t d=0;
        if(!bit(rep+state)){
            n=length(len,ps);d=distance(n);if(d==0xffffffffu){if(n!=2||pos!=size)r.fail("Invalid Ultra Packed end marker");break;}
            reps={d,reps[0],reps[1],reps[2]};state=state<7?7:10;
        }else{
            int which=0;
            if(!bit(g0+state)){if(!bit(shortRep+state*4+ps)){n=1;state=state<7?9:11;}else{n=length(rlen,ps);state=state<7?8:11;}}
            else{which=!bit(g1+state)?1:2+bit(g2+state);n=length(rlen,ps);state=state<7?8:11;}
            d=reps[which];for(int j=which;j>0;--j)reps[j]=reps[j-1];reps[0]=d;
        }
        if(d>=static_cast<std::uint32_t>(pos)||d>=dict||n>size-pos)r.fail("Invalid Ultra Packed match bounds");
        for(int i=0;i<n;++i)put(past(d));
    }
    if(code!=0||r.pos!=r.end)r.fail("Invalid Ultra Packed range termination");
    if(((b<<16)|a)!=expected)r.fail("Ultra Packed checksum mismatch");
    constexpr char magic[]="SOARV1.0";for(int i=0;i<8;++i)if(out[i]!=static_cast<uint8>(magic[i]))r.fail("Ultra Packed SOAR header mismatch");
    return out;
}

SongInfo readSong(Reader& r){return {r.s16(),r.s16(),r.s16(),r.s16(),r.s16(),r.s16()};}
Voice readVoice(Reader& r){return {r.s16(),r.s8(),r.s8()};}
Note readNote(Reader& r){return {r.u8(),r.u8(),r.u8(),r.u8()};}
Instrument readInst(Reader& r){
    Instrument a{};
    a.SynthMode=r.s16();a.SampleWaveNo=r.s16();a.Length=r.s16();a.Repeat=r.s16();a.Unknown8=r.bytes(8);
    a.Volume=r.s16();a.FineTuning=r.s16();a.Portamento=r.s16();a.VibDelay=r.s16();a.VibSpeed=r.s16();a.VibLevel=r.s16();
    a.AmfWave=r.s16();a.AmfDelay=r.s16();a.AmfLength=r.s16();a.AmfRepeat=r.s16();a.AdsrWave=r.s16();a.AdsrDelay=r.s16();a.AdsrLength=r.s16();a.AdsrRepeat=r.s16();a.SustainPt=r.s16();a.SustainVal=r.s16();a.Unknown16=r.bytes(16);
    a.Effect1=r.s16();a.Effect=r.s16();a.Effect2=r.s16();a.Effect3=r.s16();a.EffectDelay=r.s16();
    for(int i=0;i<3;++i)a.Arpeggios.push_back({r.u8(),r.u8(),r.bytes(14)});
    a.Name=r.bytes(30);return a;
}
template<class T,class F> void items(Reader& r,Vec<T>& v,int n,F f){for(int i=0;i<n;++i)v.push_back(f(r));}
void samples(Reader& r,Module& m,bool packed){
    int n=r.items(packed?4:42);Vec<Sample> s(n);
    if(!packed){for(auto& x:s)x.Length=r.count();for(auto& x:s)x.Repeat=r.count();for(auto& x:s)x.Name=r.bytes(30);}
    Vec<int> sizes(n);for(auto& x:sizes)x=r.count();
    for(int i=0;i<n;++i){s[i].Data=r.bytes(sizes[i]);if(packed){s[i].Length=sizes[i]/2;s[i].Repeat=1;}m.Samples.push_back(std::move(s[i]));}
}
void validate(const Module& m){
    if(m.Songs.empty()||m.Voices.empty()||m.Voices.size()%4||m.Notes.empty())throw std::runtime_error("Missing or invalid song, voice or note table");
    for(const auto& s:m.Songs)if(s.StartPos<0||s.StopPos<s.StartPos||s.StopPos>=m.Positions()||s.RepeatPos<0||s.RepeatPos>=m.Positions()||s.PatternLength<1||s.PatternLength>64||s.Speed<1||s.Speed>16||s.TicksPerSecond<1||s.TicksPerSecond>200)throw std::runtime_error("Invalid song timing or sequence bounds");
}
Module soar(const Bytes& d){
    Reader r(d); r.tag();Module m;m.Version=r.tag();m.SampleInfo=true;
    while(r.pos<r.end){auto tag=r.tag();
        if(tag=="STBL")items(r,m.Songs,r.items(12),readSong);
        else if(tag=="OVTB")items(r,m.Voices,r.items(16)*4,readVoice);
        else if(tag=="NTBL")items(r,m.Notes,r.items(4),readNote);
        else if(tag=="INST")items(r,m.Instruments,r.items(152),readInst);
        else if(tag=="SD8B")samples(r,m,false);
        else if(tag=="SYWT"||tag=="SYAR"||tag=="SYAF"){
            auto& target=tag=="SYWT"?m.Waves:tag=="SYAR"?m.AdsrWaves:m.AmfWaves;
            items(r,target,r.items(128),[](Reader& x){return x.bytes(128);});
        }else if(tag=="EDAT")m.EditData=r.bytes(20);
        else r.fail("Unknown SOAR tag "+tag);
    }
    validate(m);return m;
}
Module packed(const Bytes& d,int start){
    Reader head(d,start);std::array<int,8> o{};for(auto& x:o)x=head.count();
    if(o[0]!=40)head.fail("Invalid packed header");
    head.u16();
    if(head.u16()!=65535)head.fail("Missing packed marker");
    head.require(4);
    constexpr std::array<int,7> width{12,4,4,152,128,128,128};
    for(int i=0;i<8;++i){if(o[i]<40||o[i]>d.size()-start||(i&&o[i]<o[i-1]))head.fail("Invalid packed offsets");if(i&&(o[i]-o[i-1])%width[i-1])head.fail("Invalid packed table size");}
    Module m;m.Packed=true;m.Version="V1.0";
    auto section=[&](int i){return Reader(d,start+o[i],start+o[i+1]);};
    auto a=section(0);items(a,m.Songs,(a.end-a.pos)/12,readSong);
    auto b=section(1);items(b,m.Voices,(b.end-b.pos)/4,readVoice);
    auto c=section(2);items(c,m.Notes,(c.end-c.pos)/4,readNote);
    auto e=section(3);items(e,m.Instruments,(e.end-e.pos)/152,readInst);
    for(int i=4;i<=6;++i){auto r=section(i);auto& v=i==4?m.Waves:i==5?m.AdsrWaves:m.AmfWaves;items(r,v,(r.end-r.pos)/128,[](Reader& x){return x.bytes(128);});}
    Reader r(d,start+o[7]);samples(r,m,true);
    if(r.end-r.pos>=12&&r.tag()=="dead"&&r.tag()=="beef"&&r.count()==0){while(r.pos<r.end){int x=r.u8();if(!x||!(x&128))break;m.Owner+=char(~x&127);}}
    validate(m);return m;
}
}
Module ReadModule(const Bytes& d){
    if(d.size()<8)throw std::runtime_error("File is too short");
    if(d[0]=='S'&&d[1]=='O'&&d[2]=='A'&&d[3]=='R')return soar(d);
    if(d[0]=='S'&&d[1]=='A'&&d[2]=='U'&&d[3]=='L'){auto m=soar(unpackUltraSoar(d));m.UltraPacked=true;return m;}
    if(d[0]=='@'&&d[1]=='O'&&d[2]=='A'&&d[3]=='R'){auto m=soar(unpackLhSoar(d));m.LhCompressed=true;return m;}
    std::string error="No packed SA header found";
    // Validate candidates rather than trusting a byte pattern inside a 68000 replayer.
    for(int i=0;i<=d.size()-40;++i)if(d[i]==0&&d[i+1]==0&&d[i+2]==0&&d[i+3]==40){try{return packed(d,i);}catch(const std::runtime_error& ex){error=ex.what();if(i==0)throw;}}
    throw std::runtime_error(error);
}
Module LoadModule(const std::filesystem::path& path){
    std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f)throw std::runtime_error("Cannot open input module");auto len=f.tellg();
    if(len<0||len>64*1024*1024)throw std::runtime_error("Input exceeds 64 MiB limit");
    Bytes b(static_cast<int>(len));f.seekg(0);if(b.size()&&!f.read(reinterpret_cast<char*>(&b[0]),b.size()))throw std::runtime_error("Cannot read input module");return ReadModule(b);
}
}
