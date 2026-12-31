#include "SonicPlayback.h"
#include "Reader.hpp"
#include "Transitions.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
struct sap_player {
    sa::Module module;
    std::unique_ptr<sa::TransitionMixer> mixer;
    int format=0;
    uint32_t rate=0, channels=0, flags=0;
    bool repeat=false;
    sa::StereoLayout layout=sa::StereoLayout::LRRL;
    int stereoPercent=100;
};
namespace {
thread_local char error[512]{};
void clear() noexcept { error[0]=0; }
void fail(const char* s) noexcept { std::size_t i=0;for(;i+1<sizeof(error)&&s[i];++i)error[i]=s[i];error[i]=0; }
template<class R,class F> R guard(R fallback,F&& f) noexcept {
    clear();try{return f();}catch(const std::exception& e){fail(e.what());}catch(...){fail("Unknown playback error");}return fallback;
}
void require(bool v,const char* s){if(!v)throw std::runtime_error(s);}
std::unique_ptr<sap_player> parse(const sa::Bytes& data){
    auto p=std::make_unique<sap_player>();p->module=sa::ReadModule(data);
    p->format=p->module.UltraPacked?SAP_ULTRA:p->module.LhCompressed?SAP_LH:p->module.Packed?((data[0]==0&&data[1]==0&&data[2]==0&&data[3]==40)?SAP_PACKED:SAP_PREFIXED_PACKED):SAP_SOAR;
    return p;
}
}
extern "C" {
uint32_t SAP_CALL sap_api_version(void){clear();return 0x00010002u;}
const char* SAP_CALL sap_last_error(void){return error;}
sap_player* SAP_CALL sap_open_memory(const void* bytes,size_t size){return guard<sap_player*>(nullptr,[&]{require(bytes&&size>=8&&size<=64u*1024u*1024u,"Invalid module size or null input");sa::Bytes b(static_cast<int>(size));std::memcpy(b.p->data(),bytes,size);return parse(b).release();});}
sap_player* SAP_CALL sap_open_file(const char* path){return guard<sap_player*>(nullptr,[&]{require(path&&*path,"Empty file path");std::u8string utf8(std::strlen(path),u8'\0');std::memcpy(utf8.data(),path,utf8.size());auto fpath=std::filesystem::path(utf8);std::ifstream f(fpath,std::ios::binary|std::ios::ate);require(bool(f),"Cannot open module");auto n=f.tellg();require(n>=8&&n<=64*1024*1024,"Invalid module size");sa::Bytes b(static_cast<int>(n));f.seekg(0);require(bool(f.read(reinterpret_cast<char*>(b.p->data()),b.size())),"Cannot read module");return parse(b).release();});}
void SAP_CALL sap_close(sap_player* p){clear();delete p;}
int32_t SAP_CALL sap_format(const sap_player* p){return guard<int32_t>(-1,[&]{require(p,"Null handle");return p->format;});}
int32_t SAP_CALL sap_subsong_count(const sap_player* p){return guard<int32_t>(-1,[&]{require(p,"Null handle");return p->module.Songs.size();});}
int32_t SAP_CALL sap_start(sap_player* p,int32_t song,uint32_t rate,uint32_t channels,uint32_t flags){return guard<int32_t>(-1,[&]{require(p,"Null handle");require(rate>=2000&&rate<=200000&&(channels==1||channels==2||channels==4)&&!(flags&~15u),"Invalid render settings");auto engine=std::make_shared<sa::Player>(sa::Player::Create(p->module,song,static_cast<int>(rate),static_cast<sa::ChannelMode>(channels),(flags&SAP_FILTER)!=0,(flags&SAP_PAL)!=0,(flags&SAP_INTERPOLATE)!=0));engine->SetStereoMix(p->layout,p->stereoPercent);p->mixer=std::make_unique<sa::TransitionMixer>(std::move(engine));p->rate=rate;p->channels=channels;p->flags=flags;p->repeat=(flags&SAP_REPEAT)!=0;p->mixer->repeat=p->repeat;return 0;});}
int32_t SAP_CALL sap_stop(sap_player* p){return guard<int32_t>(-1,[&]{require(p,"Null handle");p->mixer.reset();return 0;});}
int32_t SAP_CALL sap_set_repeat(sap_player* p,int32_t repeat){return guard<int32_t>(-1,[&]{require(p,"Null handle");require(!p->mixer||!p->mixer->busy()||!repeat,"Repeat conflicts with queued transition");p->repeat=repeat!=0;if(p->mixer)p->mixer->repeat=p->repeat;return 0;});}
int32_t SAP_CALL sap_set_stereo_mix(sap_player* p,int32_t layout,int32_t percent){return guard<int32_t>(-1,[&]{require(p,"Null handle");require(sa::ValidStereoLayout(layout)&&percent>=0&&percent<=100,"Invalid stereo layout or mix percentage");auto routing=static_cast<sa::StereoLayout>(layout);if(p->mixer){p->mixer->current->SetStereoMix(routing,percent);if(p->mixer->next)p->mixer->next->SetStereoMix(routing,percent);}p->layout=routing;p->stereoPercent=percent;return 0;});}
// The public C ABI translates exceptions to SAP_ERROR; all gain operations
// affect the output mixer rather than the original tracker state.
int32_t SAP_CALL sap_fade(sap_player* p, uint32_t gain, uint32_t frames) {
    return guard<int32_t>(-1, [&] {
        require(p && p->mixer && gain <= sa::GainOne, "Invalid fade or stopped player");
        p->mixer->gain.set(static_cast<int>(gain), frames);
        return SAP_OK;
    });
}

int32_t SAP_CALL sap_crossfade(sap_player* p, const sap_player* source,
                              int32_t song, uint32_t frames, int32_t automatic) {
    return guard<int32_t>(-1, [&] {
        require(p && p->mixer && source && (automatic == 0 || automatic == 1),
                "Invalid transition");
        // Construct an independent replay with the destination's output
        // format. Its module data remains valid after source is closed.
        auto engine = std::make_shared<sa::Player>(sa::Player::Create(
            source->module, song, p->rate, static_cast<sa::ChannelMode>(p->channels),
            (p->flags & SAP_FILTER) != 0, (p->flags & SAP_PAL) != 0,
            (p->flags & SAP_INTERPOLATE) != 0));
        engine->SetStereoMix(p->layout, p->stereoPercent);
        p->mixer->queue(std::move(engine), frames, automatic != 0);
        p->repeat = false;
        return SAP_OK;
    });
}

int32_t SAP_CALL sap_fade_at_end(sap_player* p, uint32_t frames) {
    return guard<int32_t>(-1, [&] {
        require(p && p->mixer, "Stopped player");
        p->mixer->fadeAtEnd(frames);
        p->repeat = false;
        return SAP_OK;
    });
}

int32_t SAP_CALL sap_fade_stop(sap_player* p, uint32_t frames) {
    return guard<int32_t>(-1, [&] {
        require(p && p->mixer, "Stopped player");
        p->mixer->fadeStop(frames);
        return SAP_OK;
    });
}

int32_t SAP_CALL sap_render(sap_player* p, int16_t* output, uint32_t frames) {
    return guard<int32_t>(-1, [&] {
        require(p, "Null handle");
        require(frames <= static_cast<uint32_t>(INT32_MAX) &&
                frames <= SIZE_MAX / sizeof(int16_t) / std::max(1u, p->channels),
                "Too many frames");
        if (!frames) return int32_t(0);
        require(output && p->channels, "No buffer or render format not configured");
        const size_t samples = static_cast<size_t>(frames) * p->channels;
        std::fill_n(output, samples, int16_t(0));
        if (!p->mixer) return int32_t(0);
        uint32_t produced = 0;
        try {
            // Bound temporary buffer sizes even if a host requests a large
            // block. The C ABI does not need the GUI's deck-promotion events.
            std::vector<int16_t> pcm;
            while (produced < frames) {
                p->mixer->render(pcm, std::min(frames - produced, 4096u));
                p->mixer->switches.clear();
                if (pcm.empty()) break;
                std::copy(pcm.begin(), pcm.end(),
                          output + static_cast<size_t>(produced) * p->channels);
                produced += static_cast<uint32_t>(pcm.size() / p->channels);
            }
        } catch (...) {
            // Failed render has no valid partial result; leave silent output
            // and require a new start before rendering this handle again.
            p->mixer.reset();
            std::fill_n(output, samples, int16_t(0));
            throw;
        }
        return static_cast<int32_t>(produced);
    });
}
} // extern "C"
