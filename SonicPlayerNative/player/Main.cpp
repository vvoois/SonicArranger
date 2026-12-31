// Standalone playback monitor for the C++ port of Pyrdacor's replay engine.
#include <tuple>
#include <cwchar>
#include <limits>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <array>
#include <memory>
#include <string>
#include <vector>
#include <filesystem>
#include <optional>
#include "PlaylistPolicy.hpp"
#include "Reader.hpp"
#include "Transitions.hpp"
#ifdef _MSC_VER
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

namespace {
using namespace sa;
enum Id { Open=100, Play, Pause, Stop, Song, Rate, Mode, Pal, Filter, Interp, Loop, Gain, List, Title, Status, ClockLabel, Tabs, Pattern, MonitorList, MonitorCaption, SeqList, SeqSlider, SeqCaption, BeatGrid, StereoMix, StereoMixLabel, Playlist, AddFiles, ClearFiles, FadeIn, FadeOut, Crossfade, FadeStop, Previous, Next, RepeatSong, RepeatList };
struct Block { WAVEHDR hdr{}; std::vector<short> pcm; bool prepared=false; };
struct InstrumentActivity { unsigned active{}, trigger{}; bool operator==(const InstrumentActivity&) const = default; };
std::wstring wide(const std::string& s){return std::wstring(s.begin(),s.end());}
std::wstring hex(int n,int width=2){wchar_t s[24]{};std::swprintf(s,std::size(s),L"%0*X",width,static_cast<unsigned>(n));return s;}
std::wstring dec(int n,int width=2){wchar_t s[24]{};std::swprintf(s,std::size(s),L"%0*d",width,n);return s;}
std::wstring noteName(int n){
    constexpr const wchar_t* names[]={L"C-",L"C#",L"D-",L"D#",L"E-",L"F-",L"F#",L"G-",L"G#",L"A-",L"A#",L"B-"};
    if(!n)return L"---";if(n==0x7f)return L"OFF";if(n==0x80)return L"HLD";
    if(n<1||n>108)return hex(n,3);
    return std::wstring(names[(n-1)%12])+std::to_wstring((n-1)/12);
}
std::wstring effectName(int n){
    constexpr const wchar_t* names[]={L"No effect",L"Wave negator",L"Free negator",L"Rotate vertical",L"Rotate horizontal",L"Alien voice",L"Poly negator",L"Shack wave 1",L"Shack wave 2",L"Metawdrpk",L"Laser AMF",L"Wave alias",L"Noise generator 1",L"Low pass filter 1",L"Low pass filter 2",L"Oscillator 1",L"Noise generator 2",L"FM drum"};
    return n>=0&&n<static_cast<int>(std::size(names))?names[n]:L"Effect "+std::to_wstring(n);
}
std::wstring activityText(InstrumentActivity a){
    std::wstring s;for(int v=0;v<4;++v){unsigned bit=1u<<v;if((a.active|a.trigger)&bit){if(!s.empty())s+=L" ";s+=std::to_wstring(v+1);if(a.trigger&bit)s+=L"*";}}
    return s;
}
void rectFill(HDC dc,int x,int y,int w,int h,COLORREF color){if(w<=0||h<=0)return;RECT r{x,y,x+w,y+h};SetDCBrushColor(dc,color);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));}
void label(HDC dc,int x,int y,int w,int h,const std::wstring& s,COLORREF color,UINT align=DT_LEFT){if(w<=0||h<=0)return;SetTextColor(dc,color);RECT r{x,y,x+w,y+h};DrawTextW(dc,s.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS|align);}

struct App {
    HWND window{}, title{}, status{}, clock{}, list{}, tabs{}, pattern{}, monitorList{}, monitorCaption{}, sequenceList{}, sequenceSlider{}, sequenceCaption{}; HINSTANCE instance{};
    HFONT uiFont{}, monoFont{}, titleFont{};
    std::filesystem::path path; std::unique_ptr<Module> module; std::shared_ptr<Player> engine; std::unique_ptr<TransitionMixer> mixer;
    struct Deck {
        std::filesystem::path path;
        int index = -1, song = 0;
    };
    struct Request { Deck deck; std::shared_ptr<Player> player; };
    std::vector<std::filesystem::path> playlist;
    Deck audibleDeck, renderDeck;
    std::optional<Deck> queuedDeck;
    std::deque<std::pair<TransitionMixer::Switch, Deck>> pendingSwitches;
    uint64_t monitorOrigin=0;
    bool fadeStopping=false, manualQueued=false, replanAfterTerminal=false;
    HWND playlistList{};
    HWAVEOUT wave{}; std::array<Block,4> blocks; bool paused=false,eof=false;
    unsigned rate=48000,channels=2; std::uint64_t submitted=0,deviceFrames=0;
    ULONGLONG lastVisual=0;
    MonitorFrame monitor{}; std::vector<InstrumentActivity> activity; int sequenceCurrentIndex{-1}; bool draggingSequence=false; std::wstring lastTempoLabel;
    HWND item(int id) const{return GetDlgItem(window,id);}
    void text(HWND h,const std::wstring& s){SetWindowTextW(h,s.c_str());}
    void error(const std::exception& e){MessageBoxW(window,wide(e.what()).c_str(),L"SonicPlayer error",MB_OK|MB_ICONERROR);}
    void check(MMRESULT result){if(result==MMSYSERR_NOERROR)return;char buf[256]{};waveOutGetErrorTextA(result,buf,256);throw std::runtime_error(std::string("WaveOut: ")+buf+" ("+std::to_string(result)+")");}
    bool checked(int id) const {return SendMessageW(item(id),BM_GETCHECK,0,0)==BST_CHECKED;}
    int selected(int id) const {return static_cast<int>(SendMessageW(item(id),CB_GETCURSEL,0,0));}
    int rowsPerBeat() const {
        if(!module || selected(Song)<0) return 4;
        int choice=selected(BeatGrid);
        return choice>0 ? choice : EstimateRowsPerBeat(module->Songs[selected(Song)]);
    }
    void updateTempoLabel(){
        if(!module || selected(Song)<0)return;
        const auto& song=module->Songs[selected(Song)];
        int speed=monitor.Speed>0?monitor.Speed:song.Speed, lpb=rowsPerBeat();
        wchar_t tempo[96]{};
        std::swprintf(tempo,std::size(tempo),L"%.1f BPM (%d LPB%ls) | %.1f ms/row",DisplayBpm(song.TicksPerSecond,speed,lpb),lpb,selected(BeatGrid)<=0?L", est.":L"",1000.0*speed/song.TicksPerSecond);
        auto summary=L"Positions "+std::to_wstring(song.StartPos)+L"–"+std::to_wstring(song.StopPos)+L" | Repeat "+std::to_wstring(song.RepeatPos)+L" | "+std::to_wstring(monitor.Length>0?monitor.Length:song.PatternLength)+L" rows | Speed "+std::to_wstring(speed)+L" | IRQ "+std::to_wstring(song.TicksPerSecond)+L" | "+tempo;
        if(summary!=lastTempoLabel){text(status,summary);lastTempoLabel=std::move(summary);}
    }
    int sequenceCount() const { return sequenceList ? static_cast<int>(SendMessageW(sequenceList,LB_GETCOUNT,0,0)) : 0; }
    int currentSequenceIndex() const { return sequenceList ? static_cast<int>(SendMessageW(sequenceList,LB_GETCURSEL,0,0)) : -1; }
    int positionAtSequenceIndex(int index) const {
        if(!module || selected(Song) < 0) return 0;
        auto s = module->Songs[selected(Song)];
        int count = std::max(1, s.StopPos - s.StartPos + 1);
        index = std::clamp(index, 0, count - 1);
        return s.StartPos + index;
    }
    int sequenceIndexOfPosition(int position) const {
        if(!module || selected(Song) < 0) return -1;
        auto s = module->Songs[selected(Song)];
        if(position<s.StartPos||position>s.StopPos)return -1;
        return position - s.StartPos;
    }
    void syncSequenceUi(int position){
        if(draggingSequence || !sequenceList || !sequenceSlider || !module || selected(Song) < 0) return;
        int idx = sequenceIndexOfPosition(position);
        if(idx < 0){sequenceCurrentIndex=-1;SendMessageW(sequenceList,LB_SETCURSEL,static_cast<WPARAM>(-1),0);return;}
        if(sequenceCurrentIndex==idx && currentSequenceIndex()==idx && static_cast<int>(SendMessageW(sequenceSlider,TBM_GETPOS,0,0))==idx)return;
        sequenceCurrentIndex = idx;
        SendMessageW(sequenceList,LB_SETCURSEL,idx,0);
        SendMessageW(sequenceSlider,TBM_SETPOS,TRUE,idx);
        int top = static_cast<int>(SendMessageW(sequenceList,LB_GETTOPINDEX,0,0));
        int visible = 1;
        RECT rr{}; GetClientRect(sequenceList,&rr);
        if(rr.bottom > rr.top){ int itemH = static_cast<int>(SendMessageW(sequenceList,LB_GETITEMHEIGHT,0,0)); if(itemH > 0) visible = std::max(1,static_cast<int>(rr.bottom-rr.top)/itemH); }
        if(idx < top || idx >= top + visible) SendMessageW(sequenceList,LB_SETTOPINDEX,std::max(0, idx - visible/2),0);
    }
    StereoLayout stereoLayout() const {
        int mode=selected(Mode);return ValidStereoLayout(mode-1)?static_cast<StereoLayout>(mode-1):StereoLayout::LRRL;
    }
    int stereoMixPercent() const { return static_cast<int>(SendMessageW(item(StereoMix),TBM_GETPOS,0,0)); }
    void updateStereoMix(){
        int p=stereoMixPercent();
        text(item(StereoMixLabel),std::to_wstring(p)+L"% / "+std::to_wstring(100-p)+L"%");
        if(engine)engine->SetStereoMix(stereoLayout(),p);
        if(mixer){mixer->current->SetStereoMix(stereoLayout(),p);if(mixer->next)mixer->next->SetStereoMix(stereoLayout(),p);}
        if(pattern)InvalidateRect(pattern,nullptr,FALSE);
    }
    RepeatMode repeatMode() const {
        return checked(RepeatSong)?RepeatMode::Song:checked(RepeatList)?RepeatMode::List:RepeatMode::None;
    }
    void refresh(){
        const bool active=wave!=nullptr, loaded=module!=nullptr;
        EnableWindow(item(Play),!active&&(loaded||!playlist.empty()));
        // Controls with no meaningful target are disabled only when needed.
        for(int id:{Open,Rate,Mode,Pal,Filter,Interp,AddFiles,FadeIn,FadeOut,Crossfade,Loop,RepeatSong,RepeatList})
            EnableWindow(item(id),TRUE);
        for(int id:{Song,BeatGrid})EnableWindow(item(id),loaded);
        EnableWindow(item(Pause),active);EnableWindow(item(Stop),active);
        EnableWindow(item(FadeStop),active);
        EnableWindow(item(ClearFiles),!playlist.empty());
        EnableWindow(item(Previous),!playlist.empty());EnableWindow(item(Next),!playlist.empty());
        EnableWindow(playlistList,TRUE);
        EnableWindow(item(StereoMix),TRUE);
        EnableWindow(sequenceList,loaded);EnableWindow(sequenceSlider,loaded);
        text(item(Pause),paused?L"Resume":L"Pause");
    }
    void resetClock(){text(clock,L"00:00.0");}
    void setCell(HWND target,int row,int column,const std::wstring& s,bool insert=false){
        LVITEMW i{};i.mask=LVIF_TEXT;i.iItem=row;i.iSubItem=column;i.pszText=const_cast<wchar_t*>(s.c_str());
        if(insert){if(SendMessageW(target,LVM_INSERTITEMW,0,reinterpret_cast<LPARAM>(&i))<0)throw std::runtime_error("Cannot insert instrument list item");}
        else SendMessageW(target,LVM_SETITEMTEXTW,row,reinterpret_cast<LPARAM>(&i));
    }
    void clearActivity(){
        for(size_t i=0;i<activity.size();++i)if(activity[i].active||activity[i].trigger){
            activity[i]={};setCell(list,static_cast<int>(i),7,L"");setCell(monitorList,static_cast<int>(i),2,L"");
            ListView_RedrawItems(list,static_cast<int>(i),static_cast<int>(i));ListView_RedrawItems(monitorList,static_cast<int>(i),static_cast<int>(i));
        }
    }
    void resetMonitor(){monitor={};clearActivity();int song=selected(Song);if(module&&song>=0&&song<module->Songs.size()){auto s=module->Songs[song];int pos=s.StartPos;int idx=currentSequenceIndex();if(idx>=0)pos=positionAtSequenceIndex(idx);monitor.Position=pos;monitor.Length=s.PatternLength;monitor.Speed=s.Speed;syncSequenceUi(pos);updateTempoLabel();}if(pattern)InvalidateRect(pattern,nullptr,FALSE);}
    void stop(){
        draggingSequence=false;
        KillTimer(window,1);
        if(wave){waveOutReset(wave);for(auto& b:blocks){if(b.prepared){waveOutUnprepareHeader(wave,&b.hdr,sizeof(b.hdr));b.prepared=false;}b.hdr={};}waveOutClose(wave);wave=nullptr;}
        engine.reset();mixer.reset();pendingSwitches.clear();queuedDeck.reset();monitorOrigin=0;fadeStopping=false;manualQueued=false;replanAfterTerminal=false;paused=false;eof=false;deviceFrames=0;submitted=0;if(playlistList)SendMessageW(playlistList,LB_SETCURSEL,audibleDeck.index,0);if(module&&selected(Song)>=0)syncSequenceUi(module->Songs[selected(Song)].StartPos);resetMonitor();refresh();
    }
    void populateSequence(){
        if(!sequenceList || !sequenceSlider) return;
        draggingSequence=false;
        SendMessageW(sequenceList,WM_SETREDRAW,FALSE,0);
        SendMessageW(sequenceList,LB_RESETCONTENT,0,0);
        sequenceCurrentIndex=-1;
        if(module && selected(Song)>=0 && selected(Song)<module->Songs.size()){
            auto s=module->Songs[selected(Song)];
            int count=std::max(1,s.StopPos-s.StartPos+1);
            for(int i=0;i<count;++i){
                int pos=s.StartPos+i;
                std::wstring text=hex(pos);
                if(pos==s.RepeatPos) text+=L"  <R>";
                SendMessageW(sequenceList,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()));
            }
            SendMessageW(sequenceSlider,TBM_SETRANGE,TRUE,MAKELPARAM(0,std::max(0,count-1)));
            SendMessageW(sequenceSlider,TBM_SETPAGESIZE,0,std::max(1,count/8));
            SendMessageW(sequenceSlider,TBM_SETPOS,TRUE,0);
            syncSequenceUi(s.StartPos);
        } else {
            SendMessageW(sequenceSlider,TBM_SETRANGE,TRUE,MAKELPARAM(0,0));
            SendMessageW(sequenceSlider,TBM_SETPOS,TRUE,0);
        }
        SendMessageW(sequenceList,WM_SETREDRAW,TRUE,0);
        InvalidateRect(sequenceList,nullptr,TRUE);
    }
    void previewSequenceIndex(int index){
        if(!module || selected(Song)<0) return;
        int pos=positionAtSequenceIndex(index);
        if(draggingSequence){SendMessageW(sequenceList,LB_SETCURSEL,index,0);}
        else syncSequenceUi(pos);
        if(!wave){
            clearActivity();
            auto s=module->Songs[selected(Song)];
            monitor={}; monitor.Position=pos; monitor.Length=s.PatternLength; monitor.Speed=s.Speed; monitor.Row=0;
            resetClock();updateTempoLabel();
            if(pattern) InvalidateRect(pattern,nullptr,FALSE);
        }
    }
    void seekToIndex(int index){
        if(!module || selected(Song)<0) return;
        if(index<0)return;
        draggingSequence=false;
        int pos=positionAtSequenceIndex(index);
        if(wave && pos==monitor.Position){syncSequenceUi(pos);return;}
        syncSequenceUi(pos);
        if(wave){
            bool wasPaused=paused;
            stop();
            startAt(pos,wasPaused,false);
        } else {
            previewSequenceIndex(index);
        }
    }
    void populateInstruments(){
        SendMessageW(list,WM_SETREDRAW,FALSE,0);SendMessageW(monitorList,WM_SETREDRAW,FALSE,0);
        ListView_DeleteAllItems(list);ListView_DeleteAllItems(monitorList);activity.assign(static_cast<size_t>(module->Instruments.size()),{});
        try{for(int i=0;i<module->Instruments.size();++i){const auto& a=module->Instruments[i];auto num=dec(i+1);auto name=wide(TextOf(a.Name));
            setCell(list,i,0,num,true);setCell(list,i,1,name);setCell(list,i,2,a.IsSynth()?L"Synth":L"PCM");setCell(list,i,3,std::to_wstring(a.Volume));setCell(list,i,4,std::to_wstring(a.Length));setCell(list,i,5,std::to_wstring(a.Repeat));setCell(list,i,6,effectName(a.Effect));setCell(list,i,7,L"");
            auto variant=ExportVariantTag(a);auto tag=wide(variant);
            std::wstring role=variant.empty()?L"—":variant[0]=='V'&&variant!="VOL"?L"Vib 0"+tag:variant[0]=='R'?L"Retrig "+tag.substr(1):L"Volume";
            setCell(list,i,8,role);if(!tag.empty())setCell(list,i,2,std::wstring(a.IsSynth()?L"Synth / ":L"PCM / ")+tag);
            setCell(list,i,9,a.IsSynth()?std::to_wstring(a.VibDelay)+L" / "+std::to_wstring(a.VibSpeed)+L" / "+std::to_wstring(a.VibLevel):L"—");
            auto e1=UsesE1ControlWave(a)?L"SYWT "+std::to_wstring(a.Effect1):L"—";
            setCell(list,i,10,e1);
            auto shortName=name;
            if(!tag.empty()){
                while(!shortName.empty()&&shortName.back()==L' ')shortName.pop_back();
                shortName.resize(shortName.size()-(variant=="VOL"?6:4));
                shortName=L"["+tag+L"] "+shortName;
            }else if(UsesE1ControlWave(a))shortName=L"[E1] "+shortName;
            setCell(monitorList,i,0,num,true);setCell(monitorList,i,1,shortName);setCell(monitorList,i,2,L"");
        }}catch(...){SendMessageW(list,WM_SETREDRAW,TRUE,0);SendMessageW(monitorList,WM_SETREDRAW,TRUE,0);throw;}
        SendMessageW(list,WM_SETREDRAW,TRUE,0);SendMessageW(monitorList,WM_SETREDRAW,TRUE,0);InvalidateRect(list,nullptr,TRUE);InvalidateRect(monitorList,nullptr,TRUE);
    }
    void load(const std::filesystem::path& p){
        selectDeck(Deck{p,-1,0});
    }
    void showModule(const std::filesystem::path& p,std::unique_ptr<Module> m,int song){module=std::move(m);path=p;auto name=path.filename().wstring();text(title,name+(module->UltraPacked?L" — Ultra Packed SA":module->LhCompressed?L" — LH compressed SOAR":module->Packed?L" — Packed SA":L" — Editable SOAR"));
        SendMessageW(item(Song),CB_RESETCONTENT,0,0);for(int i=0;i<module->Songs.size();++i){auto s=L"Song "+std::to_wstring(i);SendMessageW(item(Song),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s.c_str()));}
        SendMessageW(item(Song),CB_SETCURSEL,song,0);populateInstruments();resetClock();describe();refresh();
    }
    void describe(){if(!module||selected(Song)<0)return;SendMessageW(item(BeatGrid),CB_SETCURSEL,0,0);populateSequence();resetMonitor();updateTempoLabel();}
    void browse(){wchar_t filename[32768]{};OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=window;ofn.lpstrFilter=L"Sonic Arranger modules\0*.sa;*.soar;*.sng\0All files\0*.*\0";ofn.lpstrFile=filename;ofn.nMaxFile=static_cast<DWORD>(std::size(filename));ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;if(GetOpenFileNameW(&ofn))load(filename);}
    uint32_t duration(int id)const{constexpr unsigned seconds[]{0,1,2,3,5,10};int n=selected(id);return rate*seconds[n>=0&&n<6?n:0];}
    std::shared_ptr<Player> makeEngine(const Module& m,int song,int pos){auto e=std::make_shared<Player>(Player::CreateAt(m,song,pos,static_cast<int>(rate),channels==1?ChannelMode::Mono:ChannelMode::Stereo,checked(Filter),checked(Pal),checked(Interp)));e->SetStereoMix(stereoLayout(),stereoMixPercent());e->EnableMonitor();return e;}
    // Each promotion carries its exact destination (not index + 1).
    // This also covers arbitrary jumps, duplicate paths and subsongs.
    Module readDeck(const Deck& d) {
        auto m=LoadModule(d.path);
        if(d.song<0||d.song>=m.Songs.size())throw std::runtime_error("Invalid playlist subsong");
        return m;
    }
    Request prepareDeck(const Deck& d) {
        auto m=readDeck(d);
        return {d,makeEngine(m,d.song,m.Songs[d.song].StartPos)};
    }
    void queueRequest(Request r,bool automatic) {
        mixer->queue(std::move(r.player),duration(Crossfade),automatic);
        queuedDeck=std::move(r.deck);manualQueued=!automatic;
    }
    void queueFollowing(){
        if(!mixer||mixer->busy()||fadeStopping)return;
        auto following=Following(renderDeck.index,playlist.size(),repeatMode());
        if(following){
            Deck d=following->sameSong?renderDeck:Deck{playlist[following->index],following->index,0};
            if(following->sameSong){const auto& m=mixer->current->M;queueRequest({d,makeEngine(m,d.song,m.Songs[d.song].StartPos)},true);}
            else queueRequest(prepareDeck(d),true);
        }else if(duration(FadeOut))mixer->fadeAtEnd(duration(FadeOut));
    }
    // Changes to automatic fade/repeat policy keep all already generated
    // outgoing PCM. An audible overlap is allowed to finish as planned.
    void replan(){
        if(!mixer||fadeStopping)return;
        if(manualQueued){mixer->setScheduledDuration(duration(Crossfade));return;}
        if(mixer->cancelScheduled()){queuedDeck.reset();queueFollowing();eof=false;}
        else if(mixer->inOverlap()&&!mixer->hasIncoming())replanAfterTerminal=true;
    }
    void collectSwitches(){
        while(!mixer->switches.empty()){
            auto e=std::move(mixer->switches.front());mixer->switches.pop_front();
            if(!queuedDeck)throw std::logic_error("Missing transition destination");
            renderDeck=std::move(*queuedDeck);queuedDeck.reset();manualQueued=false;
            pendingSwitches.emplace_back(std::move(e),renderDeck);
            queueFollowing();
        }
    }
    // A block may straddle a deck promotion. Queue the next playlist item
    // before consuming any more frames of the promoted deck. This matters
    // especially for very short modules and zero-length crossfades.
    void fill(Block& b) {
        if (eof) return;
        if (b.prepared) {
            check(waveOutUnprepareHeader(wave, &b.hdr, sizeof(b.hdr)));
            b.prepared = false;
        }
        std::vector<int16_t> pcm, part;
        const unsigned blockFrames = rate / 20;
        unsigned emptySwitches=0;
        while (pcm.size() / channels < blockFrames) {
            mixer->render(part, blockFrames - unsigned(pcm.size() / channels), true);
            bool switched = !mixer->switches.empty();
            collectSwitches();
            if(replanAfterTerminal&&!mixer->busy()&&!fadeStopping){
                replanAfterTerminal=false;
                queueFollowing();switched=switched||mixer->hasIncoming();
            }
            pcm.insert(pcm.end(), part.begin(), part.end());
            if (part.empty() && !switched) break;
            if (part.empty() && ++emptySwitches>32)
                throw std::runtime_error("Playlist is not producing audio frames");
            if (!part.empty()) emptySwitches=0;
        }
        if (pcm.empty()) { eof = true; return; }
        b.pcm.resize(pcm.size());
        int gain = static_cast<int>(SendMessageW(item(Gain), TBM_GETPOS, 0, 0));
        for (size_t i = 0; i < pcm.size(); ++i)
            b.pcm[i] = static_cast<short>(int(pcm[i]) * gain / 100);
        b.hdr = {};
        b.hdr.lpData = reinterpret_cast<LPSTR>(b.pcm.data());
        b.hdr.dwBufferLength = static_cast<DWORD>(b.pcm.size() * sizeof(short));
        check(waveOutPrepareHeader(wave, &b.hdr, sizeof(b.hdr)));
        b.prepared = true;
        check(waveOutWrite(wave, &b.hdr, sizeof(b.hdr)));
        submitted += pcm.size() / channels;
    }
    void addFiles(){wchar_t file[32768]{};OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=window;ofn.lpstrFilter=L"Sonic Arranger modules\0*.sa;*.soar;*.sng\0All files\0*.*\0";ofn.lpstrFile=file;ofn.nMaxFile=static_cast<DWORD>(std::size(file));ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER|OFN_ALLOWMULTISELECT;if(!GetOpenFileNameW(&ofn))return;std::filesystem::path first(file);auto p=file+wcslen(file)+1;auto add=[&](const std::filesystem::path& f){playlist.push_back(f);auto name=f.wstring();SendMessageW(playlistList,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()));};if(!*p)add(first);else while(*p){add(first/p);p+=wcslen(p)+1;}if(SendMessageW(playlistList,LB_GETCURSEL,0,0)==LB_ERR)SendMessageW(playlistList,LB_SETCURSEL,0,0);TabCtrl_SetCurSel(tabs,2);showTab();replan();}
    void clearFiles(){
        // VLC-style clear: stop and discard every queued/pending deck before
        // invalidating list indices. Keep the loaded module available to open/play.
        stop();playlist.clear();audibleDeck.index=-1;renderDeck.index=-1;
        SendMessageW(playlistList,LB_RESETCONTENT,0,0);resetClock();refresh();
    }
    void fadeStop(){
        if(!mixer)return;
        if(paused||!duration(FadeOut)){stop();resetClock();return;}
        fadeStopping=true;replanAfterTerminal=false;
        mixer->fadeStop(duration(FadeOut));refresh();
    }
    void startAt(int startPosition,bool startPaused=false,bool applyFadeIn=true){
        if(!module||wave)return;constexpr unsigned rates[]{22050,44100,48000,96000};int ri=selected(Rate);if(ri<0||ri>=4)throw std::runtime_error("Invalid sample rate");rate=rates[ri];channels=selected(Mode)==0?1:2;
        audibleDeck.song=selected(Song);
        engine=makeEngine(*module,audibleDeck.song,startPosition);mixer=std::make_unique<TransitionMixer>(engine);
        renderDeck=audibleDeck;monitorOrigin=0;fadeStopping=false;manualQueued=false;replanAfterTerminal=false;
        if(applyFadeIn&&duration(FadeIn)){mixer->gain.set(0,0);mixer->gain.set(GainOne,duration(FadeIn));}
        queueFollowing();
        WAVEFORMATEX fmt{};fmt.wFormatTag=WAVE_FORMAT_PCM;fmt.nChannels=static_cast<WORD>(channels);fmt.nSamplesPerSec=rate;fmt.wBitsPerSample=16;fmt.nBlockAlign=static_cast<WORD>(channels*2);fmt.nAvgBytesPerSec=rate*fmt.nBlockAlign;check(waveOutOpen(&wave,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL));
        submitted=0;deviceFrames=0;lastVisual=0;paused=startPaused;eof=false;if(startPaused)check(waveOutPause(wave));syncSequenceUi(startPosition);resetMonitor();resetClock();for(auto& b:blocks)fill(b);updateTempoLabel();if(!SetTimer(window,1,10,nullptr))throw std::runtime_error("Cannot create audio timer");refresh();
    }
    void showDeck(const Deck& d,std::unique_ptr<Module> m){
        audibleDeck=d;showModule(d.path,std::move(m),d.song);
        SendMessageW(playlistList,LB_SETCURSEL,d.index,0);
    }
    void selectDeck(const Deck& d){
        auto m=readDeck(d); // validate before changing playback
        if(!wave){showDeck(d,std::make_unique<Module>(std::move(m)));return;}
        // A paused device has no audible outgoing deck. Select the new
        // module immediately while preserving the pause state.
        if(paused){
            stop();showDeck(d,std::make_unique<Module>(std::move(m)));
            startAt(module->Songs[d.song].StartPos,true);return;
        }
        auto incoming=makeEngine(m,d.song,m.Songs[d.song].StartPos);
        // No WaveOut reset: the next render block crossfades even if the
        // user interrupts another transition or a fade-stop.
        mixer->queueImmediate(std::move(incoming),duration(Crossfade));
        queuedDeck=d;manualQueued=true;fadeStopping=false;replanAfterTerminal=false;eof=false;
        SendMessageW(playlistList,LB_SETCURSEL,d.index,0);refresh();
    }
    void selectPlaylist(int index){
        if(index<0||static_cast<size_t>(index)>=playlist.size())return;
        selectDeck({playlist[index],index,0});
    }
    void navigate(int direction){
        int from=audibleDeck.index;
        if(manualQueued&&queuedDeck)from=queuedDeck->index;
        else if(!pendingSwitches.empty()&&pendingSwitches.back().second.index>=0)from=pendingSwitches.back().second.index;
        else if(!wave)from=static_cast<int>(SendMessageW(playlistList,LB_GETCURSEL,0,0));
        if(auto target=Navigate(from,playlist.size(),direction,repeatMode()))selectPlaylist(*target);
    }
    void changeSubsong(){
        if(!module)return;int song=selected(Song);if(song<0)return;
        if(!wave){audibleDeck.song=song;describe();return;}
        // Keep monitor controls bound to the audible deck until promotion.
        SendMessageW(item(Song),CB_SETCURSEL,audibleDeck.song,0);
        if(song!=audibleDeck.song){auto d=audibleDeck;d.song=song;selectDeck(d);}
    }
    void restartAudio(){
        if(!wave)return;
        readDevicePosition();updateVisual();int pos=monitor.Position;
        bool wasPaused=paused;stop();startAt(pos,wasPaused,false);
    }
    void changeMode(){
        updateStereoMix();
        if(wave&&channels!=(selected(Mode)==0?1u:2u))restartAudio();
        refresh();
    }
    void start(){
        if(wave)return;
        if(TabCtrl_GetCurSel(tabs)==2&&!playlist.empty()){
            int idx=static_cast<int>(SendMessageW(playlistList,LB_GETCURSEL,0,0));
            if(idx<0)idx=0;
            if(audibleDeck.index!=idx||!module)selectPlaylist(idx);
        }else if(!module&&!playlist.empty())selectPlaylist(0);
        if(!module)return;int idx=currentSequenceIndex();if(idx<0)idx=0;startAt(positionAtSequenceIndex(idx));
    }
    void togglePause(){if(!wave)return;if(paused)check(waveOutRestart(wave));else{check(waveOutPause(wave));readDevicePosition();updateVisual();}paused=!paused;refresh();if(pattern)InvalidateRect(pattern,nullptr,FALSE);}
    void readDevicePosition(){
        MMTIME t{};t.wType=TIME_SAMPLES;if(waveOutGetPosition(wave,&t,sizeof(t))!=MMSYSERR_NOERROR)return;
        std::uint64_t frames=0,modulus=0;constexpr std::uint64_t wrap=1ULL<<32;
        if(t.wType==TIME_SAMPLES){frames=t.u.sample;modulus=wrap;}
        else if(t.wType==TIME_BYTES){frames=t.u.cb/(channels*2);modulus=wrap/(channels*2);}
        else if(t.wType==TIME_MS){frames=static_cast<std::uint64_t>(t.u.ms)*rate/1000;modulus=wrap*rate/1000;}
        else return;
        // Device counters can wrap during long repeat playback. Ignore small backwards jitter.
        if(modulus){frames+=(deviceFrames/modulus)*modulus;if(frames<deviceFrames&&deviceFrames-frames>modulus/2)frames+=modulus;}
        deviceFrames=std::max(deviceFrames,std::min(frames,submitted));
    }
    void updateVisual(){
        while(!pendingSwitches.empty()&&deviceFrames>=pendingSwitches.front().first.at){auto e=std::move(pendingSwitches.front());pendingSwitches.pop_front();engine=e.first.engine;monitorOrigin=e.first.start;showDeck(e.second,std::make_unique<Module>(engine->M));
            if(manualQueued&&queuedDeck)SendMessageW(playlistList,LB_SETCURSEL,queuedDeck->index,0);}if(!engine)return;auto localFrame=deviceFrames>=monitorOrigin?deviceFrames-monitorOrigin:0;monitor=engine->MonitorAt(static_cast<int64>(localFrame));syncSequenceUi(monitor.Position);updateTempoLabel();auto tenths=localFrame*10/rate;wchar_t time[64]{};std::swprintf(time,std::size(time),L"%02llu:%02llu.%llu",static_cast<unsigned long long>(tenths/600),static_cast<unsigned long long>((tenths/10)%60),static_cast<unsigned long long>(tenths%10));text(clock,time);
        std::vector<InstrumentActivity> next(activity.size());for(int v=0;v<4;++v){const auto& a=monitor.Voices[v];unsigned bit=1u<<v;
            if(a.Instrument>0&&static_cast<size_t>(a.Instrument)<=next.size())next[a.Instrument-1].active|=bit;
            if(a.TriggerInstrument>0&&static_cast<size_t>(a.TriggerInstrument)<=next.size()&&a.TriggerFrame>=0&&localFrame>=static_cast<std::uint64_t>(a.TriggerFrame)&&localFrame-static_cast<std::uint64_t>(a.TriggerFrame)<rate/8)next[a.TriggerInstrument-1].trigger|=bit;
        }
        for(size_t i=0;i<next.size();++i)if(!(next[i]==activity[i])){activity[i]=next[i];auto s=activityText(next[i]);setCell(list,static_cast<int>(i),7,s);setCell(monitorList,static_cast<int>(i),2,s);ListView_RedrawItems(list,static_cast<int>(i),static_cast<int>(i));ListView_RedrawItems(monitorList,static_cast<int>(i),static_cast<int>(i));}
        if(pattern&&IsWindowVisible(pattern))InvalidateRect(pattern,nullptr,FALSE);
    }
    void tick(){
        if(!wave||paused)return;
        // Read device position before rendering more queued audio.
        readDevicePosition();for(auto& b:blocks)if(!eof&&(!b.prepared||(b.hdr.dwFlags&WHDR_DONE)))fill(b);
        auto now=GetTickCount64();if(now-lastVisual>=30){lastVisual=now;updateVisual();}
        if(eof){bool done=true;for(auto& b:blocks)if(b.prepared&&!(b.hdr.dwFlags&WHDR_DONE))done=false;if(done){readDevicePosition();updateVisual();stop();}}
    }
    HWND control(const wchar_t* cls,const wchar_t* name,DWORD style,int x,int y,int w,int h,int id){
        HWND c=CreateWindowExW(0,cls,name,WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|style,x,y,w,h,window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),instance,nullptr);if(!c)throw std::runtime_error("Cannot create player control");SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(uiFont?uiFont:GetStockObject(DEFAULT_GUI_FONT)),TRUE);return c;
    }
    void combo(int id,int x,int y,int w,std::initializer_list<const wchar_t*> values,int sel){auto c=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,x,y,w,180,id);for(auto v:values)SendMessageW(c,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(v));SendMessageW(c,CB_SETCURSEL,sel,0);}
    void columns(HWND target,const wchar_t* const* names,const int* widths,int count){
        ListView_SetExtendedListViewStyle(target,LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES|LVS_EX_DOUBLEBUFFER);
        for(int i=0;i<count;++i){LVCOLUMNW c{};c.mask=LVCF_TEXT|LVCF_WIDTH|LVCF_SUBITEM|LVCF_FMT;c.pszText=const_cast<wchar_t*>(names[i]);c.cx=widths[i];c.iSubItem=i;c.fmt=LVCFMT_LEFT;if(SendMessageW(target,LVM_INSERTCOLUMNW,i,reinterpret_cast<LPARAM>(&c))<0)throw std::runtime_error("Cannot create instrument list column");}
    }
    void create(){
        uiFont=CreateFontW(-16,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_SWISS,L"Segoe UI");
        titleFont=CreateFontW(-19,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_SWISS,L"Segoe UI");
        monoFont=CreateFontW(-15,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,FIXED_PITCH|FF_MODERN,L"Consolas");
        title=control(L"STATIC",L"Open an editable or packed Sonic Arranger module",SS_LEFT,12,10,850,24,Title);if(titleFont)SendMessageW(title,WM_SETFONT,reinterpret_cast<WPARAM>(titleFont),TRUE);
        status=control(L"STATIC",L"Ready",SS_LEFT,12,39,850,22,Status);
        control(L"BUTTON",L"Open SA...",BS_PUSHBUTTON|WS_TABSTOP,12,70,100,28,Open);control(L"BUTTON",L"Play",BS_PUSHBUTTON|WS_TABSTOP,120,70,80,28,Play);control(L"BUTTON",L"Pause",BS_PUSHBUTTON|WS_TABSTOP,208,70,80,28,Pause);control(L"BUTTON",L"Stop",BS_PUSHBUTTON|WS_TABSTOP,296,70,80,28,Stop);
        clock=control(L"STATIC",L"00:00.0",SS_CENTER,390,75,95,24,ClockLabel);if(titleFont)SendMessageW(clock,WM_SETFONT,reinterpret_cast<WPARAM>(titleFont),TRUE);
        control(L"STATIC",L"Volume",SS_LEFT,492,77,52,22,0);auto gain=control(TRACKBAR_CLASSW,L"",TBS_NOTICKS|WS_TABSTOP,548,70,140,28,Gain);SendMessageW(gain,TBM_SETRANGE,TRUE,MAKELPARAM(0,100));SendMessageW(gain,TBM_SETPOS,TRUE,100);control(L"STATIC",L"Repeat:",SS_LEFT,700,77,58,22,0);
        control(L"BUTTON",L"None",BS_AUTORADIOBUTTON|WS_GROUP|WS_TABSTOP,760,70,65,28,Loop);
        control(L"BUTTON",L"Song",BS_AUTORADIOBUTTON,830,70,65,28,RepeatSong);
        control(L"BUTTON",L"List",BS_AUTORADIOBUTTON,900,70,58,28,RepeatList);
        SendMessageW(item(Loop),BM_SETCHECK,BST_CHECKED,0);
        control(L"BUTTON",L"Previous",BS_PUSHBUTTON|WS_GROUP|WS_TABSTOP,970,70,96,28,Previous);
        control(L"BUTTON",L"Next",BS_PUSHBUTTON|WS_TABSTOP,1074,70,96,28,Next);
        control(L"STATIC",L"Song",SS_LEFT,12,119,38,22,0);combo(Song,54,112,95,{},-1);control(L"STATIC",L"Hz",SS_LEFT,158,119,25,22,0);combo(Rate,184,112,100,{L"22050",L"44100",L"48000",L"96000"},2);combo(Mode,292,112,125,{L"Mono",L"Stereo LRRL",L"Stereo RLLR",L"Stereo LRLR",L"Stereo RLRL"},1);
        for(auto [id,labelText,x,w]:std::array<std::tuple<int,const wchar_t*,int,int>,3>{{{Pal,L"PAL",426,64},{Filter,L"Amiga LPF",500,100},{Interp,L"Interpolate",610,115}}}){control(L"BUTTON",labelText,BS_AUTOCHECKBOX|WS_TABSTOP,x,112,w,26,id);SendMessageW(item(id),BM_SETCHECK,id==Interp?BST_UNCHECKED:BST_CHECKED,0);}
        control(L"STATIC",L"Rows/beat",SS_LEFT,735,119,78,22,0);
        combo(BeatGrid,816,112,100,{L"Auto (est.)"},0);
        for(int i=1;i<=64;++i){auto n=std::to_wstring(i);SendMessageW(item(BeatGrid),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(n.c_str()));}
        control(L"STATIC",L"Mix",SS_LEFT,930,119,32,22,0);
        auto mix=control(TRACKBAR_CLASSW,L"",TBS_NOTICKS|WS_TABSTOP,965,112,120,28,StereoMix);
        SendMessageW(mix,TBM_SETRANGE,TRUE,MAKELPARAM(0,100));SendMessageW(mix,TBM_SETPOS,TRUE,100);SendMessageW(mix,TBM_SETPAGESIZE,0,10);
        control(L"STATIC",L"100% / 0%",SS_LEFT,1090,119,100,22,StereoMixLabel);
        control(L"STATIC",L"Fade in",SS_LEFT,12,151,55,22,0);combo(FadeIn,70,145,82,{L"Off",L"1 s",L"2 s",L"3 s",L"5 s",L"10 s"},0);
        control(L"STATIC",L"Fade out",SS_LEFT,165,151,65,22,0);combo(FadeOut,235,145,82,{L"Off",L"1 s",L"2 s",L"3 s",L"5 s",L"10 s"},0);
        control(L"STATIC",L"Crossfade",SS_LEFT,330,151,76,22,0);combo(Crossfade,410,145,82,{L"Off",L"1 s",L"2 s",L"3 s",L"5 s",L"10 s"},2);
        control(L"BUTTON",L"Fade stop",BS_PUSHBUTTON|WS_TABSTOP,505,145,96,28,FadeStop);control(L"BUTTON",L"Add files...",BS_PUSHBUTTON|WS_TABSTOP,615,145,105,28,AddFiles);control(L"BUTTON",L"Clear playlist",BS_PUSHBUTTON|WS_TABSTOP,730,145,115,28,ClearFiles);
        tabs=control(WC_TABCONTROLW,L"",WS_TABSTOP,12,184,850,406,Tabs);TCITEMW t{};t.mask=TCIF_TEXT;t.pszText=const_cast<wchar_t*>(L"Pattern playback");SendMessageW(tabs,TCM_INSERTITEMW,0,reinterpret_cast<LPARAM>(&t));t.pszText=const_cast<wchar_t*>(L"Instruments");SendMessageW(tabs,TCM_INSERTITEMW,1,reinterpret_cast<LPARAM>(&t));t.pszText=const_cast<wchar_t*>(L"Playlist");SendMessageW(tabs,TCM_INSERTITEMW,2,reinterpret_cast<LPARAM>(&t));playlistList=control(L"LISTBOX",L"",LBS_NOTIFY|WS_BORDER|WS_VSCROLL|WS_HSCROLL|WS_TABSTOP,12,215,850,350,Playlist);
        sequenceCaption=control(L"STATIC",L"Sequence / skip",SS_LEFT,12,180,120,24,SeqCaption);
        sequenceList=control(L"LISTBOX",L"",LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_BORDER|WS_VSCROLL|WS_TABSTOP,12,204,90,370,SeqList);if(monoFont)SendMessageW(sequenceList,WM_SETFONT,reinterpret_cast<WPARAM>(monoFont),TRUE);
        sequenceSlider=control(TRACKBAR_CLASSW,L"",TBS_VERT|TBS_NOTICKS|TBS_TOOLTIPS|WS_TABSTOP,108,204,28,370,SeqSlider);SendMessageW(sequenceSlider,TBM_SETRANGE,TRUE,MAKELPARAM(0,0));
        pattern=control(L"SonicPatternMonitor",L"",WS_BORDER,140,180,470,400,Pattern);
        monitorCaption=control(L"STATIC",L"Instruments — [V/R/E1], * trigger",SS_LEFT,620,180,240,24,MonitorCaption);
        monitorList=control(WC_LISTVIEWW,L"",LVS_REPORT|LVS_SINGLESEL|WS_BORDER|WS_TABSTOP,620,180,240,400,MonitorList);
        list=control(WC_LISTVIEWW,L"",LVS_REPORT|LVS_SINGLESEL|WS_BORDER|WS_TABSTOP,12,180,850,400,List);
        const wchar_t* fullNames[]={L"No.",L"Instrument",L"Type / variant",L"Volume",L"Length (words)",L"Repeat (words)",L"Wave FX",L"CH / trigger",L"Variant (name)",L"Vib D/S/L",L"E1 control wave"};int fullWidths[]={52,230,115,70,110,110,150,100,135,110,130};columns(list,fullNames,fullWidths,11);
        int columnOrder[]={0,1,2,8,9,10,7,3,4,5,6};ListView_SetColumnOrderArray(list,11,columnOrder);
        const wchar_t* smallNames[]={L"No.",L"Instrument",L"CH / *"};int smallWidths[]={44,150,74};columns(monitorList,smallNames,smallWidths,3);
        TabCtrl_SetCurSel(tabs,0);DragAcceptFiles(window,TRUE);showTab();refresh();
    }
    void showTab(){if(!tabs||!list||!pattern||!monitorList||!sequenceList||!sequenceSlider)return;int tab=TabCtrl_GetCurSel(tabs);bool p=tab==0;ShowWindow(playlistList,tab==2?SW_SHOW:SW_HIDE);ShowWindow(pattern,p?SW_SHOW:SW_HIDE);ShowWindow(monitorList,p?SW_SHOW:SW_HIDE);ShowWindow(monitorCaption,p?SW_SHOW:SW_HIDE);ShowWindow(sequenceList,p?SW_SHOW:SW_HIDE);ShowWindow(sequenceSlider,p?SW_SHOW:SW_HIDE);ShowWindow(sequenceCaption,p?SW_SHOW:SW_HIDE);ShowWindow(list,tab==1?SW_SHOW:SW_HIDE);refresh();RECT r{};GetClientRect(window,&r);resize(r.right,r.bottom);}
    void resize(int w,int h){
        if(title)MoveWindow(title,12,10,std::max(100,w-24),24,TRUE);if(status)MoveWindow(status,12,39,std::max(100,w-24),22,TRUE);if(!tabs||!list||!pattern||!monitorList||!sequenceList||!sequenceSlider)return;
        MoveWindow(tabs,12,184,std::max(100,w-24),std::max(100,h-196),TRUE);RECT r{};GetClientRect(tabs,&r);TabCtrl_AdjustRect(tabs,FALSE,&r);MapWindowPoints(tabs,window,reinterpret_cast<POINT*>(&r),2);r.left+=5;r.top+=5;r.right-=5;r.bottom-=5;
        int width=std::max(100,static_cast<int>(r.right-r.left)),height=std::max(70,static_cast<int>(r.bottom-r.top));int side=std::clamp(width/4,245,345);int seqListW=90;int seqSliderW=28;int seqGap=6;int seqTotal=seqListW+seqGap+seqSliderW;int grid=std::max(100,width-side-seqTotal-12);
        MoveWindow(sequenceCaption,r.left,r.top,seqTotal,24,TRUE);MoveWindow(sequenceList,r.left,r.top+24,seqListW,std::max(40,height-24),TRUE);MoveWindow(sequenceSlider,r.left+seqListW+seqGap,r.top+24,seqSliderW,std::max(40,height-24),TRUE);
        MoveWindow(pattern,r.left+seqTotal+6,r.top,grid,height,TRUE);MoveWindow(monitorCaption,r.left+seqTotal+6+grid+6,r.top,side,24,TRUE);MoveWindow(monitorList,r.left+seqTotal+6+grid+6,r.top+24,side,std::max(40,height-24),TRUE);MoveWindow(list,r.left,r.top,width,height,TRUE);if(playlistList)MoveWindow(playlistList,r.left,r.top,width,height,TRUE);
        ListView_SetColumnWidth(monitorList,1,std::max(85,side-44-78-22));ListView_SetColumnWidth(list,1,std::max(230,width-52-115-70-110-110-150-100-135-110-130-22));
        SetWindowPos(tabs,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        InvalidateRect(pattern,nullptr,FALSE);
    }
    LRESULT notify(const NMHDR& n){
        if(n.hwndFrom==tabs&&n.code==TCN_SELCHANGE){showTab();return 0;}
        if((n.hwndFrom==list||n.hwndFrom==monitorList)&&n.code==NM_CUSTOMDRAW){auto& d=*reinterpret_cast<NMLVCUSTOMDRAW*>(const_cast<NMHDR*>(&n));if(d.nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
            if(d.nmcd.dwDrawStage==CDDS_ITEMPREPAINT){size_t i=d.nmcd.dwItemSpec;if(i<activity.size()&&!(d.nmcd.uItemState&CDIS_SELECTED)){if(activity[i].trigger){d.clrTextBk=RGB(255,230,145);d.clrText=RGB(45,34,8);}else if(activity[i].active){d.clrTextBk=RGB(204,239,210);d.clrText=RGB(15,76,37);}}return CDRF_DODEFAULT;}}
        return 0;
    }
    void drawPattern(HDC dc,int w,int h){
        constexpr COLORREF bg=RGB(24,30,38),panel=RGB(34,43,53),textColor=RGB(210,222,230),muted=RGB(133,155,172),accent=RGB(124,220,207),rowColor=RGB(53,76,91);
        rectFill(dc,0,0,w,h,bg);SetBkMode(dc,TRANSPARENT);auto old=SelectObject(dc,monoFont?monoFont:GetStockObject(SYSTEM_FIXED_FONT));
        if(!module||monitor.Position<0||monitor.Position>=module->Positions()){label(dc,10,10,w-20,28,L"Open a Sonic Arranger module to monitor playback.",textColor);SelectObject(dc,old);return;}
        int left=38,cell=std::max(1,(w-left-3)/4),head=30,meterY=47,meterH=58,headerY=126,rowsY=163,rowH=18;
        std::wstring run=wave?(paused?L"PAUSED":L"PLAY"):L"STOP";std::wstring info=run+L"  POS "+hex(monitor.Position)+L"  ROW "+hex(monitor.Row)+L"  LEN "+dec(monitor.Length)+L"  SPD "+dec(monitor.Speed);
        rectFill(dc,0,0,w,head,panel);label(dc,8,2,w-16,26,info,accent);
        for(int v=0;v<4;++v){int x=left+v*cell;auto a=monitor.Voices[v];auto voice=module->VoiceAt(monitor.Position,v);rectFill(dc,x+1,head,cell-2,headerY-head-2,panel);
            const int leftMix=StereoVoiceIsLeft(stereoLayout(),v)?stereoMixPercent():100-stereoMixPercent();
            const auto routing=selected(Mode)==0?std::wstring(L" M"):L" L"+std::to_wstring(leftMix)+L"/R"+std::to_wstring(100-leftMix);
            label(dc,x+3,head+1,cell-6,17,L"AUD"+std::to_wstring(v)+routing,textColor,DT_CENTER);
            // Old-school vertical segmented register meters: 0..64, top segments yellow/red.
            int mw=std::min(24,std::max(10,cell/5)),mx=x+std::max(0,(cell-mw)/2),segments=14;
            for(int j=0;j<segments;++j){int top=meterY+meterH-(j+1)*4;bool on=(a.Level*segments+63)/64>j;COLORREF color=j>=12?RGB(235,78,59):j>=9?RGB(236,195,68):RGB(82,212,105);rectFill(dc,mx,top,mw,3,on?color:RGB(54,63,69));}
            label(dc,x+3,meterY+meterH+1,cell-6,16,a.Instrument?L"I"+dec(a.Instrument)+L" V"+dec(a.Level):L"I-- V00",a.Instrument?accent:muted,DT_CENTER);
            rectFill(dc,x,headerY,1,h-headerY,RGB(56,70,82));
            label(dc,x+4,headerY,cell-8,17,L"@"+hex(voice.NoteAddress&0xffff,4)+L" N"+(voice.NoteTranspose>=0?L"+":L"")+std::to_wstring(voice.NoteTranspose)+L" I"+(voice.SoundTranspose>=0?L"+":L"")+std::to_wstring(voice.SoundTranspose),muted);
            label(dc,x+4,headerY+17,cell-8,17,L"NOTE IN A FX  N/I",textColor);
        }
        label(dc,5,headerY+17,left-5,17,L"ROW",muted);
        int count=std::max(1,(h-rowsY-20)/rowH);int length=std::clamp(std::max(monitor.Length,monitor.Row+1),1,64);int first=std::clamp(monitor.Row-count/2,0,std::max(0,length-count));
        for(int i=0;i<count&&first+i<length;++i){int r=first+i,y=rowsY+i*rowH;bool current=r==monitor.Row;rectFill(dc,0,y,w,rowH,current?rowColor:((r%4==0)?RGB(30,40,49):bg));label(dc,5,y,left-5,rowH,hex(r),current?accent:muted);
            for(int v=0;v<4;++v){auto voice=module->VoiceAt(monitor.Position,v);auto n=module->NoteAt(voice.NoteAddress+r);int x=left+v*cell;std::wstring cellText=noteName(n.Value)+L" "+(n.Instrument?dec(n.Instrument):L"--")+L" "+(n.Arpeggio()?std::to_wstring(n.Arpeggio()):L"-")+L" "+((n.Command()||n.Param)?hex(n.Command(),1)+hex(n.Param):L"---")+L" "+(n.NoNoteTranspose()?L"N":L"-")+(n.NoSoundTranspose()?L"I":L"-");label(dc,x+4,y,cell-8,rowH,cellText,current?RGB(245,248,251):(n.IsEmpty()?muted:textColor));rectFill(dc,x,y,1,rowH,RGB(56,70,82));}
        }
        rectFill(dc,0,h-20,w,20,panel);label(dc,6,h-20,w-12,20,L"A: arp table 1–3   FX: command/parameter (hex)   N/I: transpose disabled",muted);
        SelectObject(dc,old);
    }
    void paint(HWND target){PAINTSTRUCT ps{};HDC dc=BeginPaint(target,&ps);RECT r{};GetClientRect(target,&r);int w=r.right,h=r.bottom;if(w>0&&h>0){HDC mem=CreateCompatibleDC(dc);HBITMAP bitmap=mem?CreateCompatibleBitmap(dc,w,h):nullptr;if(mem&&bitmap){auto old=SelectObject(mem,bitmap);drawPattern(mem,w,h);BitBlt(dc,0,0,w,h,mem,0,0,SRCCOPY);SelectObject(mem,old);}else drawPattern(dc,w,h);if(bitmap)DeleteObject(bitmap);if(mem)DeleteDC(mem);}EndPaint(target,&ps);}
    void releaseFonts(){if(uiFont)DeleteObject(uiFont);if(monoFont)DeleteObject(monoFont);if(titleFont)DeleteObject(titleFont);uiFont=monoFont=titleFont=nullptr;}
};
App app;
LRESULT CALLBACK PatternProc(HWND w,UINT msg,WPARAM wp,LPARAM lp){switch(msg){case WM_ERASEBKGND:return 1;case WM_PAINT:app.paint(w);return 0;}return DefWindowProcW(w,msg,wp,lp);}
LRESULT CALLBACK WndProc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    try{switch(msg){case WM_CREATE:app.window=w;app.create();return 0;case WM_SIZE:app.resize(LOWORD(lp),HIWORD(lp));return 0;case WM_GETMINMAXINFO:{auto p=reinterpret_cast<MINMAXINFO*>(lp);p->ptMinTrackSize={1220,520};return 0;}
        case WM_COMMAND:switch(LOWORD(wp)){case Open:app.browse();break;case AddFiles:app.addFiles();break;case ClearFiles:app.clearFiles();break;case FadeStop:app.fadeStop();break;case Play:app.start();break;case Pause:app.togglePause();break;case Stop:app.stop();app.resetClock();break;case Song:if(HIWORD(wp)==CBN_SELCHANGE)app.changeSubsong();break;
            case Playlist:if(HIWORD(wp)==LBN_SELCHANGE)app.selectPlaylist(static_cast<int>(SendMessageW(app.playlistList,LB_GETCURSEL,0,0)));else if(HIWORD(wp)==LBN_DBLCLK&&!app.wave)app.start();break;
            case Previous:app.navigate(-1);break;case Next:app.navigate(1);break;
            case Loop:case RepeatSong:case RepeatList:app.replan();break;
            case FadeOut:case Crossfade:if(HIWORD(wp)==CBN_SELCHANGE)app.replan();break;
            case Rate:if(HIWORD(wp)==CBN_SELCHANGE)app.restartAudio();break;
            case Pal:case Filter:case Interp:app.restartAudio();break;case BeatGrid:if(HIWORD(wp)==CBN_SELCHANGE)app.updateTempoLabel();break;case Mode:if(HIWORD(wp)==CBN_SELCHANGE){app.changeMode();}break;case SeqList:if(HIWORD(wp)==LBN_SELCHANGE)app.seekToIndex(static_cast<int>(SendMessageW(app.sequenceList,LB_GETCURSEL,0,0)));break;}return 0;
        case WM_HSCROLL:if(reinterpret_cast<HWND>(lp)==app.item(StereoMix)){app.updateStereoMix();return 0;}break;
        case WM_VSCROLL:if(reinterpret_cast<HWND>(lp)==app.sequenceSlider){int idx=static_cast<int>(SendMessageW(app.sequenceSlider,TBM_GETPOS,0,0));switch(LOWORD(wp)){
            case TB_THUMBTRACK:app.draggingSequence=true;app.previewSequenceIndex(idx);break;
            case TB_THUMBPOSITION:app.draggingSequence=false;app.seekToIndex(idx);break;
            case TB_ENDTRACK:if(app.draggingSequence){app.draggingSequence=false;app.seekToIndex(idx);}break;
            default:app.draggingSequence=false;app.seekToIndex(idx);break;
        }return 0;}break;
        case WM_NOTIFY:if(lp)return app.notify(*reinterpret_cast<NMHDR*>(lp));return 0;
        case WM_TIMER:if(wp==1)app.tick();return 0;
        case WM_DROPFILES:{auto d=reinterpret_cast<HDROP>(wp);auto n=DragQueryFileW(d,0,nullptr,0);std::wstring s(n+1,L'\0');if(n)DragQueryFileW(d,0,s.data(),n+1);DragFinish(d);if(n){s.resize(n);app.load(s);}return 0;}
        case WM_DESTROY:app.stop();PostQuitMessage(0);return 0;
        case WM_NCDESTROY:app.releaseFonts();break;
    }}catch(const std::exception& e){if(msg==WM_CREATE){app.error(e);return -1;}app.stop();app.error(e);}return DefWindowProcW(w,msg,wp,lp);
}
}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,LPWSTR,int show){
    app.instance=h;INITCOMMONCONTROLSEX init{sizeof(init),ICC_LISTVIEW_CLASSES|ICC_BAR_CLASSES|ICC_STANDARD_CLASSES|ICC_TAB_CLASSES};if(!InitCommonControlsEx(&init))return 1;
    WNDCLASSW panel{};panel.lpfnWndProc=PatternProc;panel.hInstance=h;panel.hCursor=LoadCursorW(nullptr,IDC_ARROW);panel.lpszClassName=L"SonicPatternMonitor";if(!RegisterClassW(&panel))return 1;
    WNDCLASSW c{};c.lpfnWndProc=WndProc;c.hInstance=h;c.hCursor=LoadCursorW(nullptr,IDC_ARROW);c.hIcon=LoadIconW(nullptr,IDI_APPLICATION);c.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1);c.lpszClassName=L"SonicPlayerNative";if(!RegisterClassW(&c))return 1;
    auto w=CreateWindowW(c.lpszClassName,L"SonicPlayer Native | Sonic Arranger 1.11 replay port",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,1370,740,nullptr,nullptr,h,nullptr);if(!w)return 1;ShowWindow(w,show);int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);if(argv){if(argc>1)try{app.load(argv[1]);}catch(const std::exception& e){app.error(e);}LocalFree(argv);}MSG m{};while(GetMessageW(&m,nullptr,0,0)>0){if(m.message==WM_KEYDOWN&&m.wParam==VK_F9){PostMessageW(w,WM_COMMAND,app.wave?Stop:Play,0);continue;}TranslateMessage(&m);DispatchMessageW(&m);}return static_cast<int>(m.wParam);
}
